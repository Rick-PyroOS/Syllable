/*
 *  init_server: logging (see initlog.h)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/select.h>
#include <atheos/msgport.h>
#include <atheos/threads.h>
#include <atheos/time.h>
#include <util/message.h>
#include <util/messenger.h>
#include <servers/libserver/config.h>
#include "initlog.h"
#include "../syslog/logfiles.h"

using namespace os;

/* A line longer than this is cut into pieces of it */
static const size_t MAX_LINE = 2000;
/* A part line (no "\n" yet) waits this long for the rest */
static const bigtime_t PARTIAL_WAIT = 1000000;

InitLog &InitLog::Get()
{
	static InitLog *s_pcLog = NULL;
	if( s_pcLog == NULL )
		s_pcLog = new InitLog();
	return *s_pcLog;
}

InitLog::InitLog()
	: m_cLock( "init_log" ), m_hReader( -1 ), m_bPolling( false ), m_hServerPort( -1 ), m_nPid( getpid() )
{
	m_anWake[0] = m_anWake[1] = -1;
	/* Not secret, only hard to guess: until the kernel says who sent a
	   message (design doc Section 2.12, item 5), it is what tells
	   syslogserver that a batch is init's.  (Not /dev/urandom: it can wait
	   for the kernel's generator, and init must not.) */
	m_nToken = ( get_real_time() * 6364136223846793005LL ) ^ ( get_system_time() << 17 ) ^ ( (int64)m_nPid << 40 );
	if( m_nToken < 0 )
		m_nToken = -m_nToken;
	if( m_nToken == 0 )
		m_nToken = 1;
}

std::string InitLog::GetToken() const
{
	char zToken[32];
	snprintf( zToken, sizeof( zToken ), "%lld", (long long)m_nToken );
	return zToken;
}

void InitLog::Own( int nLevel, const char *pzPrefix, const char *pzFormat, va_list hArgs )
{
	char zText[SYSLOG_MAX_TEXT];
	vsnprintf( zText, sizeof( zText ), pzFormat, hArgs );
	printf( "%s%s\n", pzPrefix, zText );
	fflush( stdout );
	LogRecord cRecord;
	cRecord.m_nTime = get_real_time();
	cRecord.m_nLevel = nLevel;
	cRecord.m_cTag = "init";
	cRecord.m_nPid = m_nPid;
	cRecord.m_cText = zText;
	Add( cRecord );
}

void InitLog::Add( LogRecord &cRecord )
{
	m_cLock.Lock();
	m_cBuffer.Add( cRecord );
	SendLocked();
	m_cLock.Unlock();
}

/* ---------------------------------------------------------------------- */
/* The pipes                                                               */

bool InitLog::MakePipes( Pipes *psPipes )
{
	if( pipe( psPipes->m_anOut ) < 0 )
		return false;
	if( pipe( psPipes->m_anErr ) < 0 )
	{
		close( psPipes->m_anOut[0] );
		close( psPipes->m_anOut[1] );
		return false;
	}
	return true;
}

void InitLog::ChildSide( Pipes *psPipes )
{
	dup2( psPipes->m_anOut[1], 1 );
	dup2( psPipes->m_anErr[1], 2 );
	/* The rest (the read ends, and these) go with every fd above 2 */
}

void InitLog::ClosePipes( Pipes *psPipes )
{
	close( psPipes->m_anOut[0] );
	close( psPipes->m_anOut[1] );
	close( psPipes->m_anErr[0] );
	close( psPipes->m_anErr[1] );
}

void InitLog::ParentSide( Pipes *psPipes, const std::string &cTag, pid_t nPid )
{
	close( psPipes->m_anOut[1] );
	close( psPipes->m_anErr[1] );
	int ahFd[2] = { psPipes->m_anOut[0], psPipes->m_anErr[0] };
	int anLevel[2] = { SYSLOG_INFO, SYSLOG_WARNING };
	m_cLock.Lock();
	for( int i = 0; i < 2; i++ )
	{
		fcntl( ahFd[i], F_SETFL, fcntl( ahFd[i], F_GETFL ) | O_NONBLOCK );
		fcntl( ahFd[i], F_SETFD, FD_CLOEXEC );
		Pipe *psPipe = new Pipe;
		psPipe->m_hFd = ahFd[i];
		psPipe->m_cTag = cTag;
		psPipe->m_nPid = nPid;
		psPipe->m_nLevel = anLevel[i];
		psPipe->m_nPartialSince = 0;
		m_cPipes.push_back( psPipe );
	}
	m_cLock.Unlock();
	if( m_anWake[1] >= 0 )
		write( m_anWake[1], "w", 1 );		/* the reader has new pipes to watch */
}

void InitLog::Start()
{
	if( m_hReader >= 0 )
		return;
	if( pipe( m_anWake ) == 0 )
	{
		fcntl( m_anWake[0], F_SETFL, fcntl( m_anWake[0], F_GETFL ) | O_NONBLOCK );
		fcntl( m_anWake[1], F_SETFL, fcntl( m_anWake[1], F_GETFL ) | O_NONBLOCK );
		fcntl( m_anWake[0], F_SETFD, FD_CLOEXEC );
		fcntl( m_anWake[1], F_SETFD, FD_CLOEXEC );
	}
	else
		m_anWake[0] = m_anWake[1] = -1;
	m_hReader = spawn_thread( "log_reader", (void *)ReaderEntry, NORMAL_PRIORITY, 0, this );
	if( m_hReader >= 0 )
		resume_thread( m_hReader );
}

int32 InitLog::ReaderEntry( void *pData )
{
	static_cast<InitLog *>( pData )->Reader();
	return 0;
}

void InitLog::Line( Pipe *psPipe, const std::string &cLine )
{
	LogRecord cRecord;
	cRecord.m_nTime = get_real_time();
	cRecord.m_cText = log_line_level( cLine, psPipe->m_nLevel, &cRecord.m_nLevel );
	cRecord.m_cTag = psPipe->m_cTag;
	cRecord.m_nPid = psPipe->m_nPid;
	cRecord.m_nUid = 0;			/* every service runs as root for now (no "user" yet) */
	std::string cEcho = log_init_echo( cRecord.m_cTag, cRecord.m_nPid, cRecord.m_cText );
	Add( cRecord );
	/* Into the kernel log (serial port), outside the lock: a slow serial
	   port holds only this thread */
	printf( "%s\n", cEcho.c_str() );
	fflush( stdout );
}

bool InitLog::ReadPipe( Pipe *psPipe )
{
	char zBuffer[4096];
	for( int nRounds = 0; nRounds < 16; nRounds++ )
	{
		ssize_t nRead = read( psPipe->m_hFd, zBuffer, sizeof( zBuffer ) );
		if( nRead < 0 && ( errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR ) )
			return true;
		if( nRead <= 0 )
		{
			if( !psPipe->m_cPartial.empty() )
				Line( psPipe, psPipe->m_cPartial );
			psPipe->m_cPartial = "";
			return false;
		}
		if( psPipe->m_cPartial.empty() )
			psPipe->m_nPartialSince = get_system_time();
		psPipe->m_cPartial.append( zBuffer, nRead );
		size_t nPos = 0, nEnd;
		while( ( nEnd = psPipe->m_cPartial.find( '\n', nPos ) ) != std::string::npos )
		{
			while( nEnd - nPos > MAX_LINE )
			{
				Line( psPipe, psPipe->m_cPartial.substr( nPos, MAX_LINE ) );
				nPos += MAX_LINE;
			}
			Line( psPipe, psPipe->m_cPartial.substr( nPos, nEnd - nPos ) );
			nPos = nEnd + 1;
		}
		psPipe->m_cPartial.erase( 0, nPos );
		while( psPipe->m_cPartial.size() > MAX_LINE )
		{
			Line( psPipe, psPipe->m_cPartial.substr( 0, MAX_LINE ) );
			psPipe->m_cPartial.erase( 0, MAX_LINE );
		}
		if( nPos > 0 )
			psPipe->m_nPartialSince = get_system_time();
		if( (size_t)nRead < sizeof( zBuffer ) )
			return true;
	}
	return true;
}

void InitLog::Reader()
{
	for( ;; )
	{
		m_cLock.Lock();
		std::vector<Pipe *> cPipes = m_cPipes;
		m_cLock.Unlock();

		bool bPoll = m_bPolling;
		if( !bPoll )
		{
			fd_set sRead;
			FD_ZERO( &sRead );
			int nMax = -1;
			for( size_t i = 0; i < cPipes.size(); i++ )
			{
				FD_SET( cPipes[i]->m_hFd, &sRead );
				if( cPipes[i]->m_hFd > nMax )
					nMax = cPipes[i]->m_hFd;
			}
			if( m_anWake[0] >= 0 )
			{
				FD_SET( m_anWake[0], &sRead );
				if( m_anWake[0] > nMax )
					nMax = m_anWake[0];
			}
			struct timeval sWait;
			sWait.tv_sec = 0;
			sWait.tv_usec = 500000;
			int nReady = select( nMax + 1, &sRead, NULL, NULL, &sWait );
			if( nReady < 0 && errno != EINTR )
			{
				int nError = errno;
				m_bPolling = true;
				char zWhy[128];
				snprintf( zWhy, sizeof( zWhy ), "select() on the log pipes failed (%s): reading them every 50 ms instead",
						  strerror( nError ) );
				LogRecord cRecord;
				cRecord.m_nTime = get_real_time();
				cRecord.m_nLevel = SYSLOG_WARNING;
				cRecord.m_cTag = "init";
				cRecord.m_nPid = m_nPid;
				cRecord.m_cText = zWhy;
				printf( "init_server: %s\n", zWhy );
				fflush( stdout );
				Add( cRecord );
				continue;
			}
			if( m_anWake[0] >= 0 && nReady > 0 && FD_ISSET( m_anWake[0], &sRead ) )
			{
				char zDrain[64];
				while( read( m_anWake[0], zDrain, sizeof( zDrain ) ) > 0 )
					;
			}
		}

		/* Read every pipe (non-blocking: one with nothing returns at once) */
		std::vector<Pipe *> cEnded;
		bigtime_t nNow = get_system_time();
		for( size_t i = 0; i < cPipes.size(); i++ )
		{
			Pipe *psPipe = cPipes[i];
			if( !ReadPipe( psPipe ) )
			{
				cEnded.push_back( psPipe );
				continue;
			}
			if( !psPipe->m_cPartial.empty() && nNow - psPipe->m_nPartialSince > PARTIAL_WAIT )
			{
				Line( psPipe, psPipe->m_cPartial );
				psPipe->m_cPartial = "";
			}
		}
		if( !cEnded.empty() )
		{
			m_cLock.Lock();
			for( size_t i = 0; i < cEnded.size(); i++ )
			{
				for( size_t j = 0; j < m_cPipes.size(); j++ )
				{
					if( m_cPipes[j] == cEnded[i] )
					{
						m_cPipes.erase( m_cPipes.begin() + j );
						break;
					}
				}
				close( cEnded[i]->m_hFd );
				delete cEnded[i];
			}
			m_cLock.Unlock();
		}
		if( bPoll || cPipes.empty() )
			snooze( bPoll ? 50000 : 100000 );
	}
}

/* ---------------------------------------------------------------------- */
/* syslogserver                                                            */

void InitLog::ServerUp( port_id hPort )
{
	m_cLock.Lock();
	m_hServerPort = hPort;
	m_cBuffer.ServerUp();
	SendLocked();
	m_cLock.Unlock();
}

void InitLog::ServerDown()
{
	m_cLock.Lock();
	m_hServerPort = -1;
	m_cBuffer.ServerDown();
	m_cLock.Unlock();
}

void InitLog::Acked( int64 nSeq )
{
	m_cLock.Lock();
	m_cBuffer.Acked( nSeq );
	SendLocked();
	m_cLock.Unlock();
}

void InitLog::Tick()
{
	m_cLock.Lock();
	SendLocked();
	m_cLock.Unlock();
}

/* As many batches as syslogserver's port takes now (never waiting on it) */
void InitLog::SendLocked()
{
	for( int n = 0; n < 8; n++ )
	{
		if( m_hServerPort < 0 || !m_cBuffer.IsServerUp() )
			return;
		port_info sInfo;
		if( get_port_info( m_hServerPort, &sInfo ) < 0 || sInfo.pi_cur_count >= sInfo.pi_max_count )
			return;
		bool bReplay = false;
		std::vector<LogRecord> cBatch = m_cBuffer.NextBatch( SYSLOG_MAX_BATCH, &bReplay );
		if( cBatch.empty() )
			return;
		Message cMsg( SYSLOG_WRITE_BATCH );
		cMsg.AddInt64( "token", m_nToken );
		cMsg.AddBool( "replay", bReplay );
		for( size_t i = 0; i < cBatch.size(); i++ )
		{
			const LogRecord &r = cBatch[i];
			cMsg.AddInt64( "seq", r.m_nSeq );
			cMsg.AddInt64( "time", r.m_nTime );
			cMsg.AddInt32( "level", r.m_nLevel );
			cMsg.AddInt32( "pid", r.m_nPid );
			cMsg.AddInt32( "uid", r.m_nUid );
			cMsg.AddString( "tag", r.m_cTag );
			cMsg.AddString( "text", r.m_cText );
		}
		if( Messenger( m_hServerPort ).SendMessage( &cMsg ) < 0 )
			return;
		m_cBuffer.Sent( cBatch.back().m_nSeq );
	}
}

bool InitLog::HasTag( const std::string &cTag )
{
	m_cLock.Lock();
	bool bHas = m_cBuffer.HasTag( cTag );
	m_cLock.Unlock();
	return bHas;
}

void InitLog::FillReply( Message *pcReply, const std::string &cTag, int64 nAfter, int nTail, int nMaxBytes )
{
	if( nMaxBytes <= 0 || nMaxBytes > SYSLOG_MAX_BATCH )
		nMaxBytes = SYSLOG_MAX_BATCH;
	m_cLock.Lock();
	bool bMore = false;
	std::vector<LogRecord> cRecords = m_cBuffer.Get( cTag, nAfter, nTail, nMaxBytes, &bMore );
	int64 nLast = m_cBuffer.GetLastSeq();
	int64 nLost = m_cBuffer.GetLost();
	m_cLock.Unlock();
	for( size_t i = 0; i < cRecords.size(); i++ )
	{
		const LogRecord &r = cRecords[i];
		pcReply->AddInt64( "seq", r.m_nSeq );
		pcReply->AddInt64( "time", r.m_nTime );
		pcReply->AddInt32( "level", r.m_nLevel );
		pcReply->AddInt32( "pid", r.m_nPid );
		pcReply->AddString( "tag", r.m_cTag );
		pcReply->AddString( "text", r.m_cText );
	}
	pcReply->AddBool( "more", bMore );
	pcReply->AddInt64( "last_seq", nLast );
	pcReply->AddInt64( "lost", nLost );
	pcReply->AddString( "reader", ReaderMode() );
}

int InitLog::WriteUnacked()
{
	m_cLock.Lock();
	std::vector<LogRecord> cRecords = m_cBuffer.Unacked();
	m_cLock.Unlock();
	if( cRecords.empty() )
		return 0;
	LogFiles cFiles( SYSLOG_DIR );
	ServerConfig cConfig;
	if( cConfig.Load( SYSLOG_CONFIG_FILE ) >= 0 )
		cFiles.SetLimits( log_parse_size( cConfig.GetString( "max_size", "1M" ) ), cConfig.GetInt( "keep", 5 ) );
	for( size_t i = 0; i < cRecords.size(); i++ )
		cFiles.Write( cRecords[i] );
	cFiles.CloseAll();
	m_cLock.Lock();
	m_cBuffer.Acked( cRecords.back().m_nSeq );
	m_cLock.Unlock();
	return cRecords.size();
}
