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
 *
 *  A client of init_server through os::ServiceManager (libsyllable), as the
 *  Services preferences are.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <string>
#include <vector>
#include <util/message.h>
#include <util/looper.h>
#include <util/servicemanager.h>
#include <atheos/threads.h>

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

/* What a ServiceManager call returned: 0, or the error printed and -1 */
static int check( status_t nError, const std::string &cReason )
{
	if( nError >= 0 )
		return 0;
	if( nError == -ETIMEDOUT && cReason.compare( 0, 25, "init_server didn't answer" ) == 0 )
		fprintf( stderr, "service: init_server didn't answer\n" );
	else
		fprintf( stderr, "service: %s\n", cReason.empty() ? strerror( -nError ) : cReason.c_str() );
	return -1;
}

/* service watch: a looper that prints what ServiceManager::Watch() sends */
class Watcher : public Looper
{
public:
	Watcher() : Looper( "service_watch" ) {}
	virtual bool OkToQuit() { return true; }
	virtual void HandleMessage( Message *pcMessage )
	{
		if( pcMessage->GetCode() != ServiceManager::M_SERVICES_CHANGED )
		{
			Looper::HandleMessage( pcMessage );
			return;
		}
		bool bSnapshot = false;
		pcMessage->FindBool( "snapshot", &bSnapshot );
		std::vector<ServiceInfo> cList = ServiceInfo::ListFromMessage( *pcMessage );
		for( size_t i = 0; i < cList.size(); i++ )
		{
			const ServiceInfo &s = cList[i];
			printf( "%s %-14s %-9s pid %-5d restarts %-3d last exit %-4d %s restart=%s%s%s%s\n",
				bSnapshot ? "=" : "*", s.m_cName.c_str(), s.GetStateName(), s.m_nPid, s.m_nRestarts,
				s.m_nLastExit, s.m_bEnabled ? "enabled" : "disabled", s.m_cRestart.c_str(),
				s.m_cReason.empty() ? "" : " (", s.m_cReason.c_str(), s.m_cReason.empty() ? "" : ")" );
		}
		fflush( stdout );
	}
};

static int watch( ServiceManager *pcManager )
{
	std::string cReason;
	if( check( pcManager->Connect( &cReason ), cReason ) < 0 )
		return 1;
	Watcher *pcWatcher = new Watcher();
	thread_id hThread = pcWatcher->Run();
	printf( "watching (= the current state, * a change; Ctrl-C to stop)\n" );
	fflush( stdout );
	status_t nError = pcManager->Watch( pcWatcher, "", &cReason );
	if( nError < 0 )
	{
		fprintf( stderr, "service: init_server refused the watch (%s)\n", cReason.c_str() );
		return 1;
	}
	wait_for_thread( hThread );
	return 0;
}

static void print_status( const ServiceInfo &s )
{
	printf( "%s: %s\n", s.m_cName.c_str(), s.m_cDescription.c_str() );
	printf( "  state:     %s%s%s%s\n", s.GetStateName(), s.m_cReason.empty() ? "" : " (", s.m_cReason.c_str(), s.m_cReason.empty() ? "" : ")" );
	printf( "  pid:       %d\n", s.m_nPid );
	printf( "  port:      %d\n", s.m_nPort );
	printf( "  restarts:  %d\n", s.m_nRestarts );
	if( s.m_nLastExit < 0 )
		printf( "  last exit: signal %d\n", -s.m_nLastExit );
	else
		printf( "  last exit: %d\n", s.m_nLastExit );
	printf( "  exec:      %s\n", s.m_cExec.c_str() );
	printf( "  requires:  %s\n", s.m_cRequires.c_str() );
	printf( "  wants:     %s\n", s.m_cWants.c_str() );
	printf( "  type:      %s\n", s.m_cType.c_str() );
	printf( "  enabled:   %s\n", s.m_bEnabled ? "yes" : "no" );
	printf( "  restart:   %s\n", s.m_cRestart.c_str() );
	printf( "  log:       %s\n", s.m_cLog.c_str() );
	printf( "  control:   %s\n", s.m_cControl.c_str() );
	printf( "  file:      %s\n", s.m_cFile.c_str() );
	if( s.m_bOverride )
		printf( "  override:  %s\n", s.m_cOverrideFile.c_str() );
}

static int run( ServiceManager *pcManager, int argc, char **argv )
{
	std::string cCmd = argv[1];
	std::string cReason;

	if( cCmd == "list" )
	{
		std::vector<ServiceInfo> cList;
		if( check( pcManager->ListServices( &cList, &cReason ), cReason ) < 0 )
			return 1;
		printf( "%-18s %-9s %6s %8s  %s\n", "SERVICE", "STATE", "PID", "RESTARTS", "" );
		for( size_t i = 0; i < cList.size(); i++ )
		{
			const ServiceInfo &s = cList[i];
			char zPid[16] = "-";
			if( s.m_nPid >= 0 )
				sprintf( zPid, "%d", s.m_nPid );
			printf( "%-18s %-9s %6s %8d  %s\n", s.m_cName.c_str(), s.GetStateName(), zPid, s.m_nRestarts, s.m_cReason.c_str() );
		}
		return 0;
	}
	if( cCmd == "watch" )
		return watch( pcManager );
	if( cCmd == "order" )
	{
		std::vector<std::string> cOrder;
		if( check( pcManager->GetOrder( &cOrder, &cReason ), cReason ) < 0 )
			return 1;
		for( size_t i = 0; i < cOrder.size(); i++ )
			printf( "%d. %s\n", (int)i + 1, cOrder[i].c_str() );
		return 0;
	}

	if( argc < 3 )
	{
		usage();
		return 1;
	}
	std::string cName = argv[2];
	status_t nError;
	if( cCmd == "status" )
	{
		ServiceInfo cInfo;
		if( check( pcManager->GetService( cName, &cInfo, &cReason ), cReason ) < 0 )
			return 1;
		cInfo.m_cName = cName;
		print_status( cInfo );
		return 0;
	}
	else if( cCmd == "start" )
		nError = pcManager->Start( cName, &cReason );
	else if( cCmd == "stop" )
		nError = pcManager->Stop( cName, argc > 3 && strcmp( argv[3], "--with-dependents" ) == 0, &cReason );
	else if( cCmd == "restart" )
		nError = pcManager->Restart( cName, &cReason );
	else if( cCmd == "enable" || cCmd == "disable" )
	{
		std::string cNote, cFile;
		nError = pcManager->SetOption( cName, "enabled", cCmd == "enable" ? "yes" : "no", &cNote, &cFile, &cReason );
		if( nError == 0 )
			printf( "%s: %s (wrote %s)\n", cName.c_str(), cNote.c_str(), cFile.c_str() );
	}
	else
	{
		usage();
		return 1;
	}
	return check( nError, cReason ) < 0 ? 1 : 0;
}

int main( int argc, char **argv )
{
	if( argc < 2 )
	{
		usage();
		return 1;
	}
	ServiceManager *pcManager = ServiceManager::Get();
	int nStatus = run( pcManager, argc, argv );
	pcManager->Put();
	return nStatus;
}
