/*
 *  libserver: os::ServerLog (see <servers/libserver/serverlog.h>)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <atheos/msgport.h>
#include <atheos/threads.h>
#include <atheos/time.h>
#include <util/message.h>
#include <util/messenger.h>
#include <util/locker.h>
#include <servers/libserver/protocol.h>
#include <servers/libserver/serverlog.h>

using namespace os;

static Locker g_cLock( "server_log" );
static std::string g_cTag;
static port_id g_hPort = -1;
/* The pid init and kill() know a program by: getpid() on its main thread
   (static constructors run there).  getpid() on another thread (a
   looper's) gives another number on Syllable, and so does
   get_process_id(). */
static int g_nPid = getpid();

void ServerLog::SetTag( const std::string &cTag )
{
	g_cLock.Lock();
	g_cTag = cTag;
	g_cLock.Unlock();
}

std::string ServerLog::GetTag()
{
	const char *pzService = getenv( INIT_SERVICE_ENV );
	if( pzService != NULL && pzService[0] != '\0' )
		return pzService;
	g_cLock.Lock();
	std::string cTag = g_cTag.empty() ? std::string( "server" ) : g_cTag;
	g_cLock.Unlock();
	return cTag;
}

/* syslogserver's port, if it is there and has room (never waits on it) */
static port_id log_port()
{
	port_info sInfo;
	g_cLock.Lock();
	port_id hPort = g_hPort;
	g_cLock.Unlock();
	if( hPort < 0 || get_port_info( hPort, &sInfo ) < 0 )
	{
		hPort = find_port( SYSLOG_SERVER_PORT );
		if( hPort < 0 || get_port_info( hPort, &sInfo ) < 0 )
			hPort = -1;
		g_cLock.Lock();
		g_hPort = hPort;
		g_cLock.Unlock();
		if( hPort < 0 )
			return -1;
	}
	if( sInfo.pi_cur_count >= sInfo.pi_max_count )
		return -1;
	return hPort;
}

int ServerLog::Write( int nLevel, const std::string &cText, const Message *pcFields )
{
	if( nLevel < SYSLOG_EMERG || nLevel > SYSLOG_DEBUG )
		nLevel = SYSLOG_INFO;
	std::string cTag = GetTag();
	std::string cShort = cText.size() > SYSLOG_MAX_TEXT ? cText.substr( 0, SYSLOG_MAX_TEXT ) : cText;
	port_id hPort = log_port();
	if( hPort >= 0 )
	{
		Message cMsg( SYSLOG_WRITE );
		cMsg.AddInt32( "level", nLevel );
		cMsg.AddString( "tag", cTag );
		cMsg.AddString( "text", cShort );
		cMsg.AddInt32( "pid", g_nPid );
		cMsg.AddInt32( "uid", getuid() );
		cMsg.AddInt64( "time", get_real_time() );
		if( pcFields != NULL )
			cMsg.AddMessage( "fields", pcFields );
		if( Messenger( hPort ).SendMessage( &cMsg ) >= 0 )
			return 0;
		g_cLock.Lock();
		g_hPort = -1;
		g_cLock.Unlock();
	}
	/* Under init, stderr is init's pipe: "<N>" carries the level */
	const char *pzService = getenv( INIT_SERVICE_ENV );
	if( pzService != NULL && pzService[0] != '\0' )
		fprintf( stderr, "<%d>%s\n", nLevel, cShort.c_str() );
	else
		fprintf( stderr, "%s: %s: %s\n", cTag.c_str(), log_level_name( nLevel ), cShort.c_str() );
	fflush( stderr );
	return 1;
}

void ServerLog::VLog( int nLevel, const Message *pcFields, const char *pzFormat, va_list hArgs )
{
	char zText[SYSLOG_MAX_TEXT + 1];
	vsnprintf( zText, sizeof( zText ), pzFormat, hArgs );
	size_t n = strlen( zText );
	while( n > 0 && zText[n - 1] == '\n' )
		zText[--n] = '\0';
	Write( nLevel, zText, pcFields );
}

void ServerLog::Log( int nLevel, const char *pzFormat, ... )
{
	va_list hArgs;
	va_start( hArgs, pzFormat );
	VLog( nLevel, NULL, pzFormat, hArgs );
	va_end( hArgs );
}

void ServerLog::LogFields( int nLevel, const Message *pcFields, const char *pzFormat, ... )
{
	va_list hArgs;
	va_start( hArgs, pzFormat );
	VLog( nLevel, pcFields, pzFormat, hArgs );
	va_end( hArgs );
}
