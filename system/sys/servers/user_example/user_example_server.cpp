/*
 *  user_example_server: the template for a user server (README.md).
 *
 *  A user server is a libserver server that runs once per logged-in user,
 *  as that user (Section 2.15 of the init-server design).  What makes this
 *  one per-user is a single argument:
 *
 *      Server( USER_EXAMPLE_SERVER_NAME, Server::PER_USER )
 *
 *  which gives it:
 *  - the port "l:user_example:<uid>", so each user's copy has its own and
 *    two users' don't clash.  A second copy for the same user exits at
 *    once (server_main() checks the name was free);
 *  - its config in $HOME/Settings/user_example rather than /system/config;
 *  - IsUnderInit() false unless init started this very process: a user
 *    server started from the session inherits the desktop's INIT_SERVICE,
 *    and mustn't tell loginserver it is the desktop.
 *
 *  Everything else (M_SERVER_QUIT, ping, config reloads, SERVER_MAIN()) is
 *  the same as for a system server (../example).
 *
 *  Who starts it: loginserver, at each login, as the user (its service
 *  file is in /system/config/session); it sends M_SERVER_READY to
 *  l:loginserver (INIT_SUPERVISOR).  It can also be run by hand
 *  (README.md).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <pwd.h>
#include <sys/stat.h>
#include <string>
#include <servers/libserver/server.h>
#include <servers/libserver/serverlog.h>

#include "user_example_protocol.h"

using namespace os;

class UserExampleServer : public Server
{
public:
	UserExampleServer() : Server( USER_EXAMPLE_SERVER_NAME, Server::PER_USER ), m_nGreets( 0 ) {}

	virtual status_t Init()
	{
		/* Who it is for: the user it runs as */
		struct passwd *psPwd = getpwuid( getuid() );
		if( psPwd != NULL )
		{
			m_cUser = psPwd->pw_name;
			m_cHome = psPwd->pw_dir;
		}
		else
		{
			const char *pzHome = getenv( "HOME" );
			m_cHome = pzHome != NULL ? pzHome : "";
		}
		ServerLog::Log( SYSLOG_NOTICE, "up for %s (uid %d) on %s, config %s", m_cUser.c_str(), GetOwnerUid(),
						GetPortName().c_str(), GetConfigPath().c_str() );
		return 0;
	}

	virtual void SaveState()
	{
		ServerLog::Log( SYSLOG_INFO, "quitting for %s after %d greets", m_cUser.c_str(), m_nGreets );
	}

	virtual void HandleMessage( Message *pcMessage )
	{
		Message cReply( pcMessage->GetCode() );
		switch( pcMessage->GetCode() )
		{
			case USER_EXAMPLE_WHOAMI:
				cReply.AddInt32( "uid", getuid() );
				cReply.AddInt32( "gid", getgid() );
				cReply.AddInt32( "pid", getpid() );
				cReply.AddString( "user", m_cUser );
				cReply.AddString( "home", m_cHome );
				cReply.AddString( "port_name", GetPortName() );
				cReply.AddString( "config_path", GetConfigPath() );
				cReply.AddBool( "under_init", IsUnderInit() );
				cReply.AddInt32( "greets", m_nGreets );
				break;
			case USER_EXAMPLE_GREET:
			{
				std::string cName;
				if( pcMessage->FindString( "name", &cName ) != 0 || cName.empty() )
					cName = m_cUser;
				m_nGreets++;
				cReply.AddString( "text", Greeting() + ", " + cName );
				break;
			}
			case USER_EXAMPLE_SET_GREETING:
			{
				std::string cGreeting;
				if( pcMessage->FindString( "greeting", &cGreeting ) != 0 || cGreeting.empty() )
				{
					Reply( pcMessage, &cReply, -EINVAL );
					return;
				}
				GetConfig().Set( "greeting", cGreeting );
				/* The user's own file, $HOME/Settings/user_example (made
				   with the user's own permissions: it runs as them) */
				std::string cPath = GetConfigPath();
				std::string::size_type nSlash = cPath.rfind( '/' );
				if( nSlash != std::string::npos && nSlash > 0 )
					mkdir( cPath.substr( 0, nSlash ).c_str(), 0700 );
				status_t nError = SaveDefaultConfig();	/* logs a failure itself */
				cReply.AddString( "config_path", cPath );
				Reply( pcMessage, &cReply, nError );
				return;
			}
			default:
				Server::HandleMessage( pcMessage );
				return;
		}
		Reply( pcMessage, &cReply, 0 );
	}

private:
	void Reply( Message *pcMessage, Message *pcReply, status_t nError )
	{
		pcReply->AddInt32( "error", nError );
		if( pcMessage->IsSourceWaiting() )
			pcMessage->SendReply( pcReply );
	}

	std::string Greeting() { return GetConfig().GetString( "greeting", "hello" ); }

	std::string m_cUser;
	std::string m_cHome;
	int m_nGreets;
};

SERVER_MAIN( UserExampleServer )
