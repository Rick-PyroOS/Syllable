/*
 *  libserver: os::ServerCore (see <servers/libserver/servercore.h>).  No
 *  Looper and no system calls but getenv() and getpid() here: the unit tests (init's
 *  tests/unit) build it on the host with a stand-in os::Message.
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <util/message.h>
#include <servers/libserver/servercore.h>
#include <servers/libserver/protocol.h>
#define __SERVER_DEBUG_NO_KDEBUG
#include <servers/libserver/debug.h>

using namespace os;

static ServerArgs g_cArgs;
static int g_nLastExitStatus = 0;

int ServerCore::GetLastExitStatus()
{
	return g_nLastExitStatus;
}

ServerArgs os::server_parse_args( int argc, char **argv )
{
	ServerArgs cArgs;
	for( int i = 1; i < argc; i++ )
	{
		const char *pzArg = argv[i];
		if( strcmp( pzArg, "--standalone" ) == 0 )
			cArgs.m_bStandalone = true;
		else if( strcmp( pzArg, "--config" ) == 0 )
		{
			if( i + 1 >= argc || argv[i + 1][0] == '\0' )
			{
				cArgs.m_bError = true;
				cArgs.m_cError = "--config needs a file";
			}
			else
				cArgs.m_cConfigPath = argv[++i];
		}
		else if( strncmp( pzArg, "--config=", 9 ) == 0 )
		{
			cArgs.m_cConfigPath = pzArg + 9;
			if( cArgs.m_cConfigPath.empty() )
			{
				cArgs.m_bError = true;
				cArgs.m_cError = "--config needs a file";
			}
		}
		else if( strncmp( pzArg, "--", 2 ) == 0 )
		{
			cArgs.m_bError = true;
			cArgs.m_cError = std::string( "unknown option " ) + pzArg;
		}
	}
	return cArgs;
}

void ServerCore::SetArgs( const ServerArgs &cArgs )
{
	g_cArgs = cArgs;
}

const ServerArgs &ServerCore::GetArgs()
{
	return g_cArgs;
}

std::string ServerCore::MakeLooperName( const std::string &cName, Scope eScope, int nUid )
{
	if( eScope != PER_USER )
		return cName;
	char zUid[16];
	snprintf( zUid, sizeof( zUid ), "%d", nUid );
	return cName + ":" + zUid;
}

/* The default config file: /system/config/<name>, or for a user server
   $HOME/Settings/<name> (no HOME: the system one) */
static std::string default_config_path( const std::string &cName, ServerCore::Scope eScope )
{
	if( eScope == ServerCore::PER_USER )
	{
		const char *pzHome = getenv( "HOME" );
		if( pzHome != NULL && pzHome[0] != '\0' )
			return std::string( pzHome ) + "/" SERVER_USER_CONFIG_DIR "/" + cName;
	}
	return std::string( SERVER_CONFIG_DIR ) + "/" + cName;
}

ServerCore::ServerCore( const std::string &cName, Scope eScope, int nUid )
	: m_cName( cName ), m_eScope( eScope ), m_nOwnerUid( eScope == PER_USER ? nUid : -1 ),
	  m_bStandalone( g_cArgs.m_bStandalone ), m_bQuitting( false ), m_nExitStatus( 0 )
{
	m_cConfigPath = g_cArgs.m_cConfigPath.empty() ? default_config_path( cName, eScope ) : g_cArgs.m_cConfigPath;
}

ServerCore::~ServerCore()
{
}

status_t ServerCore::Init()
{
	return 0;
}

void ServerCore::SaveState()
{
}

void ServerCore::ConfigLoaded()
{
}

status_t ServerCore::LoadUserConfig( const std::string &, const std::string & )
{
	return 0;
}

status_t ServerCore::SaveUserConfig( const std::string &, const std::string & )
{
	return 0;
}

void ServerCore::SystemLogin( Message * )
{
}

void ServerCore::SystemShutdown( Message * )
{
}

void ServerCore::ClientDied( proc_id )
{
}

bool ServerCore::IsUnderInit() const
{
	if( m_bStandalone )
		return false;
	const char *pzName = getenv( INIT_SERVICE_ENV );
	if( pzName == NULL || pzName[0] == '\0' )
		return false;
	if( m_eScope == PER_USER )
	{
		/* Only if init started this very process: everything the session
		   starts inherits the desktop's INIT_SERVICE (it was dlogin's) */
		const char *pzPid = getenv( INIT_SERVICE_PID_ENV );
		return pzPid != NULL && atoi( pzPid ) == (int)getpid();
	}
	return true;
}

void ServerCore::Log( const char *pzFormat, ... )
{
	char zLine[512];
	va_list hArgs;
	va_start( hArgs, pzFormat );
	vsnprintf( zLine, sizeof( zLine ), pzFormat, hArgs );
	va_end( hArgs );
	printf( "%s: %s\n", m_cName.c_str(), zLine );
	fflush( stdout );
}

status_t ServerCore::LoadDefaultConfig()
{
	ServerConfig cConfig;
	FILE *hFile = fopen( m_cConfigPath.c_str(), "r" );
	if( hFile == NULL )
	{
		int nError = errno;
		if( nError != ENOENT )
		{
			Log( "can't read %s: %s", m_cConfigPath.c_str(), strerror( nError ) );
			return -nError;
		}
		m_cConfig = cConfig;		/* no file: the defaults */
		return 0;
	}
	fclose( hFile );
	if( cConfig.Load( m_cConfigPath ) < 0 )
	{
		Log( "%s:%d: %s", m_cConfigPath.c_str(), cConfig.GetErrorLine(), cConfig.GetError().c_str() );
		return -EINVAL;
	}
	m_cConfig = cConfig;
	return 0;
}

status_t ServerCore::SaveDefaultConfig()
{
	if( m_cConfig.Save( m_cConfigPath ) < 0 )
	{
		int nError = errno != 0 ? errno : EIO;
		Log( "can't write %s: %s", m_cConfigPath.c_str(), strerror( nError ) );
		return -nError;
	}
	return 0;
}

void ServerCore::Exit( int nStatus )
{
	if( m_bQuitting )
		return;
	m_nExitStatus = nStatus;
	g_nLastExitStatus = nStatus;
	m_bQuitting = true;
	QuitLooper();
}

void ServerCore::Reply( Message *pcMessage, status_t nError )
{
	if( !pcMessage->IsSourceWaiting() )
		return;
	Message cReply( pcMessage->GetCode() );
	cReply.AddInt32( "error", nError );
	pcMessage->SendReply( &cReply );
}

bool os::server_handle_debug( Message *pcMessage, bool *pbChanged )
{
	if( pcMessage->GetCode() != M_SERVER_SET_DEBUG )
		return false;
	bool bOn = false;
	bool bSet = pcMessage->FindBool( "debug", &bOn ) == 0;
	if( bSet )
		server_set_debug( bOn );
	if( pbChanged != NULL )
		*pbChanged = bSet;
	if( pcMessage->IsSourceWaiting() )
	{
		Message cReply( M_SERVER_SET_DEBUG );
		cReply.AddInt32( "error", 0 );
		cReply.AddBool( "debug", server_debug_enabled() );
		pcMessage->SendReply( &cReply );
	}
	return true;
}

bool ServerCore::HandleServerMessage( Message *pcMessage )
{
	switch( pcMessage->GetCode() )
	{
		case M_SERVER_PING:
			if( pcMessage->IsSourceWaiting() )
				pcMessage->SendReply( M_SERVER_PING );
			return true;

		case M_SERVER_QUIT:
			SaveState();
			Reply( pcMessage, 0 );
			Exit( 0 );
			return true;

		case M_SERVER_RESTART:
			SaveState();
			Reply( pcMessage, 0 );
			if( IsUnderInit() )
				Exit( SERVER_EXIT_RESTART );
			else
			{
				/* Nobody would start it again: just quit */
				Log( "restart asked for, but init_server didn't start it: quitting" );
				Exit( 0 );
			}
			return true;

		case M_SERVER_LOAD_DEFAULT_CONFIG:
		{
			status_t nError = LoadDefaultConfig();
			if( nError == 0 )
				ConfigLoaded();
			Reply( pcMessage, nError );
			return true;
		}
		case M_SERVER_SAVE_DEFAULT_CONFIG:
			Reply( pcMessage, SaveDefaultConfig() );
			return true;

		case M_SERVER_LOAD_USER_CONFIG:
		case M_SERVER_SAVE_USER_CONFIG:
		{
			ServerUser cUser;
			int32 nValue;
			if( pcMessage->FindInt32( "uid", &nValue ) == 0 )
				cUser.m_nUid = nValue;
			if( pcMessage->FindInt32( "gid", &nValue ) == 0 )
				cUser.m_nGid = nValue;
			pcMessage->FindString( "user", &cUser.m_cUser );
			pcMessage->FindString( "home", &cUser.m_cHome );
			if( cUser.m_cUser.empty() && cUser.m_cHome.empty() )
			{
				Reply( pcMessage, -EINVAL );
				return true;
			}
			m_cUser = cUser;
			status_t nError;
			if( pcMessage->GetCode() == M_SERVER_LOAD_USER_CONFIG )
				nError = LoadUserConfig( cUser.m_cUser, cUser.m_cHome );
			else
				nError = SaveUserConfig( cUser.m_cUser, cUser.m_cHome );
			Reply( pcMessage, nError );
			return true;
		}

		case M_SYSTEM_LOGIN:
			SystemLogin( pcMessage );
			Reply( pcMessage, 0 );
			return true;
		case M_SYSTEM_SHUTDOWN:
			SystemShutdown( pcMessage );
			Reply( pcMessage, 0 );
			return true;

		case M_SERVER_SET_DEBUG:
		{
			/* the debug switch (<servers/libserver/debug.h>) */
			bool bChanged = false;
			server_handle_debug( pcMessage, &bChanged );
			if( bChanged )
				Log( "debug lines %s", server_debug_enabled() ? "on" : "off" );
			return true;
		}
	}
	return false;
}
