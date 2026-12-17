/*
 *  libserver: os::Server, server_main() and the helpers any server can use
 *  (see <servers/libserver/server.h>)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <exception>
#include <unistd.h>
#include <atheos/msgport.h>
#include <atheos/threads.h>
#include <util/messenger.h>
#include <servers/libserver/server.h>
#include <servers/libserver/serverlog.h>
#include <servers/libserver/debug.h>

using namespace os;

bool os::server_started_by_init()
{
	const char *pzName = getenv( INIT_SERVICE_ENV );
	return pzName != NULL && pzName[0] != '\0';
}

/* M_SERVER_READY; bCore: "server_core", the sender handles every control
   message (a ServerCore) */
static status_t notify_ready( const char *pzName, port_id hPort, bool bCore )
{
	if( !os::server_started_by_init() )
		return 0;
	if( pzName == NULL )
		pzName = getenv( INIT_SERVICE_ENV );

	/* The supervisor that started it: init, or loginserver for a session
	   service (INIT_SUPERVISOR) */
	const char *pzSupervisor = getenv( INIT_SUPERVISOR_ENV );
	if( pzSupervisor == NULL || pzSupervisor[0] == '\0' )
		pzSupervisor = INIT_SERVER_PORT;
	port_id hInit = find_port( pzSupervisor );
	if( hInit < 0 )
		return hInit;

	Message cMsg( M_SERVER_READY );
	cMsg.AddString( "name", pzName );
	cMsg.AddInt32( "port", hPort );
	cMsg.AddInt32( "pid", getpid() );
	if( bCore )
		cMsg.AddBool( "server_core", true );
	return Messenger( hInit ).SendMessage( &cMsg );
}

status_t os::server_notify_ready( const char *pzName, port_id hPort )
{
	return notify_ready( pzName, hPort, false );
}

bool os::server_handle_control( Message *pcMessage )
{
	/* M_SERVER_SET_DEBUG too, for the servers that aren't a ServerCore yet */
	bool bChanged = false;
	if( server_handle_debug( pcMessage, &bChanged ) )
	{
		if( bChanged )
		{
			const char *pzName = getenv( INIT_SERVICE_ENV );
			printf( "%s: debug lines %s\n", pzName != NULL ? pzName : "server", server_debug_enabled() ? "on" : "off" );
			fflush( stdout );
		}
		return true;
	}
	if( pcMessage->GetCode() != M_SERVER_PING )
		return false;
	if( pcMessage->IsSourceWaiting() )
		pcMessage->SendReply( M_SERVER_PING );
	return true;
}

status_t os::server_ready( ServerCore *pcServer, port_id hPort )
{
	if( !pcServer->IsUnderInit() )
		return 0;
	return notify_ready( NULL, hPort, true );
}

bool os::server_main_args( const char *pzProgram, int argc, char **argv )
{
	ServerArgs cArgs = server_parse_args( argc, argv );
	if( cArgs.m_bError )
	{
		fprintf( stderr, "%s: %s\nusage: %s [--standalone] [--config FILE]\n", pzProgram, cArgs.m_cError.c_str(), pzProgram );
		return false;
	}
	ServerCore::SetArgs( cArgs );
	return true;
}

int os::server_main( ServerCore *pcServer, Looper *pcLooper )
{
	std::string cName = pcServer->GetServerName();
	ServerLog::SetTag( cName );		/* (under init, the service name wins) */
	status_t nError;
	try
	{
		nError = pcServer->LoadDefaultConfig();
		if( nError < 0 )
			fprintf( stderr, "%s: %s has errors; starting with the defaults\n", cName.c_str(), pcServer->GetConfigPath().c_str() );
		nError = pcServer->Init();
	}
	catch( std::exception &cExc )
	{
		fprintf( stderr, "%s: failed to start: %s\n", cName.c_str(), cExc.what() );
		return 1;
	}
	catch( ... )
	{
		fprintf( stderr, "%s: failed to start: an exception in Init()\n", cName.c_str() );
		return 1;
	}
	if( nError < 0 )
	{
		fprintf( stderr, "%s: failed to start (%d)\n", cName.c_str(), (int)nError );
		return 1;
	}

	/* Public, then ready: messages that come before Run() wait in the port */
	pcLooper->SetPublic( true );
	if( pcServer->GetScope() == ServerCore::PER_USER )
	{
		/* make_port_public() fails (-EEXIST) when the name is taken, and
		   SetPublic() doesn't say: the port is left private and nobody can
		   find it.  For a user server that means the same user already has
		   one running (a second login, say).  Say so and exit. */
		std::string cPort = pcServer->GetPortName();
		if( find_port( cPort.c_str() ) != pcLooper->GetMsgPort() )
		{
			fprintf( stderr, "%s: %s is already taken (one is running for uid %d)\n", cName.c_str(), cPort.c_str(), pcServer->GetOwnerUid() );
			return 1;
		}
	}
	server_ready( pcServer, pcLooper->GetMsgPort() );

	/* An os::Application runs its loop in this thread and deletes itself
	   when it ends; an os::Looper starts a thread of its own */
	thread_id hSelf = get_thread_id( NULL );
	thread_id hThread;
	try
	{
		hThread = pcLooper->Run();
	}
	catch( ... )
	{
		fprintf( stderr, "%s: an exception ended it\n", cName.c_str() );
		return 1;
	}
	if( hThread < 0 )
	{
		fprintf( stderr, "%s: can't start its looper thread\n", cName.c_str() );
		return 1;
	}
	if( hThread != hSelf )
		wait_for_thread( hThread );
	return ServerCore::GetLastExitStatus();
}

/* ---------------------------------------------------------------------- */

Server::Server( const String &cName, int nPriority, int nPortSize )
	: Looper( cName, nPriority, nPortSize ), ServerCore( cName.c_str() )
{
}

Server::Server( const String &cName, Scope eScope, int nPriority, int nPortSize )
	: Looper( ServerCore::MakeLooperName( cName.c_str(), eScope, getuid() ).c_str(), nPriority, nPortSize ),
	  ServerCore( cName.c_str(), eScope, getuid() )
{
}

Server::~Server()
{
}

bool Server::OkToQuit()
{
	return IsQuitting();
}

void Server::QuitLooper()
{
	PostMessage( M_QUIT );
}

void Server::DispatchMessage( Message *pcMessage, Handler *pcHandler )
{
	if( ( pcHandler == NULL || pcHandler == this ) && HandleServerMessage( pcMessage ) )
		return;
	Looper::DispatchMessage( pcMessage, pcHandler );
}

void Server::HandleMessage( Message *pcMessage )
{
	Looper::HandleMessage( pcMessage );
}
