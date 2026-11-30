/*
 *  service: control init_server's services from a shell.
 *
 *      service list
 *      service status NAME
 *      service start NAME
 *      service stop NAME [--with-dependents]
 *      service restart NAME
 *      service enable NAME / service disable NAME
 *      service order
 *      service watch
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <atheos/msgport.h>
#include <util/message.h>
#include <util/messenger.h>
#include <util/looper.h>
#include <atheos/threads.h>
#include <servers/libserver/protocol.h>

using namespace os;

static void usage()
{
	fprintf( stderr,
		"usage: service list\n"
		"       service order\n"
		"       service status NAME\n"
		"       service start NAME\n"
		"       service stop NAME [--with-dependents]\n"
		"       service restart NAME\n"
		"       service enable NAME\n"
		"       service disable NAME\n"
		"       service watch              (print state changes until interrupted)\n" );
}

static int request( Message *pcRequest, Message *pcReply )
{
	port_id hPort = find_port( INIT_SERVER_PORT );
	if( hPort < 0 )
	{
		fprintf( stderr, "service: init_server isn't running (no %s port)\n", INIT_SERVER_PORT );
		return -1;
	}
	if( Messenger( hPort ).SendMessage( pcRequest, pcReply, 5000000, 5000000 ) < 0 )
	{
		fprintf( stderr, "service: init_server didn't answer\n" );
		return -1;
	}
	int32 nError = 0;
	pcReply->FindInt32( "error", &nError );
	if( nError < 0 )
	{
		std::string cReason;
		pcReply->FindString( "reason", &cReason );
		fprintf( stderr, "service: %s\n", cReason.empty() ? strerror( -nError ) : cReason.c_str() );
		return -1;
	}
	return 0;
}

/* service watch: a looper that prints init's INIT_SERVICE_CHANGED messages */
class Watcher : public Looper
{
public:
	Watcher() : Looper( "service_watch" ) {}
	virtual bool OkToQuit() { return true; }
	virtual void HandleMessage( Message *pcMessage )
	{
		if( pcMessage->GetCode() == INIT_WATCH )
		{
			int32 nError = 0;
			pcMessage->FindInt32( "error", &nError );
			if( nError < 0 )
			{
				fprintf( stderr, "service: init_server refused the watch (%s)\n", strerror( -nError ) );
				exit( 1 );
			}
			return;
		}
		if( pcMessage->GetCode() != INIT_SERVICE_CHANGED )
		{
			Looper::HandleMessage( pcMessage );
			return;
		}
		bool bSnapshot = false;
		pcMessage->FindBool( "snapshot", &bSnapshot );
		std::string cName;
		for( int i = 0; pcMessage->FindString( "name", &cName, i ) == 0; i++ )
		{
			int32 nState = 0, nPid = -1, nRestarts = 0, nLastExit = 0;
			bool bEnabled = true;
			std::string cReason, cRestart;
			pcMessage->FindInt32( "state", &nState, i );
			pcMessage->FindInt32( "pid", &nPid, i );
			pcMessage->FindInt32( "restarts", &nRestarts, i );
			pcMessage->FindInt32( "last_exit", &nLastExit, i );
			pcMessage->FindBool( "enabled", &bEnabled, i );
			pcMessage->FindString( "reason", &cReason, i );
			pcMessage->FindString( "restart", &cRestart, i );
			printf( "%s %-14s %-9s pid %-5d restarts %-3d last exit %-4d %s restart=%s%s%s%s\n",
				bSnapshot ? "=" : "*", cName.c_str(), init_state_name( nState ), (int)nPid, (int)nRestarts,
				(int)nLastExit, bEnabled ? "enabled" : "disabled", cRestart.c_str(),
				cReason.empty() ? "" : " (", cReason.c_str(), cReason.empty() ? "" : ")" );
		}
		fflush( stdout );
	}
};

static int watch()
{
	port_id hInit = find_port( INIT_SERVER_PORT );
	if( hInit < 0 )
	{
		fprintf( stderr, "service: init_server isn't running (no %s port)\n", INIT_SERVER_PORT );
		return 1;
	}
	Watcher *pcWatcher = new Watcher();
	thread_id hThread = pcWatcher->Run();
	Message cReq( INIT_WATCH );
	cReq.AddInt32( "port", pcWatcher->GetMsgPort() );
	if( Messenger( hInit ).SendMessage( &cReq, pcWatcher ) < 0 )
	{
		fprintf( stderr, "service: can't send to init_server\n" );
		return 1;
	}
	printf( "watching (= the current state, * a change; Ctrl-C to stop)\n" );
	fflush( stdout );
	wait_for_thread( hThread );
	return 0;
}

int main( int argc, char **argv )
{
	if( argc < 2 )
	{
		usage();
		return 1;
	}
	std::string cCmd = argv[1];
	Message cReply;

	if( cCmd == "list" )
	{
		Message cReq( INIT_LIST_SERVICES );
		if( request( &cReq, &cReply ) < 0 )
			return 1;
		printf( "%-18s %-9s %6s %8s  %s\n", "SERVICE", "STATE", "PID", "RESTARTS", "" );
		std::string cName, cReason;
		for( int i = 0; cReply.FindString( "name", &cName, i ) == 0; i++ )
		{
			int32 nState = 0, nPid = -1, nRestarts = 0;
			cReply.FindInt32( "state", &nState, i );
			cReply.FindInt32( "pid", &nPid, i );
			cReply.FindInt32( "restarts", &nRestarts, i );
			cReason = "";
			cReply.FindString( "reason", &cReason, i );
			char zPid[16] = "-";
			if( nPid >= 0 )
				sprintf( zPid, "%d", (int)nPid );
			printf( "%-18s %-9s %6s %8d  %s\n", cName.c_str(), init_state_name( nState ), zPid, (int)nRestarts, cReason.c_str() );
		}
		return 0;
	}
	if( cCmd == "watch" )
		return watch();
	if( cCmd == "order" )
	{
		Message cReq( INIT_GET_ORDER );
		if( request( &cReq, &cReply ) < 0 )
			return 1;
		std::string cName;
		for( int i = 0; cReply.FindString( "name", &cName, i ) == 0; i++ )
			printf( "%d. %s\n", i + 1, cName.c_str() );
		return 0;
	}

	if( argc < 3 )
	{
		usage();
		return 1;
	}
	const char *pzName = argv[2];
	int nCode;
	if( cCmd == "status" )
		nCode = INIT_GET_SERVICE;
	else if( cCmd == "start" )
		nCode = INIT_START_SERVICE;
	else if( cCmd == "stop" )
		nCode = INIT_STOP_SERVICE;
	else if( cCmd == "restart" )
		nCode = INIT_RESTART_SERVICE;
	else if( cCmd == "enable" || cCmd == "disable" )
		nCode = INIT_SET_SERVICE_OPTION;
	else
	{
		usage();
		return 1;
	}

	Message cReq( nCode );
	cReq.AddString( "name", pzName );
	if( nCode == INIT_STOP_SERVICE && argc > 3 && strcmp( argv[3], "--with-dependents" ) == 0 )
		cReq.AddBool( "with_dependents", true );
	if( nCode == INIT_SET_SERVICE_OPTION )
		cReq.AddBool( "enabled", cCmd == "enable" );
	if( request( &cReq, &cReply ) < 0 )
		return 1;

	if( nCode == INIT_SET_SERVICE_OPTION )
	{
		std::string cFile, cNote;
		cReply.FindString( "file", &cFile );
		cReply.FindString( "note", &cNote );
		printf( "%s: %s (wrote %s)\n", pzName, cNote.c_str(), cFile.c_str() );
	}

	if( nCode == INIT_GET_SERVICE )
	{
		std::string cDesc, cExec, cReq2, cWants, cReason, cControl, cFile, cType, cRestart, cLog, cOverride;
		bool bEnabled = true, bOverride = false;
		int32 nState = 0, nPid = -1, nPort = -1, nRestarts = 0, nLastExit = 0;
		cReply.FindInt32( "state", &nState );
		cReply.FindInt32( "pid", &nPid );
		cReply.FindInt32( "port", &nPort );
		cReply.FindInt32( "restarts", &nRestarts );
		cReply.FindInt32( "last_exit", &nLastExit );
		cReply.FindString( "description", &cDesc );
		cReply.FindString( "exec", &cExec );
		cReply.FindString( "requires", &cReq2 );
		cReply.FindString( "wants", &cWants );
		cReply.FindString( "reason", &cReason );
		cReply.FindString( "control", &cControl );
		cReply.FindString( "file", &cFile );
		cReply.FindString( "type", &cType );
		cReply.FindString( "restart", &cRestart );
		cReply.FindString( "log", &cLog );
		cReply.FindString( "override_file", &cOverride );
		cReply.FindBool( "enabled", &bEnabled );
		cReply.FindBool( "override", &bOverride );
		printf( "%s: %s\n", pzName, cDesc.c_str() );
		printf( "  state:     %s%s%s%s\n", init_state_name( nState ), cReason.empty() ? "" : " (", cReason.c_str(), cReason.empty() ? "" : ")" );
		printf( "  pid:       %d\n", (int)nPid );
		printf( "  port:      %d\n", (int)nPort );
		printf( "  restarts:  %d\n", (int)nRestarts );
		if( nLastExit < 0 )
			printf( "  last exit: signal %d\n", (int)-nLastExit );
		else
			printf( "  last exit: %d\n", (int)nLastExit );
		printf( "  exec:      %s\n", cExec.c_str() );
		printf( "  requires:  %s\n", cReq2.c_str() );
		printf( "  wants:     %s\n", cWants.c_str() );
		printf( "  type:      %s\n", cType.c_str() );
		printf( "  enabled:   %s\n", bEnabled ? "yes" : "no" );
		printf( "  restart:   %s\n", cRestart.c_str() );
		printf( "  log:       %s\n", cLog.c_str() );
		printf( "  control:   %s\n", cControl.c_str() );
		printf( "  file:      %s\n", cFile.c_str() );
		if( bOverride )
			printf( "  override:  %s\n", cOverride.c_str() );
	}
	return 0;
}
