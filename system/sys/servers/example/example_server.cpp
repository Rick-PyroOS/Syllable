/*
 *  example_server: the template for a new Syllable server (README.md).
 *
 *  An os::Server (libserver: an os::Looper whose messages go to
 *  os::ServerCore first), so it does nothing itself for init's messages:
 *  ping, quit, restart, reloading and saving its config, a user's config.
 *  What is its own:
 *
 *  - a tiny protocol (example_protocol.h): ECHO, COUNT, STATUS, SET, LOG
 *  - logging, all three ways (below, and README.md)
 *  - Init(): reads its state file (the ECHO count before a restart)
 *  - SaveState(): writes it, before it quits or restarts
 *  - ConfigLoaded(): M_SERVER_LOAD_DEFAULT_CONFIG read its config again
 *  - LoadUserConfig() / SaveUserConfig(): logs the user they are for
 *
 *  Its config file is /system/config/example_server ("key = value",
 *  ServerConfig), or --config FILE:
 *
 *      greeting   = hello            (in ECHO's reply)
 *      state_file = /tmp/example_server.state
 *
 *  Run it by hand with --standalone (init isn't told it's up, and a
 *  restart request just quits it).
 *
 *  Logging.  A server has three ways into the system log (syslogserver;
 *  /var/log/system.log and /var/log/services/example.log), and this one
 *  uses all three so you can see what each looks like:
 *
 *  1. os::ServerLog (<servers/libserver/serverlog.h>): a level, printf-style
 *     text, optional named fields.  The usual way.  The tag is the service
 *     name, and syslogserver confirms it against init's services:
 *         2026-11-30 19:10:02.311 example[296] notice: up (config ...)
 *         2026-11-30 19:10:09.870 example[296] info: LoadUserConfig [user=rick home=/home/rick uid=100 gid=100]
 *  2. stdout and stderr: init reads them through pipes, so printf() needs
 *     no library at all.  stdout is info, stderr warning, and "<N>" at the
 *     start of a line sets the level (0 emerg ... 7 debug).  init vouches
 *     for these: its tag, its pid, never a "?":
 *         2026-11-30 19:10:02.312 example[296] info: pipe stdout: state file /tmp/example_server.state
 *         2026-11-30 19:10:02.312 example[296] warning: pipe stderr: ...
 *         2026-11-30 19:10:02.313 example[296] notice: pipe level: ...
 *     (stdout and stderr are two pipes: lines from the two can appear out
 *     of the order they were written in; each one's own order is kept)
 *  3. syslog() (<syslog.h>, libsyslog: LIBS libsyslog in CMakeLists.txt),
 *     for C code, or code shared with Unix.  With openlog()'s ident set to
 *     the service name it is confirmed like ServerLog:
 *         2026-11-30 19:10:02.314 example[296] info: syslog: up, count 0
 *     Without openlog() its tag would be the program's name,
 *     "example_server", which isn't a service init runs, so the line would
 *     be marked as only the program's claim:
 *         2026-11-30 19:10:02.314 example_server[296]? info: syslog: up, count 0
 *
 *  Every application's lines (system/apps/demos/SyslogDemo) have that "?":
 *  a "?" says only that nothing but the sender vouches for the tag and pid
 *  (the kernel doesn't yet say who sent a message).
 *
 *  ServerLog and syslog() never wait: without syslogserver the line goes to
 *  stderr ("<N>text"), which is init's pipe, so it still reaches the log
 *  once syslogserver is back.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <syslog.h>
#include <string>
#include <servers/libserver/server.h>
#include <servers/libserver/serverlog.h>

#include "example_protocol.h"

using namespace os;

class ExampleServer : public Server
{
public:
	ExampleServer() : Server( EXAMPLE_SERVER_NAME ), m_nCount( 0 ), m_nConfigLoads( 1 ) {}

	virtual status_t Init()
	{
		/* What SaveState() left: the count, so it survives a restart */
		FILE *hFile = fopen( StateFile().c_str(), "r" );
		if( hFile != NULL )
		{
			if( fscanf( hFile, "count %d", &m_nCount ) != 1 )
				m_nCount = 0;
			fclose( hFile );
		}
		/* 1. ServerLog: notice, a server coming up */
		ServerLog::Log( SYSLOG_NOTICE, "up (config %s, greeting \"%s\", count %d%s)", GetConfigPath().c_str(),
						Greeting().c_str(), m_nCount, IsStandalone() ? ", standalone" : "" );

		/* 2. stdout and stderr, through init's pipes (run by hand, they go to
		   the terminal as they are).  Flush: a pipe is fully buffered. */
		printf( "pipe stdout: state file %s\n", StateFile().c_str() );			/* info */
		fflush( stdout );
		fprintf( stderr, "pipe stderr: stderr is logged at warning\n" );		/* warning */
		fflush( stderr );
		printf( "<5>pipe level: <5> at the start makes this notice\n" );		/* notice */
		fflush( stdout );

		/* 3. syslog(), as C code would.  The ident is the tag: the service
		   name (what ServerLog uses), so syslogserver confirms it too.
		   openlog() keeps a copy of it. */
		openlog( ServerLog::GetTag().c_str(), LOG_PID, LOG_DAEMON );
		syslog( LOG_INFO, "syslog: up, count %d", m_nCount );
		return 0;
	}

	virtual void SaveState()
	{
		FILE *hFile = fopen( StateFile().c_str(), "w" );
		if( hFile == NULL )
		{
			/* err: something went wrong, and the server goes on */
			ServerLog::Log( SYSLOG_ERR, "can't write %s: %s", StateFile().c_str(), strerror( errno ) );
			return;
		}
		fprintf( hFile, "count %d\n", m_nCount );
		fclose( hFile );
		ServerLog::Log( SYSLOG_INFO, "saved its state (count %d) in %s", m_nCount, StateFile().c_str() );
	}

	virtual void ConfigLoaded()
	{
		m_nConfigLoads++;
		ServerLog::Log( SYSLOG_NOTICE, "config read again: greeting \"%s\"", Greeting().c_str() );
	}

	virtual status_t LoadUserConfig( const std::string &cUser, const std::string &cHome )
	{
		m_cLastHook = "load";
		LogUserHook( "LoadUserConfig", cUser, cHome );
		return 0;
	}

	virtual status_t SaveUserConfig( const std::string &cUser, const std::string &cHome )
	{
		m_cLastHook = "save";
		LogUserHook( "SaveUserConfig", cUser, cHome );
		return 0;
	}

	virtual void HandleMessage( Message *pcMessage )
	{
		Message cReply( pcMessage->GetCode() );
		switch( pcMessage->GetCode() )
		{
			case EXAMPLE_ECHO:
			{
				std::string cText;
				pcMessage->FindString( "text", &cText );
				m_nCount++;
				/* debug: what a server says only to whoever is debugging it
				   (log --level info leaves these out) */
				ServerLog::Log( SYSLOG_DEBUG, "echo %d: %s", m_nCount, cText.c_str() );
				cReply.AddString( "text", cText );
				cReply.AddString( "greeting", Greeting() );
				break;
			}
			case EXAMPLE_COUNT:
				cReply.AddInt32( "count", m_nCount );
				break;
			case EXAMPLE_STATUS:
				cReply.AddString( "greeting", Greeting() );
				cReply.AddInt32( "count", m_nCount );
				cReply.AddString( "config_path", GetConfigPath() );
				cReply.AddString( "state_file", StateFile() );
				cReply.AddInt32( "config_loads", m_nConfigLoads );
				cReply.AddBool( "standalone", IsStandalone() );
				cReply.AddBool( "under_init", IsUnderInit() );
				cReply.AddString( "last_hook", m_cLastHook );
				cReply.AddString( "user", GetUser().m_cUser );
				cReply.AddString( "home", GetUser().m_cHome );
				cReply.AddInt32( "uid", GetUser().m_nUid );
				cReply.AddInt32( "gid", GetUser().m_nGid );
				break;
			case EXAMPLE_SET:
			{
				std::string cKey, cValue;
				if( pcMessage->FindString( "key", &cKey ) != 0 || pcMessage->FindString( "value", &cValue ) != 0 )
				{
					/* warning: a client's mistake, which the server survives */
					ServerLog::Log( SYSLOG_WARNING, "SET without a key or a value" );
					cReply.AddInt32( "error", -EINVAL );
					pcMessage->SendReply( &cReply );
					return;
				}
				GetConfig().Set( cKey, cValue );
				ServerLog::Log( SYSLOG_INFO, "set %s = %s", cKey.c_str(), cValue.c_str() );
				break;
			}
			case EXAMPLE_LOG:
			{
				/* A line at the level the client asks for, with an extra
				   field if it gives one: "... text [field=value]" */
				int32 nLevel = SYSLOG_INFO;
				std::string cText, cField;
				pcMessage->FindInt32( "level", &nLevel );
				pcMessage->FindString( "text", &cText );
				if( pcMessage->FindString( "field", &cField ) == 0 )
				{
					Message cFields;
					cFields.AddString( "field", cField );
					ServerLog::LogFields( nLevel, &cFields, "%s", cText.c_str() );
				}
				else
					ServerLog::Log( nLevel, "%s", cText.c_str() );
				cReply.AddString( "tag", ServerLog::GetTag() );
				break;
			}
			default:
				Server::HandleMessage( pcMessage );
				return;
		}
		cReply.AddInt32( "error", 0 );
		if( pcMessage->IsSourceWaiting() )
			pcMessage->SendReply( &cReply );
	}

private:
	/* The user config hooks, with the user as named fields (ServerLog's
	   extras, written after the text as [key=value ...]) */
	void LogUserHook( const char *pzHook, const std::string &cUser, const std::string &cHome )
	{
		char zId[16];
		Message cFields;
		cFields.AddString( "user", cUser );
		cFields.AddString( "home", cHome );
		snprintf( zId, sizeof( zId ), "%d", GetUser().m_nUid );
		cFields.AddString( "uid", zId );
		snprintf( zId, sizeof( zId ), "%d", GetUser().m_nGid );
		cFields.AddString( "gid", zId );
		ServerLog::LogFields( SYSLOG_INFO, &cFields, "%s", pzHook );
	}

	std::string Greeting() { return GetConfig().GetString( "greeting", "hello" ); }
	std::string StateFile() { return GetConfig().GetString( "state_file", "/tmp/example_server.state" ); }

	int m_nCount;
	int m_nConfigLoads;			/* the first load is SERVER_MAIN()'s */
	std::string m_cLastHook;
};

SERVER_MAIN( ExampleServer )
