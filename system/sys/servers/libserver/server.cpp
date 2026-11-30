/*
 *  libserver: os::Server and the helpers any server can use
 *  (see <servers/libserver/server.h>)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <atheos/msgport.h>
#include <atheos/threads.h>
#include <util/messenger.h>
#include <servers/libserver/server.h>

using namespace os;

int Server::s_nExitStatus = 0;

bool os::server_started_by_init()
{
	const char *pzName = getenv( INIT_SERVICE_ENV );
	return pzName != NULL && pzName[0] != '\0';
}

status_t os::server_notify_ready( const char *pzName, port_id hPort )
{
	if( !server_started_by_init() )
		return 0;
	if( pzName == NULL )
		pzName = getenv( INIT_SERVICE_ENV );

	port_id hInit = find_port( INIT_SERVER_PORT );
	if( hInit < 0 )
		return hInit;

	Message cMsg( M_SERVER_READY );
	cMsg.AddString( "name", pzName );
	cMsg.AddInt32( "port", hPort );
	cMsg.AddInt32( "pid", getpid() );
	return Messenger( hInit ).SendMessage( &cMsg );
}

bool os::server_handle_control( Message *pcMessage )
{
	if( pcMessage->GetCode() != M_SERVER_PING )
		return false;
	if( pcMessage->IsSourceWaiting() )
		pcMessage->SendReply( M_SERVER_PING );
	return true;
}

Server::Server( const String &cName, int nPriority )
	: Looper( cName, nPriority ), m_bQuitting( false )
{
}

Server::~Server()
{
}

status_t Server::Init()
{
	return 0;
}

void Server::SaveState()
{
}

bool Server::OkToQuit()
{
	/* Only init's M_SERVER_QUIT (or Exit()) ends a server, not a stray M_QUIT */
	return m_bQuitting;
}

void Server::Exit( int nStatus )
{
	s_nExitStatus = nStatus;
	m_bQuitting = true;
	PostMessage( M_QUIT );
}

void Server::HandleMessage( Message *pcMessage )
{
	switch( pcMessage->GetCode() )
	{
		case M_SERVER_PING:
			server_handle_control( pcMessage );
			break;
		case M_SERVER_QUIT:
		case M_SERVER_RESTART:
		{
			bool bRestart = pcMessage->GetCode() == M_SERVER_RESTART;
			SaveState();
			if( pcMessage->IsSourceWaiting() )
				pcMessage->SendReply( pcMessage->GetCode() );
			Exit( bRestart ? SERVER_EXIT_RESTART : 0 );
			break;
		}
		default:
			Looper::HandleMessage( pcMessage );
			break;
	}
}

int Server::Main( Server *pcServer, int argc, char **argv )
{
	bool bStandalone = false;
	for( int i = 1; i < argc; i++ )
	{
		if( strcmp( argv[i], "--standalone" ) == 0 )
			bStandalone = true;
	}

	String cName = pcServer->GetName();
	status_t nError;
	try
	{
		nError = pcServer->Init();
	}
	catch( ... )
	{
		nError = -1;
	}
	if( nError < 0 )
	{
		fprintf( stderr, "%s: failed to start (%d)\n", cName.c_str(), (int)nError );
		return 1;
	}

	pcServer->SetPublic( true );
	port_id hPort = pcServer->GetMsgPort();
	thread_id hThread = pcServer->Run();
	if( hThread < 0 )
	{
		fprintf( stderr, "%s: can't start its looper thread\n", cName.c_str() );
		return 1;
	}
	if( !bStandalone )
		server_notify_ready( NULL, hPort );

	wait_for_thread( hThread );
	return s_nExitStatus;
}
