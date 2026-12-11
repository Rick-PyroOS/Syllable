/*
 *  syslogserver: the system log (design doc Section 2.9).  A system server
 *  on libserver (os::Server, SERVER_MAIN()), port l:syslog_server, the
 *  first service init starts.  It writes the records that reach it to
 *  /var/log (logfiles.h, <servers/libserver/log.h> for the format):
 *
 *    - SYSLOG_WRITE_BATCH from init: what services wrote on stdout and
 *      stderr, and init's own lines.  Init numbers them and keeps the last
 *      64 KB of each service; it sends again whatever syslogserver hasn't
 *      acknowledged (SYSLOG_ACK) once syslogserver is back after a crash.
 *      Records already in system.log before the crash are skipped
 *      (log_already_written()), so the files have no gap and no duplicates.
 *    - SYSLOG_WRITE from os::ServerLog and syslog() (libsyslog): one
 *      record, its tag and pid claimed by the sender.  A claim that doesn't
 *      match a service init runs (init's list, followed with
 *      os::ServiceManager::Watch()) is marked with "?" in the line.
 *    - the kernel log, read from debug port 8 by a thread of its own (what
 *      `dbterm 8 >> /var/log/kernel` in start.sh did): tag "kernel", into
 *      system.log and kernel.log; /var/log/kernel is a link to kernel.log.
 *      The lines init itself put in the kernel log are left out (init sends
 *      them as records).
 *
 *  Its own lines are records too (tag syslogserver), written directly: it
 *  never writes to its own port, which could block it.
 *
 *  /system/config/syslogserver (key = value; M_SERVER_LOAD_DEFAULT_CONFIG
 *  reads it again):  max_size (bytes, or 64K, 1M: 1M), keep (old copies: 5),
 *  sync_level (sync() after records at this level or worse: crit).
 *
 *  M_SERVER_QUIT: its last line, the last acknowledgement to init, files
 *  closed.  Init stops it after every other service at shutdown (everything
 *  wants it), so the whole shutdown is in the log.
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sys/stat.h>
#include <atheos/kdebug.h>
#include <atheos/msgport.h>
#include <atheos/threads.h>
#include <atheos/time.h>
#include <util/message.h>
#include <util/messenger.h>
#include <util/servicemanager.h>
#include <util/serviceinfo.h>
#include <servers/libserver/server.h>
#include <servers/libserver/log.h>
#include "logfiles.h"

using namespace os;

/* The kernel log thread's lines, to the looper: "line" (strings) */
enum { SYSLOG_KERNEL_LINES = 2000000490 };
enum { ACK_TIMER = 1 };

static const int KERNEL_DEBUG_PORT = 8;			/* the kernel's printk() output (dbterm 8) */
static const size_t TAIL_BYTES = 65536;			/* of system.log, for the replay's duplicate check */
static const int PORT_SIZE = 256;

class SyslogServer : public Server
{
public:
	SyslogServer();
	virtual ~SyslogServer();

	virtual status_t Init();
	virtual void SaveState();
	virtual void ConfigLoaded();
	virtual void SystemShutdown( Message *pcMessage );
	virtual void HandleMessage( Message *pcMessage );
	virtual void TimerTick( int nID );

private:
	void ApplyConfig();
	void Own( int nLevel, const char *pzFormat, ... ) __attribute__ ((format (printf, 3, 4)));
	void Record( LogRecord &cRecord );
	void HandleWrite( Message *pcMessage );
	void HandleBatch( Message *pcMessage );
	void HandleKernel( Message *pcMessage );
	void HandleStatus( Message *pcMessage );
	void ServicesChanged( Message *pcMessage );
	void SendAck();
	void KernelLink();
	static int32 KernelEntry( void *pData );
	void KernelThread();

	LogFiles m_cFiles;
	int64 m_nInitToken;
	int64 m_nInitSeq;					/* the last init record written */
	bool m_bAckPending;
	port_id m_hInitPort;
	int m_nSyncLevel;
	std::map<std::string, int> m_cServicePids;
	bool m_bWatching;
	/* The replay's duplicate check: system.log's last lines when it started */
	std::vector<std::string> m_cTail;
	size_t m_nTailPos;
	bool m_bCheckReplay;
	thread_id m_hKernelThread;
	volatile bool m_bStopping;
	/* Counters (SYSLOG_STATUS) */
	int64 m_nRecords, m_nKernelLines, m_nSyncs, m_nReplayed, m_nDuplicates, m_nClaimed, m_nUnconfirmed, m_nTooBig;
	/* Its pid as init knows it: getpid() on the main thread (the
	   constructor's); on the looper thread getpid() is another number */
	int m_nPid;
};

SyslogServer::SyslogServer()
	: Server( SYSLOG_SERVER_NAME, NORMAL_PRIORITY, PORT_SIZE ), m_cFiles( SYSLOG_DIR ), m_nInitToken( 0 ),
	  m_nInitSeq( 0 ), m_bAckPending( false ), m_hInitPort( -1 ), m_nSyncLevel( SYSLOG_CRIT ), m_bWatching( false ),
	  m_nTailPos( 0 ), m_bCheckReplay( true ), m_hKernelThread( -1 ), m_bStopping( false ), m_nRecords( 0 ),
	  m_nKernelLines( 0 ), m_nSyncs( 0 ), m_nReplayed( 0 ), m_nDuplicates( 0 ), m_nClaimed( 0 ), m_nUnconfirmed( 0 ),
	  m_nTooBig( 0 ), m_nPid( getpid() )
{
	/* The config is /system/config/syslogserver (the service's name), not
	   the looper's syslog_server, unless --config says otherwise */
	if( GetArgs().m_cConfigPath.empty() )
		SetConfigPath( SYSLOG_CONFIG_FILE );
	const char *pzToken = getenv( SYSLOG_INIT_TOKEN_ENV );
	if( pzToken != NULL )
		m_nInitToken = strtoll( pzToken, NULL, 10 );
	unsetenv( SYSLOG_INIT_TOKEN_ENV );		/* nothing it starts gets it */
}

SyslogServer::~SyslogServer()
{
}

void SyslogServer::ApplyConfig()
{
	ServerConfig &cConfig = GetConfig();
	long long nSize = log_parse_size( cConfig.GetString( "max_size", "1M" ) );
	int nKeep = cConfig.GetInt( "keep", 5 );
	int nSync = log_parse_level( cConfig.GetString( "sync_level", "crit" ) );
	if( nSize <= 0 )
	{
		Own( SYSLOG_WARNING, "max_size \"%s\" isn't a size; using 1M", cConfig.GetString( "max_size" ).c_str() );
		nSize = 1024 * 1024;
	}
	if( nKeep < 0 || nKeep > 99 )
		nKeep = 5;
	if( nSync < 0 )
		nSync = SYSLOG_CRIT;
	m_cFiles.SetLimits( nSize, nKeep );
	m_nSyncLevel = nSync;
}

void SyslogServer::Own( int nLevel, const char *pzFormat, ... )
{
	char zText[1024];
	va_list hArgs;
	va_start( hArgs, pzFormat );
	vsnprintf( zText, sizeof( zText ), pzFormat, hArgs );
	va_end( hArgs );
	LogRecord cRecord;
	cRecord.m_nTime = get_real_time();
	cRecord.m_nLevel = nLevel;
	cRecord.m_cTag = SYSLOG_SERVICE;
	cRecord.m_nPid = m_nPid;
	cRecord.m_nUid = getuid();
	cRecord.m_cText = zText;
	Record( cRecord );
}

/* Every record goes through here */
void SyslogServer::Record( LogRecord &cRecord )
{
	if( cRecord.m_cText.size() > SYSLOG_MAX_TEXT )
	{
		cRecord.m_cText.erase( SYSLOG_MAX_TEXT );
		m_nTooBig++;
	}
	std::string cOldError = m_cFiles.GetError();
	m_cFiles.Write( cRecord );
	m_nRecords++;
	if( m_cFiles.GetError() != cOldError && !m_cFiles.GetError().empty() )
		dbprintf( "syslogserver: %s\n", m_cFiles.GetError().c_str() );	/* the kernel log: there's nowhere else */
	if( cRecord.m_nLevel <= m_nSyncLevel )
	{
		sync();
		m_nSyncs++;
	}
}

status_t SyslogServer::Init()
{
	mkdir( SYSLOG_DIR, 0755 );
	mkdir( SYSLOG_DIR "/services", 0755 );
	ApplyConfig();
	m_cTail = m_cFiles.Tail( "system.log", TAIL_BYTES );
	KernelLink();
	Own( SYSLOG_NOTICE, "started (pid %d); %s, rotating at %lld bytes, keeping %d; sync after %s%s",
		 m_nPid, SYSLOG_DIR, m_cFiles.GetMaxSize(), m_cFiles.GetKeep(), log_level_name( m_nSyncLevel ),
		 m_nInitToken != 0 ? "" : "; not started by init (no token): init's records will be marked unconfirmed" );

	m_hKernelThread = spawn_thread( "kernel_log", (void *)KernelEntry, LOW_PRIORITY, 0, this );
	if( m_hKernelThread >= 0 )
		resume_thread( m_hKernelThread );
	else
		Own( SYSLOG_ERR, "can't start the kernel log thread" );

	/* init's services and their pids, for the claims of SYSLOG_WRITE */
	std::string cWhy;
	ServiceManager *pcManager = ServiceManager::Get();
	m_bWatching = pcManager->Watch( this, "", &cWhy ) >= 0;
	if( !m_bWatching )
	{
		Own( SYSLOG_INFO, "can't follow init's services (%s): every SYSLOG_WRITE is unconfirmed", cWhy.c_str() );
		pcManager->Put();
	}
	AddTimer( this, ACK_TIMER, 250000, false );
	return 0;
}

/* /var/log/kernel, which programs read and append to (LogMonitor, the
   network scripts), is a link to kernel.log; an old file of that name (from
   dbterm) is kept as kernel.old */
void SyslogServer::KernelLink()
{
	std::string cOld = std::string( SYSLOG_DIR ) + "/kernel";
	struct stat sStat;
	if( lstat( cOld.c_str(), &sStat ) == 0 )
	{
		if( S_ISLNK( sStat.st_mode ) )
			return;
		rename( cOld.c_str(), ( cOld + ".old" ).c_str() );
	}
	if( symlink( "kernel.log", cOld.c_str() ) < 0 )
		Own( SYSLOG_WARNING, "can't link %s to kernel.log: %s", cOld.c_str(), strerror( errno ) );
}

int32 SyslogServer::KernelEntry( void *pData )
{
	static_cast<SyslogServer *>( pData )->KernelThread();
	return 0;
}

/* Reads the kernel's printk() buffer (debug_read() doesn't wait: nothing
   new is 0), and posts whole lines to the looper */
void SyslogServer::KernelThread()
{
	std::string cPartial;
	bigtime_t nPartialSince = 0;
	char zBuffer[4096];
	while( !m_bStopping )
	{
		int nRead = debug_read( KERNEL_DEBUG_PORT, zBuffer, sizeof( zBuffer ) );
		if( nRead > 0 )
		{
			if( cPartial.empty() )
				nPartialSince = get_system_time();
			cPartial.append( zBuffer, nRead );
		}
		/* Whole lines; a part line waits up to a second for its end */
		Message cLines( SYSLOG_KERNEL_LINES );
		size_t nBytes = 0, nPos = 0, nEnd;
		while( ( nEnd = cPartial.find( '\n', nPos ) ) != std::string::npos && nBytes < SYSLOG_MAX_BATCH )
		{
			std::string cLine = cPartial.substr( nPos, nEnd - nPos );
			if( !cLine.empty() && cLine[cLine.size() - 1] == '\r' )
				cLine.erase( cLine.size() - 1 );
			if( cLine.size() > SYSLOG_MAX_TEXT )
				cLine.erase( SYSLOG_MAX_TEXT );
			if( !cLine.empty() )
			{
				cLines.AddString( "line", cLine );
				nBytes += cLine.size() + 16;
			}
			nPos = nEnd + 1;
		}
		cPartial.erase( 0, nPos );
		if( !cPartial.empty() && ( cPartial.size() > SYSLOG_MAX_TEXT || get_system_time() - nPartialSince > 1000000 ) )
		{
			cLines.AddString( "line", cPartial.substr( 0, SYSLOG_MAX_TEXT ) );
			cPartial = "";
		}
		if( nPos > 0 || !cLines.IsEmpty() )
			nPartialSince = get_system_time();
		if( !cLines.IsEmpty() )
			Messenger( GetMsgPort() ).SendMessage( &cLines );
		if( nRead <= 0 && nBytes < SYSLOG_MAX_BATCH )
			snooze( 100000 );
	}
}

void SyslogServer::HandleKernel( Message *pcMessage )
{
	std::string cRaw;
	bigtime_t nNow = get_real_time();
	for( int i = 0; pcMessage->FindString( "line", &cRaw, i ) == 0; i++ )
	{
		/* the record has its own time: the kernel's stamp goes */
		std::string cLine = log_strip_uptime( cRaw );
		if( log_is_init_echo( cLine ) )
			continue;			/* init sent it as a record itself */
		LogRecord cRecord;
		cRecord.m_nTime = nNow;
		cRecord.m_nLevel = log_kernel_level( cLine );
		cRecord.m_cTag = "kernel";
		cRecord.m_nPid = 0;
		cRecord.m_cText = cLine;
		Record( cRecord );
		m_nKernelLines++;
	}
}

void SyslogServer::ServicesChanged( Message *pcMessage )
{
	bool bSnapshot = false;
	pcMessage->FindBool( "snapshot", &bSnapshot );
	if( bSnapshot )
		m_cServicePids.clear();
	std::vector<ServiceInfo> cList = ServiceInfo::ListFromMessage( *pcMessage );
	for( size_t i = 0; i < cList.size(); i++ )
		m_cServicePids[cList[i].m_cName] = cList[i].m_nPid;
}

/* SYSLOG_WRITE: one record, claimed by its sender */
void SyslogServer::HandleWrite( Message *pcMessage )
{
	LogRecord cRecord;
	int32 nValue;
	int64 nTime = 0;
	if( pcMessage->FindInt32( "level", &nValue ) == 0 && nValue >= SYSLOG_EMERG && nValue <= SYSLOG_DEBUG )
		cRecord.m_nLevel = nValue;
	pcMessage->FindString( "tag", &cRecord.m_cTag );
	pcMessage->FindString( "text", &cRecord.m_cText );
	if( pcMessage->FindInt32( "pid", &nValue ) == 0 )
		cRecord.m_nPid = nValue;
	if( pcMessage->FindInt32( "uid", &nValue ) == 0 )
		cRecord.m_nUid = nValue;
	cRecord.m_nTime = pcMessage->FindInt64( "time", &nTime ) == 0 && nTime > 0 ? nTime : get_real_time();
	cRecord.m_cTag = log_clean_tag( cRecord.m_cTag );
	Message cFields;
	if( pcMessage->FindMessage( "fields", &cFields ) == 0 )
	{
		for( int i = 0; i < cFields.CountNames(); i++ )
		{
			std::string cName = cFields.GetName( i ).c_str();
			std::string cValue;
			int32 nField;
			char zNumber[32];
			if( cFields.FindString( cName.c_str(), &cValue ) == 0 )
				cRecord.m_cFields.push_back( std::make_pair( cName, cValue ) );
			else if( cFields.FindInt32( cName.c_str(), &nField ) == 0 )
			{
				snprintf( zNumber, sizeof( zNumber ), "%d", (int)nField );
				cRecord.m_cFields.push_back( std::make_pair( cName, std::string( zNumber ) ) );
			}
		}
	}
	/* The claim: a service init runs with that name and pid, or not */
	m_nClaimed++;
	std::map<std::string, int>::iterator i = m_cServicePids.find( cRecord.m_cTag );
	cRecord.m_bUnconfirmed = i == m_cServicePids.end() || i->second < 0 || i->second != cRecord.m_nPid;
	if( cRecord.m_cTag == SYSLOG_SERVICE || cRecord.m_cTag == "kernel" || cRecord.m_cTag == "init" )
		cRecord.m_bUnconfirmed = true;		/* nobody else speaks for these */
	if( cRecord.m_bUnconfirmed )
		m_nUnconfirmed++;
	Record( cRecord );
}

/* SYSLOG_WRITE_BATCH: init's records */
void SyslogServer::HandleBatch( Message *pcMessage )
{
	int64 nToken = 0;
	bool bReplay = false;
	pcMessage->FindInt64( "token", &nToken );
	pcMessage->FindBool( "replay", &bReplay );
	bool bInit = m_nInitToken != 0 && nToken == m_nInitToken;

	std::vector<LogRecord> cRecords;
	int64 nSeq;
	for( int i = 0; pcMessage->FindInt64( "seq", &nSeq, i ) == 0; i++ )
	{
		LogRecord cRecord;
		int32 nValue;
		int64 nTime = 0;
		cRecord.m_nSeq = nSeq;
		pcMessage->FindInt64( "time", &nTime, i );
		cRecord.m_nTime = nTime;
		if( pcMessage->FindInt32( "level", &nValue, i ) == 0 )
			cRecord.m_nLevel = nValue;
		if( pcMessage->FindInt32( "pid", &nValue, i ) == 0 )
			cRecord.m_nPid = nValue;
		if( pcMessage->FindInt32( "uid", &nValue, i ) == 0 )
			cRecord.m_nUid = nValue;
		pcMessage->FindString( "tag", &cRecord.m_cTag, i );
		pcMessage->FindString( "text", &cRecord.m_cText, i );
		cRecord.m_bUnconfirmed = !bInit;
		cRecords.push_back( cRecord );
	}
	if( !bInit )
	{
		m_nClaimed += cRecords.size();
		m_nUnconfirmed += cRecords.size();
	}

	/* After a restart: skip what was written before it (in system.log's
	   tail, in order) */
	size_t nSkip = 0;
	if( bInit && bReplay && m_bCheckReplay )
	{
		std::vector<std::string> cLines;
		for( size_t i = 0; i < cRecords.size(); i++ )
		{
			std::string cLine = log_format_line( cRecords[i] );
			cLines.push_back( cLine.substr( 0, cLine.find( '\n' ) ) );
		}
		nSkip = log_already_written( m_cTail, cLines, &m_nTailPos );
		if( nSkip < cRecords.size() )
			m_bCheckReplay = false;			/* the rest is new */
		m_nDuplicates += nSkip;
	}
	else if( bInit && !bReplay )
		m_bCheckReplay = false;
	if( bInit && bReplay )
		m_nReplayed += cRecords.size();

	for( size_t i = 0; i < cRecords.size(); i++ )
	{
		if( i >= nSkip )
			Record( cRecords[i] );
		if( bInit && cRecords[i].m_nSeq > m_nInitSeq )
			m_nInitSeq = cRecords[i].m_nSeq;
	}
	if( bInit && !cRecords.empty() )
	{
		m_bAckPending = true;
		SendAck();
	}
}

/* SYSLOG_ACK to init, without ever waiting on its port */
void SyslogServer::SendAck()
{
	if( !m_bAckPending )
		return;
	port_info sInfo;
	if( m_hInitPort < 0 || get_port_info( m_hInitPort, &sInfo ) < 0 )
	{
		m_hInitPort = find_port( INIT_SERVER_PORT );
		if( m_hInitPort < 0 || get_port_info( m_hInitPort, &sInfo ) < 0 )
		{
			m_hInitPort = -1;
			return;
		}
	}
	if( sInfo.pi_cur_count >= sInfo.pi_max_count )
		return;				/* the timer tries again */
	Message cAck( SYSLOG_ACK );
	cAck.AddInt64( "seq", m_nInitSeq );
	if( Messenger( m_hInitPort ).SendMessage( &cAck ) >= 0 )
		m_bAckPending = false;
}

void SyslogServer::HandleStatus( Message *pcMessage )
{
	Message cReply( SYSLOG_STATUS );
	cReply.AddInt32( "error", 0 );
	cReply.AddInt64( "records", m_nRecords );
	cReply.AddInt64( "kernel_lines", m_nKernelLines );
	cReply.AddInt64( "syncs", m_nSyncs );
	cReply.AddInt64( "rotations", m_cFiles.GetRotations() );
	cReply.AddInt64( "replayed", m_nReplayed );
	cReply.AddInt64( "duplicates", m_nDuplicates );
	cReply.AddInt64( "claimed", m_nClaimed );
	cReply.AddInt64( "unconfirmed", m_nUnconfirmed );
	cReply.AddInt64( "too_big", m_nTooBig );
	cReply.AddInt64( "init_seq", m_nInitSeq );
	cReply.AddInt32( "pid", m_nPid );
	cReply.AddInt64( "max_size", m_cFiles.GetMaxSize() );
	cReply.AddInt32( "keep", m_cFiles.GetKeep() );
	if( pcMessage->IsSourceWaiting() )
		pcMessage->SendReply( &cReply );
}

void SyslogServer::HandleMessage( Message *pcMessage )
{
	switch( pcMessage->GetCode() )
	{
		case SYSLOG_WRITE:
			HandleWrite( pcMessage );
			break;
		case SYSLOG_WRITE_BATCH:
			HandleBatch( pcMessage );
			break;
		case SYSLOG_KERNEL_LINES:
			HandleKernel( pcMessage );
			break;
		case SYSLOG_STATUS:
			HandleStatus( pcMessage );
			break;
		case ServiceManager::M_SERVICES_CHANGED:
			ServicesChanged( pcMessage );
			break;
		default:
			Server::HandleMessage( pcMessage );
			break;
	}
}

void SyslogServer::TimerTick( int nID )
{
	if( nID == ACK_TIMER )
		SendAck();
}

void SyslogServer::ConfigLoaded()
{
	ApplyConfig();
	Own( SYSLOG_NOTICE, "config read again: rotating at %lld bytes, keeping %d; sync after %s",
		 m_cFiles.GetMaxSize(), m_cFiles.GetKeep(), log_level_name( m_nSyncLevel ) );
}

void SyslogServer::SystemShutdown( Message *pcMessage )
{
	int32 nAction = -1;
	pcMessage->FindInt32( "action", &nAction );
	Own( SYSLOG_NOTICE, "the system is %s", nAction == 0 ? "logging out" : nAction == 2 ? "rebooting" : "powering off" );
}

/* M_SERVER_QUIT and M_SERVER_RESTART: the last line, the last ack, files closed */
void SyslogServer::SaveState()
{
	m_bStopping = true;
	Own( SYSLOG_NOTICE, "stopping: %lld records, %lld kernel lines, %lld replayed (%lld already written)",
		 m_nRecords, m_nKernelLines, m_nReplayed, m_nDuplicates );
	m_bAckPending = true;
	SendAck();
	m_cFiles.CloseAll();
	sync();
}

SERVER_MAIN( SyslogServer )
