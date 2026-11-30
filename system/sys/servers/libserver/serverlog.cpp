/*
 *  libserver: os::ServerLog (see <servers/libserver/serverlog.h>)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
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

/* Is this program the one init started as a service (INIT_SERVICE set, and
   INIT_SERVICE_PID ours), rather than a program a service started, which
   inherited INIT_SERVICE (an application the user runs from dlogin's
   session, a command a script runs)? */
static bool is_init_service()
{
	const char *pzService = getenv( INIT_SERVICE_ENV );
	if( pzService == NULL || pzService[0] == '\0' )
		return false;
	const char *pzPid = getenv( INIT_SERVICE_PID_ENV );
	if( pzPid == NULL || pzPid[0] == '\0' )
		return true;			/* an init that doesn't say: as before */
	return atoi( pzPid ) == g_nPid;
}

/* "app/" and the program's name in lower case ("app/syslogdemo") */
static std::string default_app_tag()
{
	std::string cName = program_invocation_short_name != NULL ? program_invocation_short_name : "";
	for( size_t i = 0; i < cName.size(); i++ )
		cName[i] = tolower( (unsigned char)cName[i] );
	return "app/" + ( cName.empty() ? std::string( "unknown" ) : cName );
}

std::string ServerLog::GetTag()
{
	/* A service init started: its service name, whatever SetTag() said
	   (the line is then confirmed, without "?") */
	if( is_init_service() )
		return getenv( INIT_SERVICE_ENV );
	g_cLock.Lock();
	std::string cTag = g_cTag;
	g_cLock.Unlock();
	return cTag.empty() ? default_app_tag() : cTag;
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
	/* A service's stderr is init's pipe: "<N>" carries the level.  A
	   program a service started (INIT_SERVICE inherited) most likely
	   writes into that service's pipe too, unless it's on a terminal: the
	   level, and its own tag in the text, as the line goes in under the
	   service's tag. */
	const char *pzService = getenv( INIT_SERVICE_ENV );
	if( is_init_service() )
		fprintf( stderr, "<%d>%s\n", nLevel, cShort.c_str() );
	else if( pzService != NULL && pzService[0] != '\0' && !isatty( 2 ) )
		fprintf( stderr, "<%d>%s: %s\n", nLevel, cTag.c_str(), cShort.c_str() );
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
