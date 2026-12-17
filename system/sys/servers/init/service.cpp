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
 *      service shutdown | poweroff | reboot | logout [--close-timeout S]
 *      service session
 *      service log NAME [-n N] [-f] [--file]
 *      service debug NAME [on|off]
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
#include <util/messenger.h>
#include <servers/libserver/protocol.h>
#include <atheos/threads.h>
#include <atheos/msgport.h>
#include <atheos/time.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <servers/libserver/log.h>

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
		"       service watch              (print state changes until interrupted)\n"
		"       service shutdown           (or poweroff: end the session, stop every service, power off)\n"
		"       service reboot             (the same, then reboot)\n"
		"       service logout             (end the session; the login screen comes back)\n"
		"                  [--close-timeout S]  (seconds the applications get to close)\n"
		"       service session            (who is logged in, and their session services)\n"
		"       service session status|start|stop|restart NAME\n"
		"                                  (one of the session services loginserver runs\n"
		"                                  for the user who is logged in)\n"
		"       service debug NAME [on|off]\n"
		"                                  (NAME's debug lines, CALLED() and SERVER_TRACE(), at level\n"
		"                                  debug in its log, until it exits; no on/off: show it)\n"
		"       service log NAME [-n N] [-f] [--file | --buffer]\n"
		"                                  (NAME's last N lines, 50 by default, from\n"
		"                                  /var/log/services/NAME.log while syslogserver runs (its\n"
		"                                  output, ServerLog, syslog() and dbprintf() lines), else\n"
		"                                  from init's buffer; -f: follow; --file: the file always;\n"
		"                                  --buffer: init's buffer always (its output only); NAME\n"
		"                                  init: init's own lines)\n" );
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

/* service shutdown|poweroff|reboot|logout [--close-timeout S].  A logout
   waits until the session has ended and says what didn't close; the others
   return once init has taken them on (the system then goes down). */
static int do_shutdown( ServiceManager *pcManager, const std::string &cCmd, int argc, char **argv )
{
	int nTimeout = 0;
	for( int i = 2; i < argc; i++ )
	{
		if( strcmp( argv[i], "--close-timeout" ) == 0 && i + 1 < argc )
			nTimeout = atoi( argv[++i] );
		else
		{
			usage();
			return 1;
		}
	}
	int nMode = cCmd == "reboot" ? ServiceManager::REBOOT : ( cCmd == "logout" ? ServiceManager::LOGOUT : ServiceManager::POWEROFF );
	std::string cReason;
	std::vector<std::string> cOpen;
	status_t nError = pcManager->Shutdown( nMode, &cReason, nMode == ServiceManager::LOGOUT ? &cOpen : NULL, nTimeout );
	if( check( nError, cReason ) < 0 )
		return 1;
	if( nMode != ServiceManager::LOGOUT )
	{
		printf( "%s\n", nMode == ServiceManager::REBOOT ? "rebooting" : "powering off" );
		return 0;
	}
	if( cOpen.empty() )
		printf( "logged out\n" );
	else
	{
		printf( "logged out; still open after the timeout:" );
		for( size_t i = 0; i < cOpen.size(); i++ )
			printf( " %s", cOpen[i].c_str() );
		printf( "\n" );
	}
	return 0;
}

/* The last nLines lines of a file (and with bFollow, then what is added) */
static int tail_file( const std::string &cPath, int nLines, bool bFollow )
{
	int hFd = open( cPath.c_str(), O_RDONLY );
	if( hFd < 0 )
	{
		fprintf( stderr, "service: can't read %s: %s\n", cPath.c_str(), strerror( errno ) );
		return 1;
	}
	struct stat sStat;
	fstat( hFd, &sStat );
	off_t nSize = sStat.st_size, nStart = nSize > 262144 ? nSize - 262144 : 0;
	lseek( hFd, nStart, SEEK_SET );
	std::string cText;
	char zBuffer[8192];
	ssize_t n;
	while( ( n = read( hFd, zBuffer, sizeof( zBuffer ) ) ) > 0 )
		cText.append( zBuffer, n );
	off_t nPos = nStart + cText.size();
	std::vector<std::string> cAll;
	size_t i = 0, nEnd;
	if( nStart > 0 )
		i = cText.find( '\n' ) == std::string::npos ? cText.size() : cText.find( '\n' ) + 1;
	while( ( nEnd = cText.find( '\n', i ) ) != std::string::npos )
	{
		cAll.push_back( cText.substr( i, nEnd - i ) );
		i = nEnd + 1;
	}
	nPos -= cText.size() - i;		/* an unfinished last line: printed when it is finished */
	for( size_t j = cAll.size() > (size_t)nLines ? cAll.size() - nLines : 0; j < cAll.size(); j++ )
		printf( "%s\n", cAll[j].c_str() );
	fflush( stdout );
	while( bFollow )
	{
		snooze( 250000 );
		struct stat sNow;
		if( stat( cPath.c_str(), &sNow ) < 0 )
			continue;
		if( sNow.st_ino != sStat.st_ino || sNow.st_size < nPos )
		{
			/* rotated: from the start of the new file */
			close( hFd );
			hFd = open( cPath.c_str(), O_RDONLY );
			if( hFd < 0 )
				continue;
			nPos = 0;
		}
		sStat = sNow;
		lseek( hFd, nPos, SEEK_SET );
		std::string cNew;
		while( ( n = read( hFd, zBuffer, sizeof( zBuffer ) ) ) > 0 )
			cNew.append( zBuffer, n );
		size_t nCut = cNew.rfind( '\n' );
		if( nCut == std::string::npos )
			continue;
		fwrite( cNew.data(), 1, nCut + 1, stdout );
		fflush( stdout );
		nPos += nCut + 1;
	}
	close( hFd );
	return 0;
}

static void print_entries( const std::vector<ServiceManager::LogEntry> &cEntries )
{
	for( size_t i = 0; i < cEntries.size(); i++ )
	{
		const ServiceManager::LogEntry &e = cEntries[i];
		LogRecord cRecord;
		cRecord.m_nTime = e.m_nTime;
		cRecord.m_nLevel = e.m_nLevel;
		cRecord.m_cTag = e.m_cTag;
		cRecord.m_nPid = e.m_nPid;
		cRecord.m_cText = e.m_cText;
		fputs( log_format_line( cRecord ).c_str(), stdout );
	}
	fflush( stdout );
}

/* service log NAME [-n N] [-f] [--file]: init's buffer of NAME (the last
   64 KB of its output), or with --file, or for a log = file:PATH service,
   the file */
static int do_log( ServiceManager *pcManager, int argc, char **argv )
{
	std::string cName;
	int nLines = 50;
	bool bFollow = false, bFile = false, bBuffer = false;
	for( int i = 2; i < argc; i++ )
	{
		if( strcmp( argv[i], "-n" ) == 0 && i + 1 < argc )
			nLines = atoi( argv[++i] );
		else if( strcmp( argv[i], "-f" ) == 0 || strcmp( argv[i], "--follow" ) == 0 )
			bFollow = true;
		else if( strcmp( argv[i], "--file" ) == 0 )
			bFile = true;
		else if( strcmp( argv[i], "--buffer" ) == 0 )
			bBuffer = true;
		else if( argv[i][0] != '-' && cName.empty() )
			cName = argv[i];
		else
		{
			usage();
			return 1;
		}
	}
	if( cName.empty() || ( bFile && bBuffer ) )
	{
		usage();
		return 1;
	}
	if( nLines <= 0 )
		nLines = 50;
	std::string cReason, cLog;
	std::vector<ServiceManager::LogEntry> cEntries;
	int64 nLast = 0;
	status_t nError = pcManager->GetLog( cName, &cEntries, bFile ? 1 : nLines, 0, &nLast, &cLog, &cReason );
	if( !bFile && nError == 0 && cLog.compare( 0, 5, "file:" ) == 0 )
		return tail_file( cLog.substr( 5 ), nLines, bFollow );		/* it logs to a file of its own */
	/* --file; init can't say (not running, or no such service); or
	   syslogserver runs: the file, which has more than init's buffer (the
	   lines ServerLog, syslog() and dbprintf() send it directly) */
	std::string cFile = std::string( SYSLOG_DIR ) + "/" + log_tag_path( cName );
	bool bReadable = access( cFile.c_str(), R_OK ) == 0;
	if( bFile || ( nError < 0 && bReadable ) ||
		( !bBuffer && bReadable && cLog != "none" && find_port( SYSLOG_SERVER_PORT ) >= 0 ) )
		return tail_file( cFile, nLines, bFollow );
	if( check( nError, cReason ) < 0 )
		return 1;
	if( cLog == "none" )
		printf( "(%s has log = none: its output isn't kept)\n", cName.c_str() );
	print_entries( cEntries );
	while( bFollow )
	{
		snooze( 250000 );
		cEntries.clear();
		nError = pcManager->GetLog( cName, &cEntries, 0, nLast, &nLast, NULL, &cReason );
		if( check( nError, cReason ) < 0 )
			return 1;
		print_entries( cEntries );
	}
	return 0;
}

/* A request to loginserver (the session services): 0, or the error
   printed and -1 */
static int ask_loginserver( Message *pcRequest, Message *pcReply )
{
	port_id hLogin = find_port( LOGIN_SERVER_PORT );
	if( hLogin < 0 )
	{
		fprintf( stderr, "service: loginserver isn't running (no " LOGIN_SERVER_PORT " port)\n" );
		return -1;
	}
	if( Messenger( hLogin ).SendMessage( pcRequest, pcReply ) < 0 )
	{
		fprintf( stderr, "service: loginserver didn't answer\n" );
		return -1;
	}
	int32 nError = 0;
	std::string cReason;
	pcReply->FindInt32( "error", &nError );
	pcReply->FindString( "reason", &cReason );
	return check( nError, cReason );
}

static void print_list( const std::vector<ServiceInfo> &cList )
{
	printf( "%-18s %-9s %6s %8s  %s\n", "SERVICE", "STATE", "PID", "RESTARTS", "" );
	for( size_t i = 0; i < cList.size(); i++ )
	{
		const ServiceInfo &s = cList[i];
		char zPid[16] = "-";
		if( s.m_nPid >= 0 )
			sprintf( zPid, "%d", s.m_nPid );
		printf( "%-18s %-9s %6s %8d  %s\n", s.m_cName.c_str(), s.GetStateName(), zPid, s.m_nRestarts, s.m_cReason.c_str() );
	}
}

/* service session [status|start|stop|restart NAME] */
static int do_session( ServiceManager *pcManager, int argc, char **argv )
{
	std::string cReason;
	if( argc < 3 )
	{
		std::string cUser, cHome;
		int nUid = -1, nGid = -1;
		if( check( pcManager->GetSession( &cUser, &nUid, &nGid, &cHome, &cReason ), cReason ) < 0 )
			return 1;
		if( cUser.empty() )
		{
			printf( "nobody is logged in\n" );
			return 0;
		}
		printf( "%s (uid %d, gid %d), home %s\n", cUser.c_str(), nUid, nGid, cHome.c_str() );
		if( find_port( LOGIN_SERVER_PORT ) < 0 )
			return 0;		/* the old boot: dlogin runs the session */
		Message cList( INIT_LIST_SERVICES ), cReply;
		if( ask_loginserver( &cList, &cReply ) < 0 )
			return 1;
		printf( "\nsession services (loginserver):\n" );
		print_list( ServiceInfo::ListFromMessage( cReply ) );
		return 0;
	}
	std::string cCmd = argv[2];
	if( argc < 4 )
	{
		usage();
		return 1;
	}
	int nCode;
	if( cCmd == "status" )
		nCode = INIT_GET_SERVICE;
	else if( cCmd == "start" )
		nCode = INIT_START_SERVICE;
	else if( cCmd == "stop" )
		nCode = INIT_STOP_SERVICE;
	else if( cCmd == "restart" )
		nCode = INIT_RESTART_SERVICE;
	else
	{
		usage();
		return 1;
	}
	Message cRequest( nCode ), cReply;
	cRequest.AddString( "name", argv[3] );
	if( nCode == INIT_STOP_SERVICE && argc > 4 && strcmp( argv[4], "--with-dependents" ) == 0 )
		cRequest.AddBool( "with_dependents", true );
	if( ask_loginserver( &cRequest, &cReply ) < 0 )
		return 1;
	if( nCode == INIT_GET_SERVICE )
	{
		ServiceInfo cInfo;
		cInfo.FromMessage( cReply );
		cInfo.m_cName = argv[3];
		print_status( cInfo );
	}
	return 0;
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
		print_list( cList );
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

	if( cCmd == "shutdown" || cCmd == "poweroff" || cCmd == "reboot" || cCmd == "logout" )
		return do_shutdown( pcManager, cCmd, argc, argv );
	if( cCmd == "log" )
		return do_log( pcManager, argc, argv );
	if( cCmd == "session" )
		return do_session( pcManager, argc, argv );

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
	else if( cCmd == "debug" )
	{
		bool bOn = false;
		if( argc < 4 )
			nError = pcManager->GetDebug( cName, &bOn, &cReason );
		else if( strcmp( argv[3], "on" ) == 0 || strcmp( argv[3], "off" ) == 0 )
		{
			bOn = strcmp( argv[3], "on" ) == 0;
			nError = pcManager->SetDebug( cName, bOn, &cReason );
		}
		else
		{
			usage();
			return 1;
		}
		if( nError == 0 )
			printf( "%s: debug %s\n", cName.c_str(), bOn ? "on" : "off" );
	}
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
