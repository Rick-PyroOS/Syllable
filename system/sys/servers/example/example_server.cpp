/*
 *  example_server: the template for a new Syllable server (README.md).
 *
 *  An os::Server (libserver: an os::Looper whose messages go to
 *  os::ServerCore first), so it does nothing itself for init's messages:
 *  ping, quit, restart, reloading and saving its config, a user's config.
 *  What is its own:
 *
 *  - a tiny protocol (example_protocol.h): ECHO, COUNT, STATUS, SET, LOG
 *  - a line in the system log with os::ServerLog (LOG; printf() and stderr
 *    reach the log too, through init's pipes)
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
 */
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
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
		Log( "up (config %s, greeting \"%s\", count %d%s)", GetConfigPath().c_str(), Greeting().c_str(),
			 m_nCount, IsStandalone() ? ", standalone" : "" );
		return 0;
	}

	virtual void SaveState()
	{
		FILE *hFile = fopen( StateFile().c_str(), "w" );
		if( hFile == NULL )
		{
			Log( "can't write %s", StateFile().c_str() );
			return;
		}
		fprintf( hFile, "count %d\n", m_nCount );
		fclose( hFile );
		Log( "saved its state (count %d) in %s", m_nCount, StateFile().c_str() );
	}

	virtual void ConfigLoaded()
	{
		m_nConfigLoads++;
		Log( "config read again: greeting \"%s\"", Greeting().c_str() );
	}

	virtual status_t LoadUserConfig( const std::string &cUser, const std::string &cHome )
	{
		m_cLastHook = "load";
		Log( "LoadUserConfig: user %s (uid %d, gid %d), home %s", cUser.c_str(), GetUser().m_nUid, GetUser().m_nGid, cHome.c_str() );
		return 0;
	}

	virtual status_t SaveUserConfig( const std::string &cUser, const std::string &cHome )
	{
		m_cLastHook = "save";
		Log( "SaveUserConfig: user %s (uid %d, gid %d), home %s", cUser.c_str(), GetUser().m_nUid, GetUser().m_nGid, cHome.c_str() );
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
					cReply.AddInt32( "error", -EINVAL );
					pcMessage->SendReply( &cReply );
					return;
				}
				GetConfig().Set( cKey, cValue );
				break;
			}
			case EXAMPLE_LOG:
			{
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
	std::string Greeting() { return GetConfig().GetString( "greeting", "hello" ); }
	std::string StateFile() { return GetConfig().GetString( "state_file", "/tmp/example_server.state" ); }

	int m_nCount;
	int m_nConfigLoads;			/* the first load is SERVER_MAIN()'s */
	std::string m_cLastHook;
};

SERVER_MAIN( ExampleServer )
