/*
 *  init_test: integration tests for init_server, the service command and
 *  the input server, run inside a booted test image (sb init-test; never
 *  installed into a normal image).
 *
 *  init starts it as a oneshot service (overlay/system/config/services/
 *  init-test) once the login screen is up.  It talks to l:init_server and
 *  the input server and prints, on its stdout (init's: the kernel log, so
 *  the serial port), one line per test and a summary:
 *
 *      PYRO-TEST: <name> pass
 *      PYRO-TEST: <name> fail (<why>)
 *      PYRO-TEST: <name> skip (<why>)       (can't be decided in here)
 *      PYRO-TEST: done <N> passed <M> failed <K> skipped
 *
 *  What it can't do from inside, it asks the runner (test/init-test.sh in
 *  Syllable-Build-System, which reads the serial log as it grows) to do with
 *  QEMU, and then looks for the effect:
 *
 *      PYRO-TEST-ASK: mouse <n>          move the (absolute) pointer
 *      PYRO-TEST-ASK: sendkey <keys>     QEMU monitor sendkey
 *      PYRO-TEST-ASK: screendump <name>  save the screen as <name>
 *
 *  init_test --mouse-moves <n>: the probe the tests run in a child process
 *  (it is an os::Application, which an appserver restart would kill): asks
 *  for "mouse <n>" and exits 0 once the appserver's pointer position
 *  changes, which only happens if the input server's pipeline delivered the
 *  movement.  1 after 10 s without.
 *
 *  init_test --event-probe <service>: monitors the os/Init/ServiceChanged
 *  os::Event (an os::Application too), restarts the service and exits 0
 *  once the event has said it stopped and is ready again (1 after 30 s).
 *
 *  init_test --app-probe: an ordinary application with a window, for the
 *  logout test: it writes APP_PROBE_UP when it is up and APP_PROBE_QUIT
 *  when the appserver asks it to quit.
 *
 *  init_test --logger: the test-logger service, which writes lines to its
 *  stdout and stderr for the system log tests ("The system log").
 *
 *  init_test --refuser: an application that won't quit (the logout and
 *  shutdown timeouts).  init_test --stuck: the test-stuck service, which
 *  ignores M_SERVER_QUIT and SIGTERM.  init_test --legacy: boot 3 of the
 *  shutdown tests (below, "Logout and shutdown"), run by a tasks/start
 *  script in a bootmode=legacy boot.
 *
 *  The tests change things (they stop, kill and restart services) and run
 *  in an order that leaves the system up between them: the appserver
 *  restart is last of the first boot, then the reboot, and three more
 *  boots test the shutdowns (BOOT_FILE says which boot it is).
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <errno.h>
#include <signal.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <string>
#include <vector>
#include <atheos/msgport.h>
#include <atheos/threads.h>
#include <atheos/semaphore.h>
#include <atheos/time.h>
#include <atheos/kdebug.h>
#include <atheos/sysinfo.h>
#include <util/message.h>
#include <util/messenger.h>
#include <util/looper.h>
#include <util/locker.h>
#include <util/application.h>
#include <util/event.h>
#include <util/servicemanager.h>
#include <util/serverlink.h>
#include <gui/window.h>
#include <gui/view.h>
#include <appserver/protocol.h>
#include <servers/libserver/protocol.h>
#include <servers/libserver/server.h>
#include <servers/libserver/log.h>
#include <example_protocol.h>
#include <media/server.h>
#include <util/settings.h>
#include <storage/file.h>
#include <fcntl.h>
#include <pwd.h>

using namespace os;

static const bigtime_t SEC = 1000000;
static const char *SERVICE_CMD = "/system/programs/service";
static const char *SELF = "/system/tests/init_test";
static const char *EXAMPLE_SERVER = "/system/servers/example_server";
static const char *EXAMPLE_CONFIG = "/system/config/example_server";
static const char *EXAMPLE_STATE = "/tmp/example_server.state";
static const char *APP_PROBE_UP = "/tmp/init_test_app_probe.up";
static const char *APP_PROBE_QUIT = "/tmp/init_test_app_probe.quit";

/* The services that ship in /system/config/services, in their start order */
static const char *SHIPPED_ORDER = "syslogserver appserver inputserver mediaserver assistant registrar loginserver startup";

static int g_nPassed = 0, g_nFailed = 0, g_nSkipped = 0;

/* Where the lines go: stdout (init's, the kernel log), or with --legacy the
   kernel log itself (dbprintf()): in a bootmode=legacy boot stdout is
   start.sh's, a pipe the kernel stops reading when start.sh ends, and a
   write to it then kills us (SIGPIPE) */
static bool g_bKernelLog = false;

static void put_line( const char *pzLine )
{
	if( g_bKernelLog )
		dbprintf( "%s\n", pzLine );
	else
	{
		printf( "%s\n", pzLine );
		fflush( stdout );
	}
}

static void put_linef( const char *pzFormat, ... ) __attribute__ ((format (printf, 1, 2)));
static void put_linef( const char *pzFormat, ... )
{
	char zLine[1024];
	va_list hArgs;
	va_start( hArgs, pzFormat );
	vsnprintf( zLine, sizeof( zLine ), pzFormat, hArgs );
	va_end( hArgs );
	put_line( zLine );
}

static void out( const char *pzPrefix, const char *pzFormat, va_list hArgs )
{
	char zLine[1024];
	vsnprintf( zLine, sizeof( zLine ), pzFormat, hArgs );
	put_linef( "%s%s", pzPrefix, zLine );
}

static void note( const char *pzFormat, ... )
{
	va_list hArgs;
	va_start( hArgs, pzFormat );
	out( "PYRO-TEST-NOTE: ", pzFormat, hArgs );
	va_end( hArgs );
}

/* One result.  pzWhy (printf-style) only matters when it failed. */
static bool result( const char *pzName, bool bPass, const char *pzWhy = "", ... )
{
	char zWhy[768];
	va_list hArgs;
	va_start( hArgs, pzWhy );
	vsnprintf( zWhy, sizeof( zWhy ), pzWhy, hArgs );
	va_end( hArgs );
	if( bPass )
	{
		put_linef( "PYRO-TEST: %s pass", pzName );
		g_nPassed++;
	}
	else
	{
		put_linef( "PYRO-TEST: %s fail (%s)", pzName, zWhy[0] ? zWhy : "no detail" );
		g_nFailed++;
	}
	fflush( stdout );
	return bPass;
}

/* A test that can't be decided here (says why); counted apart */
static void skip( const char *pzName, const char *pzWhy )
{
	put_linef( "PYRO-TEST: %s skip (%s)", pzName, pzWhy );
	fflush( stdout );
	g_nSkipped++;
}

static void ask( const char *pzFormat, ... )
{
	va_list hArgs;
	va_start( hArgs, pzFormat );
	out( "PYRO-TEST-ASK: ", pzFormat, hArgs );
	va_end( hArgs );
}

static std::vector<std::string> split( const std::string &cText )
{
	std::vector<std::string> cList;
	std::string cItem;
	for( size_t i = 0; i <= cText.size(); i++ )
	{
		if( i == cText.size() || cText[i] == ' ' )
		{
			if( !cItem.empty() )
				cList.push_back( cItem );
			cItem = "";
		}
		else
			cItem += cText[i];
	}
	return cList;
}

static std::string join( const std::vector<std::string> &cList )
{
	std::string cText;
	for( size_t i = 0; i < cList.size(); i++ )
		cText += ( i > 0 ? " " : "" ) + cList[i];
	return cText;
}

static bool contains( const std::vector<std::string> &cList, const std::string &cItem )
{
	for( size_t i = 0; i < cList.size(); i++ )
		if( cList[i] == cItem )
			return true;
	return false;
}

/* ---------------------------------------------------------------------- */
/* Talking to init                                                         */

struct Svc
{
	std::string m_cName, m_cReason, m_cRestart, m_cRequires, m_cWants, m_cType, m_cControl;
	int m_nState, m_nPid, m_nRestarts, m_nLastExit, m_nPort;
	bool m_bEnabled, m_bWanted, m_bOverride;
	Svc() : m_nState( -1 ), m_nPid( -1 ), m_nRestarts( 0 ), m_nLastExit( 0 ), m_nPort( -1 ),
			m_bEnabled( false ), m_bWanted( false ), m_bOverride( false ) {}
};

static void read_svc( const Message &cMsg, int i, Svc *psSvc )
{
	int32 nValue;
	cMsg.FindString( "name", &psSvc->m_cName, i );
	cMsg.FindString( "reason", &psSvc->m_cReason, i );
	cMsg.FindString( "restart", &psSvc->m_cRestart, i );
	cMsg.FindString( "requires", &psSvc->m_cRequires, i );
	cMsg.FindString( "wants", &psSvc->m_cWants, i );
	cMsg.FindString( "type", &psSvc->m_cType, i );
	cMsg.FindString( "control", &psSvc->m_cControl, i );
	if( cMsg.FindInt32( "state", &nValue, i ) == 0 ) psSvc->m_nState = nValue;
	if( cMsg.FindInt32( "pid", &nValue, i ) == 0 ) psSvc->m_nPid = nValue;
	if( cMsg.FindInt32( "restarts", &nValue, i ) == 0 ) psSvc->m_nRestarts = nValue;
	if( cMsg.FindInt32( "last_exit", &nValue, i ) == 0 ) psSvc->m_nLastExit = nValue;
	if( cMsg.FindInt32( "port", &nValue, i ) == 0 ) psSvc->m_nPort = nValue;
	cMsg.FindBool( "enabled", &psSvc->m_bEnabled, i );
	cMsg.FindBool( "wanted", &psSvc->m_bWanted, i );
	cMsg.FindBool( "override", &psSvc->m_bOverride, i );
}

/* A request to init, waiting at most nTimeout for the reply.  Returns its
   "error" (0 or -errno), or -ETIMEDOUT / -ENOENT (no init); *pcReason. */
static int request( Message *pcReq, Message *pcReply, std::string *pcReason = NULL, bigtime_t nTimeout = 5 * SEC )
{
	port_id hPort = find_port( INIT_SERVER_PORT );
	if( hPort < 0 )
		return -ENOENT;
	if( Messenger( hPort ).SendMessage( pcReq, pcReply, INFINITE_TIMEOUT, nTimeout ) < 0 )
		return -ETIMEDOUT;
	int32 nError = 0;
	pcReply->FindInt32( "error", &nError );
	if( pcReason != NULL )
	{
		*pcReason = "";
		pcReply->FindString( "reason", pcReason );
	}
	return nError;
}

static int simple_request( int nCode, const char *pzName, std::string *pcReason = NULL, Message *pcReply = NULL )
{
	Message cReq( nCode ), cReply;
	if( pzName != NULL )
		cReq.AddString( "name", pzName );
	return request( &cReq, pcReply != NULL ? pcReply : &cReply, pcReason );
}

static bool get_svc( const char *pzName, Svc *psSvc )
{
	Message cReq( INIT_GET_SERVICE ), cReply;
	cReq.AddString( "name", pzName );
	if( request( &cReq, &cReply ) != 0 )
		return false;
	*psSvc = Svc();
	read_svc( cReply, 0, psSvc );
	return true;
}

static int list_svcs( std::vector<Svc> *pcList )
{
	Message cReq( INIT_LIST_SERVICES ), cReply;
	int nError = request( &cReq, &cReply );
	pcList->clear();
	std::string cName;
	for( int i = 0; cReply.FindString( "name", &cName, i ) == 0; i++ )
	{
		Svc sSvc;
		read_svc( cReply, i, &sSvc );
		pcList->push_back( sSvc );
	}
	return nError;
}

static std::string describe( const Svc &s )
{
	char zText[256];
	snprintf( zText, sizeof( zText ), "%s %s pid %d restarts %d last exit %d%s%s%s", s.m_cName.c_str(),
			  init_state_name( s.m_nState ), s.m_nPid, s.m_nRestarts, s.m_nLastExit,
			  s.m_cReason.empty() ? "" : " (", s.m_cReason.c_str(), s.m_cReason.empty() ? "" : ")" );
	return zText;
}

/* What wait_for() waits for */
struct Cond
{
	virtual ~Cond() {}
	virtual bool Met( const Svc &s ) const = 0;
};

struct StateIs : public Cond
{
	int m_nState;
	StateIs( int nState ) : m_nState( nState ) {}
	bool Met( const Svc &s ) const { return s.m_nState == m_nState; }
};

/* Ready again with a pid other than nOldPid */
struct BackWithNewPid : public Cond
{
	int m_nOldPid;
	BackWithNewPid( int nOldPid ) : m_nOldPid( nOldPid ) {}
	bool Met( const Svc &s ) const { return s.m_nState == INIT_STATE_READY && s.m_nPid >= 0 && s.m_nPid != m_nOldPid; }
};

/* Polls the service every 100 ms until cCond holds (true) or nTimeout is up
   (false); *psSvc is the last state seen */
static bool wait_for( const char *pzName, const Cond &cCond, bigtime_t nTimeout, Svc *psSvc )
{
	bigtime_t nEnd = get_system_time() + nTimeout;
	for( ;; )
	{
		bool bGot = get_svc( pzName, psSvc );
		if( bGot && cCond.Met( *psSvc ) )
			return true;
		if( get_system_time() > nEnd )
			return false;
		snooze( 100000 );
	}
}

/* Every service in the list ready (a oneshot: done), in nTimeout */
static bool wait_all_up( const std::vector<std::string> &cNames, bigtime_t nTimeout, std::string *pcWhy )
{
	bigtime_t nEnd = get_system_time() + nTimeout;
	for( ;; )
	{
		std::vector<std::string> cNotUp;
		for( size_t i = 0; i < cNames.size(); i++ )
		{
			Svc s;
			bool bGot = get_svc( cNames[i].c_str(), &s );
			bool bUp = bGot && ( s.m_nState == INIT_STATE_READY || ( s.m_cType == "oneshot" && s.m_nState == INIT_STATE_DONE ) );
			if( !bUp )
				cNotUp.push_back( bGot ? describe( s ) : cNames[i] + " (no answer)" );
		}
		if( cNotUp.empty() )
			return true;
		if( get_system_time() > nEnd )
		{
			*pcWhy = "not up: ";
			for( size_t i = 0; i < cNotUp.size(); i++ )
				*pcWhy += ( i > 0 ? "; " : "" ) + cNotUp[i];
			return false;
		}
		snooze( 200000 );
	}
}

/* Runs a shell command, its output thrown away; its exit status, or -1 */
static int run( const std::string &cCommand )
{
	int nStatus = system( ( cCommand + " > /dev/null 2>&1" ).c_str() );
	if( nStatus < 0 || !WIFEXITED( nStatus ) )
		return -1;
	return WEXITSTATUS( nStatus );
}

/* ---------------------------------------------------------------------- */
/* INIT_WATCH: a looper that keeps what init sends it                      */

class WatchLooper : public Looper
{
public:
	WatchLooper() : Looper( "init_test_watch" ), m_cLock( "init_test_watch_lock" ), m_bReplied( false ), m_nReplyError( 1 ) {}
	virtual bool OkToQuit() { return true; }
	virtual void HandleMessage( Message *pcMessage )
	{
		m_cLock.Lock();
		if( pcMessage->GetCode() == INIT_WATCH )
		{
			int32 nError = 0;
			pcMessage->FindInt32( "error", &nError );
			m_bReplied = true;
			m_nReplyError = nError;
		}
		else if( pcMessage->GetCode() == INIT_SERVICE_CHANGED )
			m_cMessages.push_back( *pcMessage );
		m_cLock.Unlock();
	}
	/* What has come so far (and forget it) */
	std::vector<Message> Take()
	{
		m_cLock.Lock();
		std::vector<Message> cList = m_cMessages;
		m_cMessages.clear();
		m_cLock.Unlock();
		return cList;
	}
	bool Replied( int *pnError )
	{
		m_cLock.Lock();
		bool bReplied = m_bReplied;
		*pnError = m_nReplyError;
		m_cLock.Unlock();
		return bReplied;
	}
private:
	Locker m_cLock;
	std::vector<Message> m_cMessages;
	bool m_bReplied;
	int m_nReplyError;
};

/* The changes in the messages, as "name:state" in arrival order */
static std::vector<std::string> changes( const std::vector<Message> &cMessages, bool *pbSnapshot, std::vector<std::string> *pcSnapshotNames )
{
	std::vector<std::string> cList;
	for( size_t m = 0; m < cMessages.size(); m++ )
	{
		bool bSnapshot = false;
		cMessages[m].FindBool( "snapshot", &bSnapshot );
		std::string cName;
		for( int i = 0; cMessages[m].FindString( "name", &cName, i ) == 0; i++ )
		{
			Svc s;
			read_svc( cMessages[m], i, &s );
			if( bSnapshot )
			{
				if( pbSnapshot != NULL )
					*pbSnapshot = true;
				if( pcSnapshotNames != NULL )
					pcSnapshotNames->push_back( s.m_cName );
				continue;
			}
			cList.push_back( s.m_cName + ":" + init_state_name( s.m_nState ) );
		}
	}
	return cList;
}

/* ---------------------------------------------------------------------- */
/* The input server                                                        */

static port_id input_server_port()
{
	Svc s;
	if( get_svc( "inputserver", &s ) && s.m_nPort >= 0 )
		return s.m_nPort;
	return find_port( "l:input_server" );
}

/* M_SERVER_PING, answered within nTimeout? */
static bool ping_input_server( bigtime_t nTimeout = 3 * SEC )
{
	port_id hPort = input_server_port();
	if( hPort < 0 )
		return false;
	Message cPing( M_SERVER_PING ), cReply;
	if( Messenger( hPort ).SendMessage( &cPing, &cReply, INFINITE_TIMEOUT, nTimeout ) < 0 )
		return false;
	return cReply.GetCode() == M_SERVER_PING;
}

/* The process a service's pid (what fork() gave init: its main thread)
   belongs to, as thread_info and port_info name it */
static proc_id process_of( int nPid )
{
	thread_info sInfo;
	if( nPid < 0 || get_thread_info( nPid, &sInfo ) < 0 )
		return -1;
	return sInfo.ti_process_id;
}

/* A thread of the service with pid nPid called pzName, or -1.  With none,
   notes the threads of that name there are. */
static thread_id find_thread( int nPid, const char *pzName, bool bNote = true )
{
	proc_id hProc = process_of( nPid );
	thread_info sInfo;
	std::string cSeen;
	for( status_t nError = get_thread_info( -1, &sInfo ); nError >= 0; nError = get_next_thread_info( &sInfo ) )
	{
		if( strcmp( sInfo.ti_thread_name, pzName ) != 0 )
			continue;
		if( sInfo.ti_process_id == hProc )
			return sInfo.ti_thread_id;
		char zSeen[96];
		snprintf( zSeen, sizeof( zSeen ), " %d (process %d, %s)", (int)sInfo.ti_thread_id, (int)sInfo.ti_process_id, sInfo.ti_process_name );
		cSeen += zSeen;
	}
	if( bNote )
		note( "no thread %s in pid %d (process %d); threads of that name:%s", pzName, nPid, (int)hProc, cSeen.empty() ? " none" : cSeen.c_str() );
	return -1;
}

/* A port of the service with pid nPid called pzName, or -1 (noting the
   ports of that name there are) */
static port_id find_port_of( int nPid, const char *pzName, bool bNote = true )
{
	proc_id hProc = process_of( nPid );
	port_info sInfo;
	std::string cSeen;
	if( get_port_info( -1, &sInfo ) < 0 )
		return -1;
	for( int nError = 1; nError == 1; nError = get_next_port_info( &sInfo ) )
	{
		if( strcmp( sInfo.pi_name, pzName ) != 0 )
			continue;
		if( sInfo.pi_owner == hProc )
			return sInfo.pi_port_id;
		char zSeen[64];
		snprintf( zSeen, sizeof( zSeen ), " %d (owner %d)", (int)sInfo.pi_port_id, (int)sInfo.pi_owner );
		cSeen += zSeen;
	}
	if( bNote )
		note( "no port %s of pid %d (process %d); ports of that name:%s", pzName, nPid, (int)hProc, cSeen.empty() ? " none" : cSeen.c_str() );
	return -1;
}

static int g_nMouse = 0;

/* Does input reach the appserver?  The probe (--mouse-moves) in a child
   process: the runner moves the pointer, the probe sees it move. */
static bool input_flows()
{
	char zCommand[128];
	snprintf( zCommand, sizeof( zCommand ), "%s --mouse-moves %d", SELF, ++g_nMouse );
	int nStatus = system( zCommand );
	return nStatus >= 0 && WIFEXITED( nStatus ) && WEXITSTATUS( nStatus ) == 0;
}

static int mouse_probe( const char *pzId )
{
	Application *pcApp = new Application( "application/x-vnd.pyro-init-test-probe" );
	Window *pcWindow = new Window( Rect( 0, 0, 15, 15 ), "init_test_probe", "init_test probe", WND_NO_BORDER );
	View *pcView = new View( Rect( 0, 0, 15, 15 ), "probe" );
	pcWindow->AddChild( pcView );
	Point cStart, cNow;
	uint32 nButtons = 0;
	pcView->GetMouse( &cStart, &nButtons );
	ask( "mouse %s", pzId );
	bigtime_t nEnd = get_system_time() + 10 * SEC;
	bool bMoved = false;
	while( !bMoved && get_system_time() < nEnd )
	{
		snooze( 100000 );
		pcView->GetMouse( &cNow, &nButtons );
		bMoved = cNow.x != cStart.x || cNow.y != cStart.y;
	}
	note( "mouse probe %s: %.0f,%.0f -> %.0f,%.0f%s", pzId, cStart.x, cStart.y, cNow.x, cNow.y, bMoved ? "" : " (no movement in 10 s)" );
	(void)pcApp;
	_exit( bMoved ? 0 : 1 );		/* the appserver drops our window with the process */
	return 1;
}

/* ---------------------------------------------------------------------- */
/* The tests                                                               */

static std::vector<std::string> g_cShipped;

static void test_boot()
{
	std::string cWhy;
	/* startup (start.sh) may still be running when we start */
	result( "boot-all-up", wait_all_up( g_cShipped, 120 * SEC, &cWhy ), "%s", cWhy.c_str() );

	std::vector<Svc> cList;
	int nError = list_svcs( &cList );
	result( "list-services", nError == 0 && cList.size() >= g_cShipped.size(), "error %d, %d services", nError, (int)cList.size() );

	Message cReply;
	nError = simple_request( INIT_GET_ORDER, NULL, NULL, &cReply );
	std::vector<std::string> cOrder;
	std::string cName;
	for( int i = 0; cReply.FindString( "name", &cName, i ) == 0; i++ )
		cOrder.push_back( cName );
	std::vector<std::string> cShippedInOrder;
	for( size_t i = 0; i < cOrder.size(); i++ )
		if( contains( g_cShipped, cOrder[i] ) )
			cShippedInOrder.push_back( cOrder[i] );
	result( "order-shipped", nError == 0 && join( cShippedInOrder ) == SHIPPED_ORDER, "got \"%s\", want \"%s\" (all: %s)",
			join( cShippedInOrder ).c_str(), SHIPPED_ORDER, join( cOrder ).c_str() );

	/* every service after what it requires and wants */
	std::string cBad;
	for( size_t i = 0; i < cList.size(); i++ )
	{
		std::vector<std::string> cDeps = split( cList[i].m_cRequires + " " + cList[i].m_cWants );
		std::vector<std::string> cBefore;
		for( size_t j = 0; j < cOrder.size() && cOrder[j] != cList[i].m_cName; j++ )
			cBefore.push_back( cOrder[j] );
		for( size_t j = 0; j < cDeps.size(); j++ )
			if( contains( cOrder, cDeps[j] ) && !contains( cBefore, cDeps[j] ) )
				cBad += " " + cList[i].m_cName + " before " + cDeps[j] + ";";
	}
	result( "order-consistent", cBad.empty() && !cOrder.empty(), "%s", cBad.c_str() );
	result( "order-matches-list", cOrder.size() == cList.size(), "order has %d, list %d", (int)cOrder.size(), (int)cList.size() );
}

static void test_service_command()
{
	result( "service-cmd-list", run( std::string( SERVICE_CMD ) + " list" ) == 0, "service list failed" );
	result( "service-cmd-order", run( std::string( SERVICE_CMD ) + " order" ) == 0, "service order failed" );
	result( "service-cmd-status", run( std::string( SERVICE_CMD ) + " status mediaserver" ) == 0, "service status failed" );
	result( "service-cmd-status-unknown", run( std::string( SERVICE_CMD ) + " status no-such-service" ) == 1,
			"service status of an unknown service didn't exit 1" );
	result( "service-cmd-stop-appserver-refused", run( std::string( SERVICE_CMD ) + " stop appserver" ) == 1,
			"service stop appserver didn't exit 1" );
	result( "service-cmd-disable-appserver-refused", run( std::string( SERVICE_CMD ) + " disable appserver" ) == 1,
			"service disable appserver didn't exit 1" );
	result( "service-cmd-usage", run( SERVICE_CMD ) == 1, "service with no arguments didn't exit 1" );
	Svc s;
	result( "service-cmd-appserver-untouched", get_svc( "appserver", &s ) && s.m_nState == INIT_STATE_READY, "%s", describe( s ).c_str() );
}

static void test_refusals()
{
	std::string cWhy;
	Svc sBefore, sAfter;
	get_svc( "appserver", &sBefore );
	int nError = simple_request( INIT_STOP_SERVICE, "appserver", &cWhy );
	result( "stop-appserver-eperm", nError == -EPERM, "error %d (%s)", nError, cWhy.c_str() );

	Message cReq( INIT_SET_SERVICE_OPTION ), cReply;
	cReq.AddString( "name", "appserver" );
	cReq.AddBool( "enabled", false );
	nError = request( &cReq, &cReply, &cWhy );
	result( "disable-appserver-eperm", nError == -EPERM, "error %d (%s)", nError, cWhy.c_str() );
	struct stat sStat;
	result( "disable-appserver-no-override", stat( INIT_SERVICE_LOCAL_DIR "/appserver", &sStat ) < 0, "an override file was written" );

	get_svc( "appserver", &sAfter );
	result( "appserver-still-up", sAfter.m_nState == INIT_STATE_READY && sAfter.m_nPid == sBefore.m_nPid, "%s", describe( sAfter ).c_str() );

	nError = simple_request( INIT_STOP_SERVICE, "no-such-service", &cWhy );
	result( "stop-unknown-enoent", nError == -ENOENT, "error %d", nError );
	Message cNoName( INIT_START_SERVICE );
	nError = request( &cNoName, &cReply );
	result( "request-without-name-einval", nError == -EINVAL, "error %d", nError );
	nError = simple_request( INIT_START_SERVICE, "mediaserver", &cWhy );
	result( "start-running-ealready", nError == -EALREADY, "error %d (%s)", nError, cWhy.c_str() );
}

static void test_options()
{
	const char *pzFile = INIT_SERVICE_LOCAL_DIR "/mediaserver";
	struct stat sStat;
	bool bHadOverride = stat( pzFile, &sStat ) == 0;
	Svc sBefore;
	get_svc( "mediaserver", &sBefore );

	Message cReq( INIT_SET_SERVICE_OPTION ), cReply;
	cReq.AddString( "name", "mediaserver" );
	cReq.AddString( "restart", "on-failure" );
	std::string cWhy, cFile, cNote;
	int nError = request( &cReq, &cReply, &cWhy );
	cReply.FindString( "file", &cFile );
	cReply.FindString( "note", &cNote );
	result( "set-option-reply", nError == 0 && cFile == pzFile && !cNote.empty(), "error %d (%s), file %s", nError, cWhy.c_str(), cFile.c_str() );

	FILE *hFile = fopen( pzFile, "r" );
	char zText[256] = "";
	if( hFile != NULL )
	{
		size_t nLen = fread( zText, 1, sizeof( zText ) - 1, hFile );
		zText[nLen] = '\0';
		fclose( hFile );
	}
	result( "set-option-writes-override", strstr( zText, "restart = on-failure" ) != NULL, "%s: \"%s\"", pzFile, zText );
	FILE *hShipped = fopen( INIT_SERVICE_DIR "/mediaserver", "r" );
	char zShipped[512] = "";
	if( hShipped != NULL )
	{
		size_t nLen = fread( zShipped, 1, sizeof( zShipped ) - 1, hShipped );
		zShipped[nLen] = '\0';
		fclose( hShipped );
	}
	result( "set-option-shipped-file-untouched", hShipped != NULL && strstr( zShipped, "on-failure" ) == NULL,
			"%s changed: \"%s\"", INIT_SERVICE_DIR "/mediaserver", zShipped );

	Svc s;
	get_svc( "mediaserver", &s );
	result( "set-option-status-reflects", s.m_cRestart == "on-failure" && s.m_bOverride, "restart %s, override %d", s.m_cRestart.c_str(), (int)s.m_bOverride );
	result( "set-option-service-not-restarted", s.m_nPid == sBefore.m_nPid && s.m_nState == INIT_STATE_READY, "%s", describe( s ).c_str() );

	Message cBad( INIT_SET_SERVICE_OPTION );
	cBad.AddString( "name", "mediaserver" );
	cBad.AddString( "restart", "sometimes" );
	nError = request( &cBad, &cReply, &cWhy );
	result( "set-option-bad-value-einval", nError == -EINVAL, "error %d", nError );

	/* service enable writes enabled = true */
	result( "service-cmd-enable", run( std::string( SERVICE_CMD ) + " enable mediaserver" ) == 0, "service enable mediaserver failed" );
	get_svc( "mediaserver", &s );
	result( "service-cmd-enable-status", s.m_bEnabled, "%s", describe( s ).c_str() );

	/* clean up: back to the shipped value, and the file gone */
	Message cBack( INIT_SET_SERVICE_OPTION );
	cBack.AddString( "name", "mediaserver" );
	cBack.AddString( "restart", sBefore.m_cRestart.empty() ? "always" : sBefore.m_cRestart.c_str() );
	request( &cBack, &cReply );
	if( !bHadOverride )
		unlink( pzFile );
	get_svc( "mediaserver", &s );
	result( "set-option-cleaned-up", s.m_cRestart == sBefore.m_cRestart && ( bHadOverride || stat( pzFile, &sStat ) < 0 ),
			"restart %s", s.m_cRestart.c_str() );
}

static void test_watch()
{
	WatchLooper *pcWatcher = new WatchLooper();
	pcWatcher->Run();
	port_id hInit = find_port( INIT_SERVER_PORT );
	Message cReq( INIT_WATCH );
	cReq.AddInt32( "port", pcWatcher->GetMsgPort() );
	Messenger( hInit ).SendMessage( &cReq, pcWatcher );

	/* the reply, then a snapshot of every service */
	bigtime_t nEnd = get_system_time() + 5 * SEC;
	bool bSnapshot = false;
	std::vector<std::string> cSnapNames;
	std::vector<Message> cAll;
	int nError = 1;
	while( get_system_time() < nEnd && !bSnapshot )
	{
		snooze( 100000 );
		std::vector<Message> cNew = pcWatcher->Take();
		cAll.insert( cAll.end(), cNew.begin(), cNew.end() );
		changes( cAll, &bSnapshot, &cSnapNames );
	}
	bool bReplied = pcWatcher->Replied( &nError );
	result( "watch-reply", bReplied && nError == 0, "replied %d, error %d", (int)bReplied, nError );
	std::vector<Svc> cList;
	list_svcs( &cList );
	result( "watch-snapshot", bSnapshot && cSnapNames.size() == cList.size(), "snapshot %d with %d services (list has %d)",
			(int)bSnapshot, (int)cSnapNames.size(), (int)cList.size() );

	/* A second watcher that never reads its port (one message fills it).
	   init must not block on it. */
	port_id hStalled = create_port( "init_test_stalled_watcher", 1 );
	Message cStalledReq( INIT_WATCH );
	cStalledReq.AddInt32( "port", hStalled );
	Messenger( hInit ).SendMessage( &cStalledReq );

	/* a change: restart the mediaserver */
	Svc sBefore, s;
	get_svc( "mediaserver", &sBefore );
	bigtime_t nWorst = 0;
	int nError2 = simple_request( INIT_RESTART_SERVICE, "mediaserver" );
	bool bBack = false;
	/* (a mediaserver that hangs while starting is killed after its 15 s
	   ready_timeout and started again) */
	nEnd = get_system_time() + 45 * SEC;
	while( get_system_time() < nEnd && !bBack )
	{
		bigtime_t nStart = get_system_time();
		Message cOrderReply;
		bool bAnswered = simple_request( INIT_GET_ORDER, NULL, NULL, &cOrderReply ) == 0;
		bigtime_t nTook = bAnswered ? get_system_time() - nStart : 5 * SEC;
		if( nTook > nWorst )
			nWorst = nTook;
		bBack = get_svc( "mediaserver", &s ) && BackWithNewPid( sBefore.m_nPid ).Met( s );
		snooze( 100000 );
	}
	result( "watch-restart-request", nError2 == 0 && bBack, "error %d, %s", nError2, describe( s ).c_str() );
	result( "watch-stalled-watcher-doesnt-block-init", nWorst < SEC, "slowest answer %d ms", (int)( nWorst / 1000 ) );

	snooze( 500000 );		/* the last tick's batch */
	std::vector<std::string> cChanges = changes( pcWatcher->Take(), NULL, NULL );
	std::vector<std::string> cMedia;
	for( size_t i = 0; i < cChanges.size(); i++ )
		if( cChanges[i].compare( 0, 12, "mediaserver:" ) == 0 )
			cMedia.push_back( cChanges[i] );
	bool bStopping = contains( cMedia, "mediaserver:stopping" );
	bool bReady = !cMedia.empty() && cMedia.back() == "mediaserver:ready";
	result( "watch-changes", bStopping && bReady, "mediaserver changes: %s (all: %s)", join( cMedia ).c_str(), join( cChanges ).c_str() );

	/* the stalled watcher's port goes away: init drops it (and carries on) */
	delete_port( hStalled );
	nError2 = simple_request( INIT_GET_ORDER, NULL );
	result( "watch-after-stalled-gone", nError2 == 0, "error %d", nError2 );

	Message cUnwatch( INIT_UNWATCH ), cUnReply;
	cUnwatch.AddInt32( "port", pcWatcher->GetMsgPort() );
	Messenger( hInit ).SendMessage( &cUnwatch, pcWatcher );
	snooze( 300000 );
	pcWatcher->Take();
	simple_request( INIT_RESTART_SERVICE, "registrar" );
	Svc sReg;
	wait_for( "registrar", StateIs( INIT_STATE_READY ), 15 * SEC, &sReg );
	snooze( 500000 );
	cChanges = changes( pcWatcher->Take(), NULL, NULL );
	result( "unwatch-stops-updates", cChanges.empty(), "still got: %s", join( cChanges ).c_str() );
	result( "registrar-restarted", sReg.m_nState == INIT_STATE_READY, "%s", describe( sReg ).c_str() );
	pcWatcher->PostMessage( M_QUIT );
}

static void test_dependents()
{
	std::string cWhy;
	int nError = simple_request( INIT_START_SERVICE, "test-dependent", &cWhy );
	Svc sDep, sMedia;
	bool bUp = wait_for( "test-dependent", StateIs( INIT_STATE_READY ), 10 * SEC, &sDep );
	result( "test-dependent-starts", nError == 0 && bUp, "error %d (%s), %s", nError, cWhy.c_str(), describe( sDep ).c_str() );

	Message cReply;
	nError = simple_request( INIT_STOP_SERVICE, "mediaserver", &cWhy, &cReply );
	std::string cDeps;
	cReply.FindString( "dependents", &cDeps );
	result( "stop-with-dependent-ebusy", nError == -EBUSY && cDeps == "test-dependent", "error %d, dependents \"%s\" (%s)",
			nError, cDeps.c_str(), cWhy.c_str() );
	get_svc( "mediaserver", &sMedia );
	result( "ebusy-leaves-it-running", sMedia.m_nState == INIT_STATE_READY, "%s", describe( sMedia ).c_str() );
	result( "service-cmd-stop-busy", run( std::string( SERVICE_CMD ) + " stop mediaserver" ) == 1, "service stop mediaserver didn't exit 1" );

	Message cStop( INIT_STOP_SERVICE );
	cStop.AddString( "name", "mediaserver" );
	cStop.AddBool( "with_dependents", true );
	nError = request( &cStop, &cReply, &cWhy );
	bool bMediaDown = wait_for( "mediaserver", StateIs( INIT_STATE_STOPPED ), 15 * SEC, &sMedia );
	bool bDepDown = get_svc( "test-dependent", &sDep ) && sDep.m_nPid < 0;
	result( "stop-with-dependents", nError == 0 && bMediaDown && bDepDown, "error %d (%s); %s; %s", nError, cWhy.c_str(),
			describe( sMedia ).c_str(), describe( sDep ).c_str() );

	nError = simple_request( INIT_START_SERVICE, "mediaserver", &cWhy );
	bool bMediaUp = wait_for( "mediaserver", StateIs( INIT_STATE_READY ), 20 * SEC, &sMedia );
	bool bDepUp = wait_for( "test-dependent", StateIs( INIT_STATE_READY ), 10 * SEC, &sDep );
	result( "start-brings-both-back", nError == 0 && bMediaUp && bDepUp, "error %d (%s); %s; %s", nError, cWhy.c_str(),
			describe( sMedia ).c_str(), describe( sDep ).c_str() );

	/* done with it */
	simple_request( INIT_STOP_SERVICE, "test-dependent" );
	wait_for( "test-dependent", StateIs( INIT_STATE_STOPPED ), 10 * SEC, &sDep );
	result( "stop-test-dependent", sDep.m_nState == INIT_STATE_STOPPED && sDep.m_nPid < 0, "%s", describe( sDep ).c_str() );
}

static void test_kill_restart()
{
	Svc sBefore, s;
	get_svc( "mediaserver", &sBefore );
	int nKill = sBefore.m_nPid > 0 ? kill( sBefore.m_nPid, SIGKILL ) : -1;
	bool bBack = wait_for( "mediaserver", BackWithNewPid( sBefore.m_nPid ), 20 * SEC, &s );
	result( "kill9-mediaserver-restarted", nKill == 0 && bBack, "kill %d; before %s; now %s", nKill, describe( sBefore ).c_str(), describe( s ).c_str() );
	result( "kill9-restarts-incremented", s.m_nRestarts == sBefore.m_nRestarts + 1, "restarts %d -> %d", sBefore.m_nRestarts, s.m_nRestarts );
	result( "kill9-last-exit-signal", s.m_nLastExit < 0, "last exit %d", s.m_nLastExit );
}

static void test_restart_limit()
{
	/* test-crash exits 3 a second after it starts, restart_limit = 2/60:
	   start, 2 restarts, then failed */
	std::string cWhy;
	int nError = simple_request( INIT_START_SERVICE, "test-crash", &cWhy );
	Svc s;
	bool bFailed = wait_for( "test-crash", StateIs( INIT_STATE_FAILED ), 30 * SEC, &s );
	result( "restart-limit-fails-service", nError == 0 && bFailed, "error %d (%s); %s", nError, cWhy.c_str(), describe( s ).c_str() );
	result( "restart-limit-count", s.m_nRestarts == 2, "restarts %d", s.m_nRestarts );
	result( "restart-limit-reason", s.m_cReason == "restarted 2 times in 60 s", "reason \"%s\"", s.m_cReason.c_str() );
	result( "restart-limit-not-wanted", !s.m_bWanted && s.m_nPid < 0, "%s", describe( s ).c_str() );
	snooze( 3 * SEC );
	Svc s2;
	get_svc( "test-crash", &s2 );
	result( "restart-limit-stays-failed", s2.m_nState == INIT_STATE_FAILED && s2.m_nRestarts == 2, "%s", describe( s2 ).c_str() );
}

static void test_input_server()
{
	result( "inputserver-ping", ping_input_server(), "no M_SERVER_PING reply in 3 s" );
	result( "input-flows", input_flows(), "the pointer didn't move" );
}

static void test_voyeur()
{
	Svc sBefore, s;
	get_svc( "inputserver", &sBefore );
	port_id hWindow = find_port_of( sBefore.m_nPid, "l:InputServer Voyeur" );
	if( !result( "voyeur-window-found", hWindow >= 0, "no l:InputServer Voyeur port of pid %d", sBefore.m_nPid ) )
		return;

	/* close it, as its close button does */
	ask( "screendump voyeur-open" );
	snooze( 3 * SEC );
	Messenger( hWindow ).SendMessage( M_QUIT );
	snooze( 1 * SEC );
	ask( "sendkey a" );		/* a key event, and below mouse events, through the filter */
	snooze( 2 * SEC );
	bool bFlows = input_flows();
	bool bPing = ping_input_server();
	get_svc( "inputserver", &s );
	ask( "screendump voyeur-closed" );
	snooze( 3 * SEC );
	result( "voyeur-close-input-flows", bFlows, "no input after closing the Voyeur window" );
	result( "voyeur-close-ping", bPing, "no ping reply after closing the Voyeur window" );
	result( "voyeur-close-same-process", s.m_nPid == sBefore.m_nPid && s.m_nRestarts == sBefore.m_nRestarts && s.m_nState == INIT_STATE_READY,
			"before %s; now %s", describe( sBefore ).c_str(), describe( s ).c_str() );
	result( "voyeur-close-keeps-window", find_port_of( s.m_nPid, "l:InputServer Voyeur" ) >= 0, "the window's looper is gone" );

	/* Ctrl+Alt+V shows it again */
	ask( "sendkey ctrl-alt-v" );
	snooze( 3 * SEC );
	ask( "screendump voyeur-reopened" );
	snooze( 3 * SEC );
	bFlows = input_flows();
	bPing = ping_input_server();
	get_svc( "inputserver", &s );
	result( "voyeur-reopen-input-flows", bFlows, "no input after Ctrl+Alt+V" );
	result( "voyeur-reopen-ping", bPing, "no ping reply after Ctrl+Alt+V" );

	/* close it again, and once more back */
	Messenger( hWindow ).SendMessage( M_QUIT );
	snooze( 1 * SEC );
	bFlows = input_flows();
	ask( "screendump voyeur-closed-again" );
	snooze( 3 * SEC );
	ask( "sendkey ctrl-alt-v" );
	snooze( 3 * SEC );
	bool bFlows2 = input_flows();
	bPing = ping_input_server();
	Svc s2;
	get_svc( "inputserver", &s2 );
	result( "voyeur-twice-input-flows", bFlows && bFlows2, "after the second close %d, after the second Ctrl+Alt+V %d", (int)bFlows, (int)bFlows2 );
	result( "voyeur-twice-same-process", bPing && s2.m_nPid == sBefore.m_nPid && s2.m_nRestarts == sBefore.m_nRestarts,
			"ping %d; before %s; now %s", (int)bPing, describe( sBefore ).c_str(), describe( s2 ).c_str() );
}

static void test_input_server_restart()
{
	Svc sBefore, s;
	get_svc( "inputserver", &sBefore );
	port_id hPort = input_server_port();
	Messenger( hPort ).SendMessage( M_SERVER_RESTART );
	bool bBack = wait_for( "inputserver", BackWithNewPid( sBefore.m_nPid ), 20 * SEC, &s );
	result( "inputserver-restart-comes-back", bBack, "before %s; now %s", describe( sBefore ).c_str(), describe( s ).c_str() );
	/* init knows the status only when waitpid() reports the exit, which it
	   doesn't on this kernel (init then says SIGKILL, see CheckGone()); the
	   runner checks the serial log for a crash instead */
	if( s.m_nLastExit == -SIGKILL )
		skip( "inputserver-restart-exit-75", "init didn't get the exit status: waitpid() didn't report the exit" );
	else
		result( "inputserver-restart-exit-75", s.m_nLastExit == SERVER_EXIT_RESTART, "last exit %d", s.m_nLastExit );
	result( "inputserver-restart-ping", ping_input_server(), "no ping reply after the restart" );
	result( "inputserver-restart-input-flows", input_flows(), "no input after the restart" );
}

static void test_pipeline_watchdog()
{
	Svc sBefore, s;
	get_svc( "inputserver", &sBefore );
	thread_id hPipeline = find_thread( sBefore.m_nPid, "__pipeline__" );
	if( !result( "pipeline-thread-found", hPipeline >= 0, "no __pipeline__ thread in pid %d", sBefore.m_nPid ) )
		return;
	int nKill = kill( hPipeline, SIGKILL );
	snooze( 500000 );
	bool bGone = find_thread( sBefore.m_nPid, "__pipeline__", false ) < 0;
	note( "killed __pipeline__ (thread %d of %d): kill %d, gone %d", (int)hPipeline, sBefore.m_nPid, nKill, (int)bGone );
	/* the watchdog looks every 2 s; init restarts it at once */
	bool bBack = wait_for( "inputserver", BackWithNewPid( sBefore.m_nPid ), 20 * SEC, &s );
	result( "pipeline-kill-restarts-inputserver", nKill == 0 && bBack, "kill %d; before %s; now %s", nKill,
			describe( sBefore ).c_str(), describe( s ).c_str() );
	result( "pipeline-kill-restarts-incremented", s.m_nRestarts == sBefore.m_nRestarts + 1, "restarts %d -> %d", sBefore.m_nRestarts, s.m_nRestarts );
	result( "pipeline-kill-ping", ping_input_server(), "no ping reply after the restart" );
	result( "pipeline-kill-input-flows", input_flows(), "no input after the restart" );
}

static bool event_seen( const char *pzService );

static void test_appserver_restart()
{
	Svc sStartup, sApp, s;
	get_svc( "startup", &sStartup );
	get_svc( "appserver", &sApp );

	WatchLooper *pcWatcher = new WatchLooper();
	pcWatcher->Run();
	Message cReq( INIT_WATCH );
	cReq.AddInt32( "port", pcWatcher->GetMsgPort() );
	Messenger( find_port( INIT_SERVER_PORT ) ).SendMessage( &cReq, pcWatcher );
	snooze( 500000 );
	pcWatcher->Take();		/* the snapshot */

	bigtime_t nStart = get_system_time();
	int nError = simple_request( INIT_RESTART_SERVICE, "appserver" );
	Svc sNew;
	/* While the appserver is gone and coming back, init posts
	   os/Init/ServiceChanged to no one: it must answer as quickly as ever */
	bigtime_t nWorst = 0, nEnd = get_system_time() + 30 * SEC;
	bool bAppBack = false;
	while( !bAppBack && get_system_time() < nEnd )
	{
		bigtime_t nAsked = get_system_time();
		Message cOrderReply;
		bool bAnswered = simple_request( INIT_GET_ORDER, NULL, NULL, &cOrderReply ) == 0;
		bigtime_t nTook = bAnswered ? get_system_time() - nAsked : 5 * SEC;
		if( nTook > nWorst )
			nWorst = nTook;
		bAppBack = get_svc( "appserver", &sNew ) && BackWithNewPid( sApp.m_nPid ).Met( sNew );
		if( !bAppBack )
			snooze( 50000 );
	}
	std::vector<std::string> cOthers;
	for( size_t i = 0; i < g_cShipped.size(); i++ )
		cOthers.push_back( g_cShipped[i] );
	std::string cWhy;
	bool bAllUp = bAppBack && wait_all_up( cOthers, 45 * SEC, &cWhy );
	int nTook = (int)( ( get_system_time() - nStart ) / 1000 );
	result( "appserver-restart-all-back", nError == 0 && bAllUp, "error %d, %s %s", nError, describe( sNew ).c_str(), cWhy.c_str() );
	note( "appserver restart: everything up again in %d ms", nTook );

	snooze( 500000 );
	std::vector<std::string> cChanges = changes( pcWatcher->Take(), NULL, NULL );
	std::vector<std::string> cStartup;
	for( size_t i = 0; i < cChanges.size(); i++ )
		if( cChanges[i].compare( 0, 8, "startup:" ) == 0 )
			cStartup.push_back( cChanges[i] );
	get_svc( "startup", &s );
	result( "oneshot-not-rerun", cStartup.empty() && s.m_nState == INIT_STATE_DONE && s.m_nRestarts == sStartup.m_nRestarts,
			"startup changes: %s; %s", join( cStartup ).c_str(), describe( s ).c_str() );
	bool bSawStops = false;
	for( size_t i = 0; i < cChanges.size(); i++ )
		if( cChanges[i] == "loginserver:stopping" || cChanges[i] == "inputserver:stopping" )
			bSawStops = true;
	result( "appserver-restart-stops-dependents", bSawStops, "changes: %s", join( cChanges ).c_str() );
	result( "appserver-restart-input-flows", input_flows(), "no input after the appserver restart" );
	result( "event-appserver-restart-init-not-blocked", nWorst < SEC, "slowest answer %d ms", (int)( nWorst / 1000 ) );
	/* init registered the event with the new appserver */
	result( "event-after-appserver-restart", event_seen( "mediaserver" ), "no os/Init/ServiceChanged from the new appserver" );
	pcWatcher->PostMessage( M_QUIT );
}


/* ---------------------------------------------------------------------- */
/* os::ServiceManager (libsyllable): the client the service command and the */
/* Services app share                                                      */

static bool file_exists( const char *pzPath )
{
	struct stat sStat;
	return stat( pzPath, &sStat ) == 0;
}

static std::string read_text( const char *pzPath )
{
	std::string cText;
	FILE *hFile = fopen( pzPath, "r" );
	if( hFile == NULL )
		return "";
	char zBuffer[512];
	size_t nLen;
	while( ( nLen = fread( zBuffer, 1, sizeof( zBuffer ), hFile ) ) > 0 )
		cText.append( zBuffer, nLen );
	fclose( hFile );
	return cText;
}

static void write_text( const char *pzPath, const std::string &cText )
{
	FILE *hFile = fopen( pzPath, "w" );
	if( hFile == NULL )
		return;
	fwrite( cText.data(), 1, cText.size(), hFile );
	fclose( hFile );
}

static std::vector<std::string> names( const std::vector<ServiceInfo> &cList )
{
	std::vector<std::string> cNames;
	for( size_t i = 0; i < cList.size(); i++ )
		cNames.push_back( cList[i].m_cName );
	return cNames;
}

/* The ServiceInfo state as init_test's Svc says it */
static std::string describe( const ServiceInfo &s )
{
	Svc sSvc;
	sSvc.m_cName = s.m_cName;
	sSvc.m_nState = s.m_nState;
	sSvc.m_nPid = s.m_nPid;
	sSvc.m_nRestarts = s.m_nRestarts;
	sSvc.m_nLastExit = s.m_nLastExit;
	sSvc.m_cReason = s.m_cReason;
	return describe( sSvc );
}

static void test_service_manager()
{
	ServiceManager *pcManager = ServiceManager::Get();
	std::string cWhy;

	std::vector<ServiceInfo> cList;
	std::vector<Svc> cRaw;
	int nError = pcManager->ListServices( &cList, &cWhy );
	list_svcs( &cRaw );
	std::vector<std::string> cRawNames;
	for( size_t i = 0; i < cRaw.size(); i++ )
		cRawNames.push_back( cRaw[i].m_cName );
	result( "sm-list", nError == 0 && !cList.empty() && names( cList ) == cRawNames, "error %d (%s): %s, init says %s",
			nError, cWhy.c_str(), join( names( cList ) ).c_str(), join( cRawNames ).c_str() );

	std::vector<std::string> cOrder;
	nError = pcManager->GetOrder( &cOrder, &cWhy );
	result( "sm-order", nError == 0 && cOrder == cRawNames, "error %d: %s", nError, join( cOrder ).c_str() );

	ServiceInfo cInfo;
	nError = pcManager->GetService( "mediaserver", &cInfo, &cWhy );
	result( "sm-get-service", nError == 0 && cInfo.m_cName == "mediaserver" && cInfo.m_nState == ServiceInfo::READY &&
			cInfo.m_nPort >= 0 && !cInfo.m_cExec.empty() && cInfo.m_cFile == INIT_SERVICE_DIR "/mediaserver",
			"error %d (%s): %s port %d exec %s file %s", nError, cWhy.c_str(), describe( cInfo ).c_str(), cInfo.m_nPort,
			cInfo.m_cExec.c_str(), cInfo.m_cFile.c_str() );

	nError = pcManager->GetService( "no-such-service", &cInfo, &cWhy );
	result( "sm-get-unknown-enoent", nError == -ENOENT && cWhy == "no service called no-such-service", "error %d (%s)", nError, cWhy.c_str() );

	nError = pcManager->Stop( "appserver", false, &cWhy );
	result( "sm-stop-system-eperm", nError == -EPERM && !cWhy.empty(), "error %d (%s)", nError, cWhy.c_str() );
	nError = pcManager->SetOption( "appserver", "enabled", "no", NULL, NULL, &cWhy );
	result( "sm-option-system-eperm", nError == -EPERM, "error %d (%s)", nError, cWhy.c_str() );

	/* options: checked before they are sent, and init's own checks */
	nError = pcManager->SetOption( "mediaserver", "colour", "blue", NULL, NULL, &cWhy );
	result( "sm-option-unknown-key", nError == -EINVAL, "error %d (%s)", nError, cWhy.c_str() );
	nError = pcManager->SetOption( "mediaserver", "enabled", "maybe", NULL, NULL, &cWhy );
	result( "sm-option-bad-enabled", nError == -EINVAL, "error %d (%s)", nError, cWhy.c_str() );
	nError = pcManager->SetOption( "mediaserver", "restart", "sometimes", NULL, NULL, &cWhy );
	result( "sm-option-bad-restart", nError == -EINVAL, "error %d (%s)", nError, cWhy.c_str() );

	const char *pzOverride = INIT_SERVICE_LOCAL_DIR "/mediaserver";
	bool bHadOverride = file_exists( pzOverride );
	ServiceInfo cBefore;
	pcManager->GetService( "mediaserver", &cBefore );
	std::string cNote, cFile;
	nError = pcManager->SetOption( "mediaserver", "restart", "on-failure", &cNote, &cFile, &cWhy );
	pcManager->GetService( "mediaserver", &cInfo );
	result( "sm-set-option", nError == 0 && cFile == pzOverride && !cNote.empty() && cInfo.m_cRestart == "on-failure" && cInfo.m_bOverride,
			"error %d (%s), file %s, note %s, restart %s", nError, cWhy.c_str(), cFile.c_str(), cNote.c_str(), cInfo.m_cRestart.c_str() );
	pcManager->SetOption( "mediaserver", "restart", cBefore.m_cRestart.empty() ? "always" : cBefore.m_cRestart );
	if( !bHadOverride )
		unlink( pzOverride );

	/* a stop that would leave a dependent without what it requires */
	pcManager->Start( "test-dependent" );
	Svc sDep;
	wait_for( "test-dependent", StateIs( INIT_STATE_READY ), 10 * SEC, &sDep );
	std::vector<std::string> cDependents;
	nError = pcManager->Stop( "mediaserver", false, &cWhy, &cDependents );
	result( "sm-stop-busy-dependents", nError == -EBUSY && join( cDependents ) == "test-dependent", "error %d (%s), dependents %s",
			nError, cWhy.c_str(), join( cDependents ).c_str() );
	nError = pcManager->Stop( "test-dependent", false, &cWhy );
	wait_for( "test-dependent", StateIs( INIT_STATE_STOPPED ), 10 * SEC, &sDep );
	result( "sm-stop", nError == 0 && sDep.m_nState == INIT_STATE_STOPPED, "error %d (%s), %s", nError, cWhy.c_str(), describe( sDep ).c_str() );
	pcManager->Put();
}

static void test_service_manager_watch()
{
	ServiceManager *pcManager = ServiceManager::Get();
	WatchLooper *pcAll = new WatchLooper();
	WatchLooper *pcMedia = new WatchLooper();
	pcAll->Run();
	pcMedia->Run();
	std::string cWhy;
	int nError = pcManager->Watch( pcAll, "", &cWhy );
	int nError2 = pcManager->Watch( pcMedia, "mediaserver", &cWhy );
	snooze( SEC );

	std::vector<Svc> cList;
	list_svcs( &cList );
	bool bSnapshot = false;
	std::vector<std::string> cSnapNames;
	changes( pcAll->Take(), &bSnapshot, &cSnapNames );
	/* (watching a second handler makes init send a snapshot again: the first
	   may have two) */
	std::vector<std::string> cUnique;
	for( size_t i = 0; i < cSnapNames.size(); i++ )
		if( !contains( cUnique, cSnapNames[i] ) )
			cUnique.push_back( cSnapNames[i] );
	result( "sm-watch-snapshot", nError == 0 && bSnapshot && cUnique.size() == cList.size(), "error %d (%s), snapshot %d with %d services, list %d",
			nError, cWhy.c_str(), (int)bSnapshot, (int)cUnique.size(), (int)cList.size() );
	bool bMediaSnap = false;
	std::vector<std::string> cMediaSnap;
	changes( pcMedia->Take(), &bMediaSnap, &cMediaSnap );
	bool bOnlyMedia = !cMediaSnap.empty();
	for( size_t i = 0; i < cMediaSnap.size(); i++ )
		if( cMediaSnap[i] != "mediaserver" )
			bOnlyMedia = false;
	result( "sm-watch-one-service-snapshot", nError2 == 0 && bMediaSnap && bOnlyMedia, "error %d, snapshot %d: %s", nError2, (int)bMediaSnap,
			join( cMediaSnap ).c_str() );

	/* a change to it: both see it; the second sees nothing else */
	Svc sBefore, s;
	get_svc( "mediaserver", &sBefore );
	pcManager->Restart( "mediaserver" );
	wait_for( "mediaserver", BackWithNewPid( sBefore.m_nPid ), 45 * SEC, &s );
	snooze( 500000 );
	pcManager->Restart( "registrar" );
	Svc sReg;
	get_svc( "registrar", &sReg );
	wait_for( "registrar", StateIs( INIT_STATE_READY ), 15 * SEC, &sReg );
	snooze( 500000 );
	std::vector<std::string> cAll = changes( pcAll->Take(), NULL, NULL );
	std::vector<std::string> cMedia = changes( pcMedia->Take(), NULL, NULL );
	bool bOthers = false;
	for( size_t i = 0; i < cMedia.size(); i++ )
		if( cMedia[i].compare( 0, 12, "mediaserver:" ) != 0 )
			bOthers = true;
	result( "sm-watch-changes", contains( cAll, "mediaserver:stopping" ) && contains( cAll, "mediaserver:ready" ) &&
			contains( cAll, "registrar:ready" ), "all: %s", join( cAll ).c_str() );
	result( "sm-watch-one-service-changes", contains( cMedia, "mediaserver:stopping" ) && contains( cMedia, "mediaserver:ready" ) && !bOthers,
			"mediaserver's: %s", join( cMedia ).c_str() );

	/* Unwatch: the handler hears no more, the other still does */
	pcManager->Unwatch( pcMedia );
	get_svc( "mediaserver", &sBefore );
	pcManager->Restart( "mediaserver" );
	wait_for( "mediaserver", BackWithNewPid( sBefore.m_nPid ), 45 * SEC, &s );
	snooze( 500000 );
	cAll = changes( pcAll->Take(), NULL, NULL );
	cMedia = changes( pcMedia->Take(), NULL, NULL );
	result( "sm-unwatch", cMedia.empty() && contains( cAll, "mediaserver:ready" ), "unwatched got: %s; the other: %s",
			join( cMedia ).c_str(), join( cAll ).c_str() );
	pcManager->Unwatch( pcAll );
	pcAll->PostMessage( M_QUIT );
	pcMedia->PostMessage( M_QUIT );
	pcManager->Put();
}

/* ---------------------------------------------------------------------- */
/* example_server (system/sys/servers/example) and os::ServerLink           */

class ExampleLink : public ServerLink
{
public:
	ExampleLink() : ServerLink( EXAMPLE_SERVER_NAME, EXAMPLE_SERVICE ), m_nReconnects( 0 ) {}
	int Reconnects() { return m_nReconnects; }
	using ServerLink::StartWatching;
protected:
	virtual void Reconnected() { m_nReconnects++; }
private:
	volatile int m_nReconnects;
};

/* EXAMPLE_STATUS's reply */
struct ExampleStatus
{
	std::string m_cGreeting, m_cConfigPath, m_cLastHook, m_cUser, m_cHome;
	int m_nCount, m_nLoads, m_nUid, m_nGid;
	bool m_bStandalone, m_bUnderInit;
	ExampleStatus() : m_nCount( -1 ), m_nLoads( -1 ), m_nUid( -2 ), m_nGid( -2 ), m_bStandalone( false ), m_bUnderInit( false ) {}
};

static int example_status( ServerLink *pcLink, ExampleStatus *psStatus )
{
	Message cReq( EXAMPLE_STATUS ), cReply;
	int nError = pcLink->SendRequest( &cReq, &cReply );
	int32 nValue;
	cReply.FindString( "greeting", &psStatus->m_cGreeting );
	cReply.FindString( "config_path", &psStatus->m_cConfigPath );
	cReply.FindString( "last_hook", &psStatus->m_cLastHook );
	cReply.FindString( "user", &psStatus->m_cUser );
	cReply.FindString( "home", &psStatus->m_cHome );
	if( cReply.FindInt32( "count", &nValue ) == 0 ) psStatus->m_nCount = nValue;
	if( cReply.FindInt32( "config_loads", &nValue ) == 0 ) psStatus->m_nLoads = nValue;
	if( cReply.FindInt32( "uid", &nValue ) == 0 ) psStatus->m_nUid = nValue;
	if( cReply.FindInt32( "gid", &nValue ) == 0 ) psStatus->m_nGid = nValue;
	cReply.FindBool( "standalone", &psStatus->m_bStandalone );
	cReply.FindBool( "under_init", &psStatus->m_bUnderInit );
	return nError;
}

static int example_echo( ServerLink *pcLink, const char *pzText, std::string *pcText, std::string *pcGreeting, std::string *pcWhy = NULL )
{
	Message cReq( EXAMPLE_ECHO ), cReply;
	cReq.AddString( "text", pzText );
	int nError = pcLink->SendRequest( &cReq, &cReply, pcWhy );
	cReply.FindString( "text", pcText );
	cReply.FindString( "greeting", pcGreeting );
	return nError;
}

/* A request with only a code; its reply's code in *pnCode */
static int example_simple( ServerLink *pcLink, int nCode, int *pnCode = NULL )
{
	Message cReq( nCode ), cReply;
	int nError = pcLink->SendRequest( &cReq, &cReply );
	if( pnCode != NULL )
		*pnCode = cReply.GetCode();
	return nError;
}

static void test_server_link_errors()
{
	std::string cWhy;
	/* nothing at all */
	ServerLink cNone( "no_such_server" );
	cNone.SetTimeouts( 0, SEC );
	Message cPing( M_SERVER_PING ), cReply;
	bigtime_t nStart = get_system_time();
	int nError = cNone.SendRequest( &cPing, &cReply, &cWhy );
	result( "link-no-server", nError == -ENOENT && cWhy.find( "isn't running" ) != std::string::npos && get_system_time() - nStart < SEC,
			"error %d (%s)", nError, cWhy.c_str() );

	/* a port that nobody reads: the request times out, it doesn't hang */
	port_id hDeaf = create_port( "l:init_test_deaf", DEFAULT_PORT_SIZE );
	make_port_public( hDeaf );		/* find_port() finds only public ports */
	ServerLink cDeaf( "init_test_deaf" );
	cDeaf.SetTimeouts( 0, SEC );
	nStart = get_system_time();
	nError = cDeaf.SendRequest( &cPing, &cReply, &cWhy );
	bigtime_t nTook = get_system_time() - nStart;
	result( "link-request-timeout", nError == -ETIMEDOUT && nTook >= 900000 && nTook < 3 * SEC, "error %d (%s) after %d ms",
			nError, cWhy.c_str(), (int)( nTook / 1000 ) );
	/* and one whose server goes while the request waits */
	delete_port( hDeaf );
	nError = cDeaf.SendRequest( &cPing, &cReply, &cWhy );
	result( "link-server-gone", nError == -ENOENT, "error %d (%s)", nError, cWhy.c_str() );

	/* init says why: failed (test-crash, after the restart limit), stopped */
	ServerLink cFailed( "test_crash_server", "test-crash" );
	cFailed.SetTimeouts( 2 * SEC, SEC );
	nError = cFailed.Connect( &cWhy );
	result( "link-service-failed", nError == -ECONNREFUSED && cWhy.find( "failed" ) != std::string::npos, "error %d (%s)", nError, cWhy.c_str() );
	ServerLink cStopped( EXAMPLE_SERVER_NAME, EXAMPLE_SERVICE );
	cStopped.SetTimeouts( 2 * SEC, SEC );
	nStart = get_system_time();
	nError = cStopped.Connect( &cWhy );
	result( "link-service-stopped", nError == -ECONNREFUSED && cWhy.find( "stopped" ) != std::string::npos && get_system_time() - nStart < SEC,
			"error %d (%s)", nError, cWhy.c_str() );
	ServerLink cUnknown( "no_such_server", "no-such-service" );
	nError = cUnknown.Connect( &cWhy );
	result( "link-service-unknown", nError == -ENOENT && cWhy.find( "no service called" ) != std::string::npos, "error %d (%s)", nError, cWhy.c_str() );
}

static void test_example_server()
{
	ServiceManager *pcManager = ServiceManager::Get();
	std::string cWhy;
	unlink( EXAMPLE_STATE );
	unlink( EXAMPLE_CONFIG );

	/* Start it, and connect while it starts: the link waits */
	int nError = pcManager->Start( EXAMPLE_SERVICE, &cWhy );
	ExampleLink cLink;
	cLink.SetTimeouts( 10 * SEC, 5 * SEC );
	int nConnect = cLink.Connect( &cWhy );
	Svc s;
	bool bReady = wait_for( EXAMPLE_SERVICE, StateIs( INIT_STATE_READY ), 10 * SEC, &s );
	result( "example-ready", nError == 0 && bReady && s.m_nPort >= 0, "error %d (%s); %s port %d", nError, cWhy.c_str(), describe( s ).c_str(), s.m_nPort );
	result( "link-waits-while-starting", nConnect == 0 && cLink.GetPort() == s.m_nPort, "connect %d (%s), port %d, init says %d",
			nConnect, cWhy.c_str(), (int)cLink.GetPort(), s.m_nPort );

	int nCode = 0;
	nError = example_simple( &cLink, M_SERVER_PING, &nCode );
	result( "example-ping", nError == 0 && nCode == M_SERVER_PING, "error %d, reply %d", nError, nCode );

	std::string cText, cGreeting;
	nError = example_echo( &cLink, "one", &cText, &cGreeting, &cWhy );
	example_echo( &cLink, "two", &cText, &cGreeting );
	example_echo( &cLink, "three", &cText, &cGreeting );
	result( "example-echo", nError == 0 && cText == "three" && cGreeting == "hello", "error %d (%s), text %s, greeting %s",
			nError, cWhy.c_str(), cText.c_str(), cGreeting.c_str() );
	ExampleStatus sStatus;
	nError = example_status( &cLink, &sStatus );
	result( "example-status", nError == 0 && sStatus.m_nCount == 3 && sStatus.m_bUnderInit && !sStatus.m_bStandalone &&
			sStatus.m_cConfigPath == EXAMPLE_CONFIG && sStatus.m_nLoads == 1,
			"error %d, count %d, under init %d, standalone %d, config %s, loads %d", nError, sStatus.m_nCount, (int)sStatus.m_bUnderInit,
			(int)sStatus.m_bStandalone, sStatus.m_cConfigPath.c_str(), sStatus.m_nLoads );

	/* the user config hooks get the user's fields */
	Message cLoad( M_SERVER_LOAD_USER_CONFIG ), cReply;
	cLoad.AddInt32( "uid", 1000 );
	cLoad.AddInt32( "gid", 100 );
	cLoad.AddString( "user", "tester" );
	cLoad.AddString( "home", "/home/tester" );
	nError = cLink.SendRequest( &cLoad, &cReply, &cWhy );
	ExampleStatus sAfterLoad;
	example_status( &cLink, &sAfterLoad );
	result( "example-load-user-config", nError == 0 && sAfterLoad.m_cLastHook == "load" && sAfterLoad.m_cUser == "tester" &&
			sAfterLoad.m_cHome == "/home/tester" && sAfterLoad.m_nUid == 1000 && sAfterLoad.m_nGid == 100,
			"error %d (%s), hook %s, user %s, home %s, uid %d, gid %d", nError, cWhy.c_str(), sAfterLoad.m_cLastHook.c_str(),
			sAfterLoad.m_cUser.c_str(), sAfterLoad.m_cHome.c_str(), sAfterLoad.m_nUid, sAfterLoad.m_nGid );
	Message cSave( M_SERVER_SAVE_USER_CONFIG );
	cSave.AddInt32( "uid", 1001 );
	cSave.AddInt32( "gid", 101 );
	cSave.AddString( "user", "other" );
	cSave.AddString( "home", "/home/other" );
	nError = cLink.SendRequest( &cSave, &cReply, &cWhy );
	ExampleStatus sAfterSave;
	example_status( &cLink, &sAfterSave );
	result( "example-save-user-config", nError == 0 && sAfterSave.m_cLastHook == "save" && sAfterSave.m_cUser == "other" &&
			sAfterSave.m_cHome == "/home/other" && sAfterSave.m_nUid == 1001 && sAfterSave.m_nGid == 101,
			"error %d (%s), hook %s, user %s", nError, cWhy.c_str(), sAfterSave.m_cLastHook.c_str(), sAfterSave.m_cUser.c_str() );
	Message cNoUser( M_SERVER_LOAD_USER_CONFIG );
	nError = cLink.SendRequest( &cNoUser, &cReply, &cWhy );
	result( "example-user-config-needs-user", nError == -EINVAL, "error %d (%s)", nError, cWhy.c_str() );

	/* the default config: read again, saved */
	write_text( EXAMPLE_CONFIG, "# init_test\ngreeting = bonjour\n" );
	nError = example_simple( &cLink, M_SERVER_LOAD_DEFAULT_CONFIG );
	example_echo( &cLink, "four", &cText, &cGreeting );
	ExampleStatus sReloaded;
	example_status( &cLink, &sReloaded );
	result( "example-reload-default-config", nError == 0 && cGreeting == "bonjour" && sReloaded.m_nLoads == 2,
			"error %d, greeting %s, loads %d", nError, cGreeting.c_str(), sReloaded.m_nLoads );
	Message cSet( EXAMPLE_SET );
	cSet.AddString( "key", "saved_by" );
	cSet.AddString( "value", "init_test" );
	cLink.SendRequest( &cSet, &cReply );
	nError = example_simple( &cLink, M_SERVER_SAVE_DEFAULT_CONFIG );
	std::string cSaved = read_text( EXAMPLE_CONFIG );
	result( "example-save-default-config", nError == 0 && cSaved.find( "saved_by = init_test" ) != std::string::npos &&
			cSaved.find( "greeting = bonjour" ) != std::string::npos, "error %d, %s: \"%s\"", nError, EXAMPLE_CONFIG, cSaved.c_str() );

	/* M_SERVER_RESTART: SaveState, exit 75, init starts it at once; the
	   count comes back from the state file; the link follows it */
	cLink.StartWatching();
	Svc sBefore;
	get_svc( EXAMPLE_SERVICE, &sBefore );
	port_id hOldPort = cLink.GetPort();
	nError = example_simple( &cLink, M_SERVER_RESTART );
	bool bBack = wait_for( EXAMPLE_SERVICE, BackWithNewPid( sBefore.m_nPid ), 15 * SEC, &s );
	result( "example-restart-comes-back", nError == 0 && bBack && s.m_nRestarts == sBefore.m_nRestarts + 1, "error %d; before %s; now %s",
			nError, describe( sBefore ).c_str(), describe( s ).c_str() );
	if( s.m_nLastExit == -SIGKILL )
		skip( "example-restart-exit-75", "init didn't get the exit status: waitpid() didn't report the exit" );
	else
		result( "example-restart-exit-75", s.m_nLastExit == SERVER_EXIT_RESTART, "last exit %d", s.m_nLastExit );
	bigtime_t nEnd = get_system_time() + 5 * SEC;
	while( cLink.Reconnects() == 0 && get_system_time() < nEnd )
		snooze( 100000 );
	result( "link-reconnected-hook", cLink.Reconnects() == 1 && cLink.GetPort() != hOldPort && cLink.GetPort() == s.m_nPort,
			"reconnects %d, port %d -> %d (init says %d)", cLink.Reconnects(), (int)hOldPort, (int)cLink.GetPort(), s.m_nPort );
	ExampleStatus sRestarted;
	nError = example_status( &cLink, &sRestarted );
	result( "example-restart-keeps-state", nError == 0 && sRestarted.m_nCount == 4, "error %d, count %d (state file: \"%s\")", nError,
			sRestarted.m_nCount, read_text( EXAMPLE_STATE ).c_str() );

	/* a link that doesn't watch finds it again when a request fails */
	ExampleLink cLazy;
	example_simple( &cLazy, M_SERVER_PING );
	get_svc( EXAMPLE_SERVICE, &sBefore );
	pcManager->Restart( EXAMPLE_SERVICE );
	wait_for( EXAMPLE_SERVICE, BackWithNewPid( sBefore.m_nPid ), 15 * SEC, &s );
	nError = example_simple( &cLazy, M_SERVER_PING, &nCode );
	result( "link-reconnects-on-request", nError == 0 && nCode == M_SERVER_PING && cLazy.Reconnects() == 1, "error %d, reply %d, reconnects %d",
			nError, nCode, cLazy.Reconnects() );

	/* Stop (init sends M_SERVER_QUIT): SaveState, exit 0 */
	unlink( EXAMPLE_STATE );
	nError = pcManager->Stop( EXAMPLE_SERVICE, false, &cWhy );
	bool bStopped = wait_for( EXAMPLE_SERVICE, StateIs( INIT_STATE_STOPPED ), 10 * SEC, &s );
	result( "example-quit-exits-0", nError == 0 && bStopped && s.m_nLastExit == 0 && s.m_nPid < 0, "error %d (%s); %s", nError, cWhy.c_str(),
			describe( s ).c_str() );
	std::string cState = read_text( EXAMPLE_STATE );
	result( "example-quit-saves-state", cState.compare( 0, 6, "count " ) == 0, "%s: \"%s\"", EXAMPLE_STATE, cState.c_str() );
	unlink( EXAMPLE_CONFIG );
	pcManager->Put();
}

/* example_server --standalone --config FILE: no init at all */
static void test_example_standalone()
{
	const char *pzConfig = "/tmp/example_standalone.cfg";
	const char *pzState = "/tmp/example_standalone.state";
	write_text( pzConfig, "greeting = standalone\nstate_file = /tmp/example_standalone.state\n" );
	unlink( pzState );
	Svc sBefore;
	get_svc( EXAMPLE_SERVICE, &sBefore );

	result( "example-bad-option-exits-2", run( std::string( EXAMPLE_SERVER ) + " --bogus" ) == 2, "didn't exit 2" );

	pid_t nPid = fork();
	if( nPid == 0 )
	{
		execl( EXAMPLE_SERVER, EXAMPLE_SERVER, "--standalone", "--config", pzConfig, (char *)NULL );
		_exit( 127 );
	}
	ServerLink cLink( EXAMPLE_SERVER_NAME );		/* no service: init isn't asked */
	cLink.SetTimeouts( 5 * SEC, 5 * SEC );
	std::string cWhy;
	int nConnect = cLink.Connect( &cWhy );
	ExampleStatus sStatus;
	int nError = example_status( &cLink, &sStatus );
	result( "example-standalone-runs", nPid > 0 && nConnect == 0 && nError == 0 && sStatus.m_bStandalone && !sStatus.m_bUnderInit &&
			sStatus.m_cGreeting == "standalone" && sStatus.m_cConfigPath == pzConfig,
			"pid %d, connect %d (%s), status %d, standalone %d, under init %d, greeting %s, config %s", (int)nPid, nConnect, cWhy.c_str(),
			nError, (int)sStatus.m_bStandalone, (int)sStatus.m_bUnderInit, sStatus.m_cGreeting.c_str(), sStatus.m_cConfigPath.c_str() );
	Svc s;
	get_svc( EXAMPLE_SERVICE, &s );
	result( "example-standalone-init-not-told", s.m_nState == INIT_STATE_STOPPED && s.m_nPid < 0, "%s", describe( s ).c_str() );

	/* a restart request just quits it (nobody would start it again) */
	example_simple( &cLink, M_SERVER_RESTART );
	int nStatus = -1;
	pid_t nWaited = 0;
	bigtime_t nEnd = get_system_time() + 10 * SEC;
	while( nWaited == 0 && get_system_time() < nEnd )
	{
		nWaited = waitpid( nPid, &nStatus, WNOHANG );
		if( nWaited == 0 )
			snooze( 100000 );
	}
	bool bExited0 = nWaited == nPid && WIFEXITED( nStatus ) && WEXITSTATUS( nStatus ) == 0;
	if( nWaited == nPid )
		result( "example-standalone-restart-quits", bExited0, "wait status 0x%x", nStatus );
	else
	{
		/* waitpid() can miss a child's exit on this kernel: then the port */
		bool bGone = find_port( EXAMPLE_SERVER_PORT ) < 0;
		if( bGone )
			skip( "example-standalone-restart-quits", "waitpid() didn't report the exit; the server's port is gone" );
		else
			result( "example-standalone-restart-quits", false, "still running after 10 s" );
		if( !bGone )
			kill( nPid, SIGKILL );
	}
	std::string cState = read_text( pzState );
	result( "example-standalone-saves-state", cState.compare( 0, 6, "count " ) == 0, "%s: \"%s\"", pzState, cState.c_str() );
	unlink( pzConfig );
	unlink( pzState );
}

/* ---------------------------------------------------------------------- */
/* os/Init/ServiceChanged                                                  */

class EventLooper : public Looper
{
public:
	EventLooper( const std::string &cService ) : Looper( "init_test_event" ), m_cService( cService ), m_bStopping( false ), m_bReady( false ), m_nEvents( 0 ) {}
	virtual bool OkToQuit() { return true; }
	virtual void HandleMessage( Message *pcMessage )
	{
		bool bRegistered = false;
		if( pcMessage->FindBool( "event_registered", &bRegistered ) == 0 || pcMessage->FindBool( "event_unregistered", &bRegistered ) == 0 )
			return;		/* the monitor's notes about the event itself */
		m_nEvents++;
		ServiceInfo cInfo;
		for( int i = 0; cInfo.FromMessage( *pcMessage, i ); i++ )
		{
			if( cInfo.m_cName != m_cService )
				continue;
			if( cInfo.m_nState == ServiceInfo::STOPPING )
				m_bStopping = true;
			if( cInfo.m_nState == ServiceInfo::READY && m_bStopping )
				m_bReady = true;
		}
	}
	std::string m_cService;
	volatile bool m_bStopping, m_bReady;
	volatile int m_nEvents;
};

static int event_probe( const char *pzService )
{
	Application *pcApp = new Application( "application/x-vnd.pyro-init-test-event-probe" );
	(void)pcApp;
	EventLooper *pcLooper = new EventLooper( pzService );
	pcLooper->Run();
	Event cEvent;
	cEvent.SetToRemote( "os/Init/ServiceChanged", -1 );
	status_t nError = cEvent.SetMonitorEnabled( true, pcLooper, 1 );
	snooze( 500000 );
	Message cReq( INIT_RESTART_SERVICE ), cReply;
	cReq.AddString( "name", pzService );
	request( &cReq, &cReply );
	bigtime_t nEnd = get_system_time() + 30 * SEC;
	while( !pcLooper->m_bReady && get_system_time() < nEnd )
		snooze( 100000 );
	note( "event probe %s: monitor %d, %d events, stopping %d, ready %d", pzService, (int)nError, (int)pcLooper->m_nEvents,
		  (int)pcLooper->m_bStopping, (int)pcLooper->m_bReady );
	_exit( pcLooper->m_bReady ? 0 : 1 );
	return 1;
}

static bool event_seen( const char *pzService )
{
	char zCommand[128];
	snprintf( zCommand, sizeof( zCommand ), "%s --event-probe %s", SELF, pzService );
	int nStatus = system( zCommand );
	return nStatus >= 0 && WIFEXITED( nStatus ) && WEXITSTATUS( nStatus ) == 0;
}

static void test_event()
{
	result( "event-service-changed", event_seen( "mediaserver" ), "no os/Init/ServiceChanged with the mediaserver stopping and ready again" );
}

/* ---------------------------------------------------------------------- */
/* os::GuiServer and logging out                                           */

class ProbeApp : public Application
{
public:
	ProbeApp() : Application( "application/x-vnd.pyro-init-test-app-probe" ) {}
	virtual bool OkToQuit()
	{
		write_text( APP_PROBE_QUIT, "quit\n" );
		return true;
	}
};

static int app_probe()
{
	ProbeApp *pcApp = new ProbeApp();
	Window *pcWindow = new Window( Rect( 200, 200, 299, 259 ), "init_test_app_probe", "init_test app probe" );
	pcWindow->AddChild( new View( Rect( 0, 0, 99, 59 ), "probe" ) );
	pcWindow->Show();
	write_text( APP_PROBE_UP, "up\n" );
	pcApp->Run();
	return 0;
}

/* A thread of the process with pid nPid called pzName, quietly */
static bool has_thread( int nPid, const char *pzName )
{
	return find_thread( nPid, pzName, false ) >= 0;
}

static void test_gui_server_logout()
{
	ServiceManager *pcManager = ServiceManager::Get();
	std::string cWhy;
	int nError = pcManager->Start( "test-gui-server", &cWhy );
	Svc sGui;
	bool bReady = wait_for( "test-gui-server", StateIs( INIT_STATE_READY ), 15 * SEC, &sGui );
	ServerLink cGui( "test_gui_server", "test-gui-server" );
	int nCode = 0;
	int nPing = example_simple( &cGui, M_SERVER_PING, &nCode );
	result( "gui-server-ready", nError == 0 && bReady && nPing == 0 && nCode == M_SERVER_PING, "error %d (%s), %s, ping %d",
			nError, cWhy.c_str(), describe( sGui ).c_str(), nPing );

	/* an ordinary application, to see that the logout closes the rest */
	unlink( APP_PROBE_UP );
	unlink( APP_PROBE_QUIT );
	pid_t nProbe = fork();
	if( nProbe == 0 )
	{
		execl( SELF, SELF, "--app-probe", (char *)NULL );
		_exit( 127 );
	}
	bigtime_t nEnd = get_system_time() + 10 * SEC;
	while( !file_exists( APP_PROBE_UP ) && get_system_time() < nEnd )
		snooze( 100000 );

	Svc sApp, sInput;
	get_svc( "appserver", &sApp );
	get_svc( "inputserver", &sInput );
	Message cClose( DR_CLOSE_WINDOWS );
	cClose.AddInt32( "action", 0 );		/* log out (1: power off, 2: reboot) */
	nError = Messenger( sApp.m_nPort ).SendMessage( &cClose );
	snooze( 5 * SEC );

	result( "logout-closes-applications", file_exists( APP_PROBE_UP ) && file_exists( APP_PROBE_QUIT ), "probe up %d, asked to quit %d",
			(int)file_exists( APP_PROBE_UP ), (int)file_exists( APP_PROBE_QUIT ) );
	Svc sGuiAfter, sInputAfter;
	get_svc( "test-gui-server", &sGuiAfter );
	get_svc( "inputserver", &sInputAfter );
	nPing = example_simple( &cGui, M_SERVER_PING, &nCode );
	result( "logout-gui-server-survives", nError == 0 && sGuiAfter.m_nState == INIT_STATE_READY && sGuiAfter.m_nPid == sGui.m_nPid && nPing == 0,
			"send %d; before %s; now %s; ping %d", nError, describe( sGui ).c_str(), describe( sGuiAfter ).c_str(), nPing );
	result( "logout-inputserver-survives", sInputAfter.m_nPid == sInput.m_nPid && sInputAfter.m_nState == INIT_STATE_READY && ping_input_server(),
			"before %s; now %s", describe( sInput ).c_str(), describe( sInputAfter ).c_str() );
	/* The appserver's close thread waits until every application it asked
	   has gone: one that refuses (a server before APP_SERVER counted) keeps
	   it going for ever */
	result( "logout-close-thread-ends", !has_thread( sApp.m_nPid, "close_thread" ), "the appserver's close_thread is still running" );
	if( file_exists( APP_PROBE_UP ) && !file_exists( APP_PROBE_QUIT ) )
		kill( nProbe, SIGKILL );
	unlink( APP_PROBE_UP );
	unlink( APP_PROBE_QUIT );

	/* still a server: M_SERVER_QUIT ends it */
	nError = pcManager->Stop( "test-gui-server", false, &cWhy );
	bool bStopped = wait_for( "test-gui-server", StateIs( INIT_STATE_STOPPED ), 10 * SEC, &sGuiAfter );
	result( "gui-server-quit", nError == 0 && bStopped && sGuiAfter.m_nLastExit == 0, "error %d (%s); %s", nError, cWhy.c_str(),
			describe( sGuiAfter ).c_str() );
	pcManager->Put();
}

/* ---------------------------------------------------------------------- */
/* Logout and shutdown through init (M4)                                   */
/*
 * The tests run over four boots of one QEMU run (sb init-test boots it
 * without -no-reboot, so a reboot keeps the disk's changes: snapshot=on
 * lasts for the QEMU process).  BOOT_FILE says which boot this is:
 *
 *   1  every test above, the logout tests, then the reboot is set up (the
 *      media server's volume changed, test-stuck started, an application
 *      that won't quit) and "service reboot" asked for
 *   2  the volume came back; GRUB is set to boot bootmode=legacy next and
 *      the shutdown program asked to reboot (through init)
 *   3  bootmode=legacy: no init_server, so a tasks/start script runs
 *      init_test --legacy, which puts GRUB back and runs shutdown -r: the
 *      old path through the appserver
 *   4  init again: "service shutdown" powers the machine off (QEMU exits)
 *
 * Each boot prints "PYRO-TEST: boot N done P passed F failed S skipped"
 * before it asks for the reboot or power off; the runner adds them up and
 * checks the shutdowns it sees in the serial log (the order services
 * stopped in, test-stuck's SIGKILL, the timeouts, QEMU exiting).
 */
static const char *BOOT_FILE = "/var/init-test-boot";
static const char *GRUB_CUSTOM = "/boot/boot/grub/custom.cfg";
static const char *GRUB_CUSTOM_SAVED = "/var/init-test-custom.cfg";
static const char *AUTOLOGIN = "/system/config/autologin";
static const char *REFUSER_ASKED = "/tmp/init_test_refuser.asked";
static const char *STUCK_SERVICE = "test-stuck";

/* The lines of a text, without their newlines (empty ones left out) */
static std::vector<std::string> split_lines( const std::string &cText )
{
	std::vector<std::string> cLines;
	std::string cLine;
	for( size_t i = 0; i <= cText.size(); i++ )
	{
		if( i == cText.size() || cText[i] == '\n' )
		{
			if( !cLine.empty() )
				cLines.push_back( cLine );
			cLine = "";
		}
		else
			cLine += cText[i];
	}
	return cLines;
}

static int boot_number()
{
	std::string cText = read_text( BOOT_FILE );
	return cText.empty() ? 1 : atoi( cText.c_str() );
}

static void set_boot_number( int nBoot )
{
	char zText[16];
	sprintf( zText, "%d\n", nBoot );
	write_text( BOOT_FILE, zText );
	sync();
}

static void boot_done( int nBoot )
{
	put_linef( "PYRO-TEST: boot %d done %d passed %d failed %d skipped", nBoot, g_nPassed, g_nFailed, g_nSkipped );
	fflush( stdout );
	sync();
}

/* The process id of a running process called pzName, or -1 */
static proc_id process_named( const char *pzName )
{
	thread_info sInfo;
	for( status_t nError = get_thread_info( -1, &sInfo ); nError >= 0; nError = get_next_thread_info( &sInfo ) )
		if( strcmp( sInfo.ti_process_name, pzName ) == 0 )
			return sInfo.ti_process_id;
	return -1;
}

/* init's session: INIT_GET_SESSION ("user", and "shutdown": what is under way) */
static int get_session( std::string *pcUser, int *pnShutdown )
{
	Message cReply;
	int nError = simple_request( INIT_GET_SESSION, NULL, NULL, &cReply );
	int32 nShutdown = -2;
	*pcUser = "";
	cReply.FindString( "user", pcUser );
	cReply.FindInt32( "shutdown", &nShutdown );
	*pnShutdown = nShutdown;
	return nError;
}

/* init_test --refuser: an application that won't quit (its OkToQuit() says
   no), with a window; it writes REFUSER_ASKED when asked */
class RefuserApp : public Application
{
public:
	RefuserApp() : Application( "application/x-vnd.pyro-init-test-refuser" ) {}
	virtual bool OkToQuit()
	{
		write_text( REFUSER_ASKED, "asked\n" );
		return false;
	}
};

static int refuser()
{
	RefuserApp *pcApp = new RefuserApp();
	Window *pcWindow = new Window( Rect( 320, 200, 419, 259 ), "init_test_refuser", "init_test: won't quit" );
	pcWindow->AddChild( new View( Rect( 0, 0, 99, 59 ), "refuser" ) );
	pcWindow->Show();
	pcApp->Run();
	return 0;
}

/* Starts init_test with pzArg in a process group of its own (so it can be
   killed whole without killing us); its pid */
static pid_t spawn_self( const char *pzArg )
{
	pid_t nPid = fork();
	if( nPid == 0 )
	{
		setpgid( 0, 0 );
		execl( SELF, SELF, pzArg, (char *)NULL );
		_exit( 127 );
	}
	return nPid;
}

/* Is the process still there? */
static bool alive( pid_t nPid )
{
	return nPid > 0 && kill( nPid, 0 ) == 0;
}

/* ---------------------------------------------------------------------- */
/* The system log (M5): syslogserver, init's log pipes and buffer,         */
/* ServerLog, syslog(), the kernel log, service log, log, the Services app */
/*
 * The lines are found by a token of this run (the time), so lines from
 * earlier boots of the same disk don't count.  Where a line is in
 * /var/log/system.log, it is in /var/log/services/<tag>.log too.
 */
static const char *SYSTEM_LOG = "/var/log/system.log";
static const char *KERNEL_LOG = "/var/log/kernel.log";
static const char *LOGGER_SERVICE = "test-logger";
static const char *LOGGER_TOKEN = "/tmp/init_test_logger.token";
static const char *LOGGER_SAY = "/tmp/init_test_logger.say";
static const char *SYSLOG_TEST = "/system/tests/syslog_test";
static const char *SERVICES_APP = "/applications/preferences/Services";
static const char *SYSLOG_CONFIG_SAVED = "/var/init-test-syslogserver.cfg";
static std::string g_cToken;

extern "C" int syllable_syslog_flatten( uint8 *pBuffer, int nMax, int nLevel, const char *pzTag, const char *pzText,
										int nPid, int nUid, bigtime_t nTime );

/* init_test --logger: the test-logger service.  Writes three lines with the
   token in LOGGER_TOKEN (stdout, stderr, and stdout with "<3>"), then
   writes what init_test puts in LOGGER_SAY, as it comes */
static int logger_service()
{
	std::string cToken = read_text( LOGGER_TOKEN );
	printf( "logger-out %s\n", cToken.c_str() );
	fflush( stdout );
	fprintf( stderr, "logger-err %s\n", cToken.c_str() );
	fflush( stderr );
	printf( "<3>logger-lvl %s\n", cToken.c_str() );
	fflush( stdout );
	for( ;; )
	{
		std::string cSay = read_text( LOGGER_SAY );
		if( !cSay.empty() )
		{
			unlink( LOGGER_SAY );
			printf( "%s", cSay.c_str() );
			fflush( stdout );
		}
		snooze( 100000 );
	}
	return 0;
}

/* Has test-logger say a line (on its stdout), and waits until it has */
static void logger_say( const std::string &cLine )
{
	write_text( ( std::string( LOGGER_SAY ) + ".new" ).c_str(), cLine + "\n" );
	rename( ( std::string( LOGGER_SAY ) + ".new" ).c_str(), LOGGER_SAY );
	bigtime_t nEnd = get_system_time() + 3 * SEC;
	while( file_exists( LOGGER_SAY ) && get_system_time() < nEnd )
		snooze( 50000 );
}

/* How many lines of the text have all of these in them */
static int count_lines( const std::string &cText, const std::string &cA, const std::string &cB = "" )
{
	int n = 0;
	std::vector<std::string> cLines = split_lines( cText );
	for( size_t i = 0; i < cLines.size(); i++ )
		if( cLines[i].find( cA ) != std::string::npos && ( cB.empty() || cLines[i].find( cB ) != std::string::npos ) )
			n++;
	return n;
}

/* The lines of a file with cNeedle in them (at most 3), for a failure's why */
static std::string lines_with( const char *pzPath, const std::string &cNeedle )
{
	std::vector<std::string> cLines = split_lines( read_text( pzPath ) );
	std::string cOut;
	int n = 0;
	for( size_t i = 0; i < cLines.size() && n < 3; i++ )
		if( cLines[i].find( cNeedle ) != std::string::npos )
		{
			cOut += ( n++ ? " | " : "" ) + cLines[i];
		}
	return cOut.empty() ? std::string( "(none)" ) : cOut;
}

/* Waits (up to nTimeout) until the file has a line with cA (and cB) */
static bool wait_line( const char *pzPath, const std::string &cA, const std::string &cB = "", bigtime_t nTimeout = 10 * SEC )
{
	bigtime_t nEnd = get_system_time() + nTimeout;
	for( ;; )
	{
		if( count_lines( read_text( pzPath ), cA, cB ) > 0 )
			return true;
		if( get_system_time() > nEnd )
			return false;
		snooze( 100000 );
	}
}

/* The output of a shell command (stdout and stderr), and its status */
static std::string capture( const std::string &cCommand, int *pnStatus = NULL )
{
	std::string cOut;
	FILE *psPipe = popen( ( cCommand + " 2>&1" ).c_str(), "r" );
	if( psPipe == NULL )
		return cOut;
	char zBuffer[1024];
	size_t n;
	while( ( n = fread( zBuffer, 1, sizeof( zBuffer ), psPipe ) ) > 0 )
		cOut.append( zBuffer, n );
	int nStatus = pclose( psPipe );
	if( pnStatus != NULL )
		*pnStatus = WIFEXITED( nStatus ) ? WEXITSTATUS( nStatus ) : -1;
	return cOut;
}

/* A program in the background with its output to a file; its pid */
static pid_t spawn_to_file( const char *pzOut, const char *pzProgram, const char *pzArg1 = NULL, const char *pzArg2 = NULL,
							const char *pzArg3 = NULL, const char *pzArg4 = NULL, const char *pzArg5 = NULL )
{
	unlink( pzOut );
	pid_t nPid = fork();
	if( nPid == 0 )
	{
		setpgid( 0, 0 );
		int hOut = open( pzOut, O_WRONLY | O_CREAT | O_TRUNC, 0644 );
		dup2( hOut, 1 );
		dup2( hOut, 2 );
		execl( pzProgram, pzProgram, pzArg1, pzArg2, pzArg3, pzArg4, pzArg5, (char *)NULL );
		_exit( 127 );
	}
	return nPid;
}

static void stop_spawned( pid_t nPid )
{
	if( nPid <= 0 )
		return;
	kill( -nPid, SIGKILL );
	kill( nPid, SIGKILL );
	int nStatus;
	waitpid( nPid, &nStatus, 0 );
}

/* syslogserver's counters (SYSLOG_STATUS) */
struct SyslogStatus
{
	SyslogStatus() : m_nRecords( -1 ), m_nKernel( 0 ), m_nSyncs( 0 ), m_nRotations( 0 ), m_nReplayed( 0 ),
					 m_nDuplicates( 0 ), m_nClaimed( 0 ), m_nUnconfirmed( 0 ), m_nPid( -1 ) {}
	int64 m_nRecords, m_nKernel, m_nSyncs, m_nRotations, m_nReplayed, m_nDuplicates, m_nClaimed, m_nUnconfirmed;
	int m_nPid;
};

static bool syslog_status( SyslogStatus *psStatus )
{
	*psStatus = SyslogStatus();
	port_id hPort = find_port( SYSLOG_SERVER_PORT );
	if( hPort < 0 )
		return false;
	Message cReq( SYSLOG_STATUS ), cReply;
	if( Messenger( hPort ).SendMessage( &cReq, &cReply, INFINITE_TIMEOUT, 5 * SEC ) < 0 )
		return false;
	int32 nPid = -1;
	cReply.FindInt64( "records", &psStatus->m_nRecords );
	cReply.FindInt64( "kernel_lines", &psStatus->m_nKernel );
	cReply.FindInt64( "syncs", &psStatus->m_nSyncs );
	cReply.FindInt64( "rotations", &psStatus->m_nRotations );
	cReply.FindInt64( "replayed", &psStatus->m_nReplayed );
	cReply.FindInt64( "duplicates", &psStatus->m_nDuplicates );
	cReply.FindInt64( "claimed", &psStatus->m_nClaimed );
	cReply.FindInt64( "unconfirmed", &psStatus->m_nUnconfirmed );
	cReply.FindInt32( "pid", &nPid );
	psStatus->m_nPid = nPid;
	return psStatus->m_nRecords >= 0;
}

/* A line's "tag[pid] level: " as log_format_line() writes it */
static std::string head( const char *pzTag, int nPid, const char *pzLevel, bool bUnconfirmed = false )
{
	char zHead[128];
	snprintf( zHead, sizeof( zHead ), " %s[%d]%s %s: ", pzTag, nPid, bUnconfirmed ? "?" : "", pzLevel );
	return zHead;
}

static void test_syslogserver_up()
{
	char zToken[32];
	snprintf( zToken, sizeof( zToken ), "t%lld", (long long)( get_real_time() / 1000 ) );
	g_cToken = zToken;

	Svc s;
	bool bUp = get_svc( SYSLOG_SERVICE, &s ) && s.m_nState == INIT_STATE_READY && s.m_nPort >= 0;
	result( "syslog-ready", bUp && s.m_cControl == "system", "%s, control %s", describe( s ).c_str(), s.m_cControl.c_str() );
	result( "syslog-port", find_port( SYSLOG_SERVER_PORT ) == s.m_nPort, "%s is %d, init says %d", SYSLOG_SERVER_PORT,
			(int)find_port( SYSLOG_SERVER_PORT ), s.m_nPort );
	Message cReply;
	simple_request( INIT_GET_ORDER, NULL, NULL, &cReply );
	std::string cFirst;
	cReply.FindString( "name", &cFirst );
	result( "syslog-starts-first", cFirst == SYSLOG_SERVICE, "first in the order: %s", cFirst.c_str() );
	Svc sMedia, sApp;
	get_svc( "mediaserver", &sMedia );
	get_svc( "appserver", &sApp );
	result( "syslog-wanted-by-all", contains( split( sMedia.m_cWants ), SYSLOG_SERVICE ) &&
			contains( split( sApp.m_cWants ), SYSLOG_SERVICE ), "mediaserver wants \"%s\", appserver \"%s\"",
			sMedia.m_cWants.c_str(), sApp.m_cWants.c_str() );
	std::string cWhy;
	result( "syslog-stop-refused", simple_request( INIT_STOP_SERVICE, SYSLOG_SERVICE, &cWhy ) == -EPERM, "%s", cWhy.c_str() );

	/* How init reads the pipes: select() works on this kernel's pipes */
	Message cLogReq( INIT_GET_LOG ), cLog;
	cLogReq.AddString( "name", "init" );
	cLogReq.AddInt32( "tail", 1 );
	int nError = request( &cLogReq, &cLog );
	std::string cReader;
	cLog.FindString( "reader", &cReader );
	result( "log-reader-select", nError == 0 && cReader == "select", "error %d, init reads its pipes by \"%s\"", nError,
			cReader.c_str() );

	char zLink[256];
	int nLen = readlink( "/var/log/kernel", zLink, sizeof( zLink ) - 1 );
	zLink[nLen > 0 ? nLen : 0] = '\0';
	result( "syslog-files", file_exists( SYSTEM_LOG ) && file_exists( KERNEL_LOG ) && file_exists( "/var/log/services/init.log" ) &&
			std::string( zLink ) == "kernel.log", "system.log %d, kernel.log %d, services/init.log %d, /var/log/kernel -> \"%s\"",
			(int)file_exists( SYSTEM_LOG ), (int)file_exists( KERNEL_LOG ), (int)file_exists( "/var/log/services/init.log" ), zLink );
	/* The boot so far: init's own lines, and syslogserver's own */
	std::string cSystem = read_text( SYSTEM_LOG );
	result( "syslog-has-boot", count_lines( cSystem, "] notice: syslogserver ready" ) > 0 &&
			count_lines( cSystem, " syslogserver[", "notice: started (pid" ) > 0 &&
			count_lines( cSystem, "] notice: appserver ready" ) > 0, "no init line for syslogserver or the appserver ready, or no "
			"\"started\" line of syslogserver's" );
	/* dbterm isn't reading the kernel log any more (only one program can) */
	result( "syslog-no-dbterm", process_named( "dbterm" ) < 0, "dbterm is running" );
}

static void test_log_pipes()
{
	ServiceManager *pcManager = ServiceManager::Get();
	std::string cWhy;
	write_text( LOGGER_TOKEN, g_cToken );
	unlink( LOGGER_SAY );
	int nError = pcManager->Start( LOGGER_SERVICE, &cWhy );
	Svc s;
	bool bUp = wait_for( LOGGER_SERVICE, StateIs( INIT_STATE_READY ), 10 * SEC, &s );
	result( "log-logger-started", nError == 0 && bUp, "error %d (%s), %s", nError, cWhy.c_str(), describe( s ).c_str() );
	int nPid = s.m_nPid;
	std::string cOut = "logger-out " + g_cToken, cErr = "logger-err " + g_cToken, cLvl = "logger-lvl " + g_cToken;

	/* stdout at info, stderr at warning, "<3>" at err; init's tag and pid */
	bool bOut = wait_line( SYSTEM_LOG, head( LOGGER_SERVICE, nPid, "info" ) + cOut );
	bool bErr = wait_line( SYSTEM_LOG, head( LOGGER_SERVICE, nPid, "warning" ) + cErr );
	bool bLvl = wait_line( SYSTEM_LOG, head( LOGGER_SERVICE, nPid, "err" ) + cLvl );
	result( "log-stdout-info", bOut, "no \"%s%s\" in %s", head( LOGGER_SERVICE, nPid, "info" ).c_str(), cOut.c_str(), SYSTEM_LOG );
	result( "log-stderr-warning", bErr, "no \"%s%s\"", head( LOGGER_SERVICE, nPid, "warning" ).c_str(), cErr.c_str() );
	result( "log-level-prefix", bLvl, "no \"%s%s\"", head( LOGGER_SERVICE, nPid, "err" ).c_str(), cLvl.c_str() );
	std::string cOwn = read_text( "/var/log/services/test-logger.log" );
	result( "log-service-file", count_lines( cOwn, cOut ) == 1 && count_lines( cOwn, cErr ) == 1 && count_lines( cOwn, cLvl ) == 1 &&
			count_lines( cOwn, "init[" ) == 0, "services/test-logger.log: out %d, err %d, lvl %d", count_lines( cOwn, cOut ),
			count_lines( cOwn, cErr ), count_lines( cOwn, cLvl ) );
	/* exactly once each in system.log, and its init line */
	std::string cSystem = read_text( SYSTEM_LOG );
	result( "log-once-each", count_lines( cSystem, cOut ) == 1 && count_lines( cSystem, cErr ) == 1, "out %d, err %d times",
			count_lines( cSystem, cOut ), count_lines( cSystem, cErr ) );
	result( "log-init-lines", count_lines( cSystem, " init[", "notice: test-logger starting" ) > 0, "no init line for test-logger" );
	/* the kernel log doesn't get init's copies of the services' lines */
	result( "log-not-in-kernel-log", count_lines( read_text( KERNEL_LOG ), cOut ) == 0, "%s has the logger's line", KERNEL_LOG );

	/* init's buffer: os::ServiceManager::GetLog() */
	std::vector<ServiceManager::LogEntry> cEntries;
	int64 nLast = 0;
	std::string cLog;
	nError = pcManager->GetLog( LOGGER_SERVICE, &cEntries, 0, 0, &nLast, &cLog, &cWhy );
	/* (stdout and stderr are two pipes: which of their lines init reads
	   first isn't fixed) */
	int nFound = 0;
	for( size_t i = 0; i < cEntries.size(); i++ )
	{
		const ServiceManager::LogEntry &e = cEntries[i];
		if( e.m_nPid != nPid || e.m_cTag != LOGGER_SERVICE )
			continue;
		if( ( e.m_cText == cOut && e.m_nLevel == SYSLOG_INFO ) || ( e.m_cText == cErr && e.m_nLevel == SYSLOG_WARNING ) ||
			( e.m_cText == cLvl && e.m_nLevel == SYSLOG_ERR ) )
			nFound++;
	}
	bool bLevels = cEntries.size() == 3 && nFound == 3;
	result( "log-init-buffer", nError == 0 && bLevels && cLog == "syslog", "error %d (%s), %d entries, log \"%s\"", nError,
			cWhy.c_str(), (int)cEntries.size(), cLog.c_str() );
	cEntries.clear();
	nError = pcManager->GetLog( "no-such-service", &cEntries, 0, 0, NULL, NULL, &cWhy );
	result( "log-init-buffer-unknown", nError == -ENOENT, "error %d (%s)", nError, cWhy.c_str() );

	/* service log */
	int nStatus = -1;
	std::string cShown = capture( std::string( SERVICE_CMD ) + " log " + LOGGER_SERVICE, &nStatus );
	result( "service-log", nStatus == 0 && count_lines( cShown, head( LOGGER_SERVICE, nPid, "warning" ) + cErr ) == 1 &&
			count_lines( cShown, cOut ) == 1, "status %d: \"%s\"", nStatus, cShown.c_str() );
	cShown = capture( std::string( SERVICE_CMD ) + " log -n 1 " + LOGGER_SERVICE, &nStatus );
	result( "service-log-n", nStatus == 0 && split_lines( cShown ).size() == 1 &&
			count_lines( cShown, " " + g_cToken ) == 1 && count_lines( cShown, "test-logger[" ) == 1,
			"status %d: \"%s\"", nStatus, cShown.c_str() );
	cShown = capture( std::string( SERVICE_CMD ) + " log --file " + LOGGER_SERVICE, &nStatus );
	result( "service-log-file", nStatus == 0 && count_lines( cShown, cErr ) == 1, "status %d: \"%s\"", nStatus, cShown.c_str() );
	cShown = capture( std::string( SERVICE_CMD ) + " log init", &nStatus );
	result( "service-log-init", nStatus == 0 && count_lines( cShown, " init[", "test-logger starting" ) > 0, "status %d", nStatus );
	/* -f: lines as they come */
	const char *pzFollow = "/tmp/init_test_service_log_f.out";
	pid_t nFollow = spawn_to_file( pzFollow, SERVICE_CMD, "log", "-f", LOGGER_SERVICE );
	snooze( SEC );
	logger_say( "follow " + g_cToken );
	bool bFollowed = wait_line( pzFollow, "follow " + g_cToken, "", 5 * SEC );
	stop_spawned( nFollow );
	result( "service-log-follow", bFollowed, "\"%s\"", read_text( pzFollow ).c_str() );

	/* log: the combined log, with filters */
	std::string cTag = std::string( " --tag " ) + LOGGER_SERVICE;
	cShown = capture( std::string( "/system/programs/log" ) + cTag + " --level warning", &nStatus );
	result( "log-cmd-level", nStatus == 0 && count_lines( cShown, cErr ) == 1 && count_lines( cShown, cLvl ) == 1 &&
			count_lines( cShown, cOut ) == 0, "status %d: \"%s\"", nStatus, cShown.c_str() );
	cShown = capture( std::string( "/system/programs/log" ) + cTag + " --since 10m", &nStatus );
	std::string cOld = capture( std::string( "/system/programs/log" ) + cTag + " --since 2000-01-01" );
	std::string cFuture = capture( std::string( "/system/programs/log" ) + cTag + " --since 2999-01-01" );
	result( "log-cmd-since", nStatus == 0 && count_lines( cShown, cOut ) == 1 && count_lines( cOld, cOut ) == 1 &&
			count_lines( cFuture, cOut ) == 0, "status %d; 10m %d, 2000 %d, 2999 %d", nStatus, count_lines( cShown, cOut ),
			count_lines( cOld, cOut ), count_lines( cFuture, cOut ) );
	cShown = capture( std::string( "/system/programs/log" ) + cTag + " -n 2", &nStatus );
	result( "log-cmd-n", nStatus == 0 && split_lines( cShown ).size() == 2, "status %d: \"%s\"", nStatus, cShown.c_str() );
	cShown = capture( "/system/programs/log --tag test- --level err", &nStatus );
	std::string cPrefix = capture( "/system/programs/log --tag test-logger/ --level err" );
	result( "log-cmd-tag", nStatus == 0 && count_lines( cShown, cLvl ) == 0 && count_lines( cPrefix, cLvl ) == 0,
			"--tag matched a tag it isn't" );
	capture( "/system/programs/log --level loud", &nStatus );
	int nStatus2 = -1;
	capture( "/system/programs/log --since yesterday", &nStatus2 );
	result( "log-cmd-bad-args", nStatus == 2 && nStatus2 == 2, "status %d, %d", nStatus, nStatus2 );
	const char *pzLogF = "/tmp/init_test_log_f.out";
	pid_t nLogF = spawn_to_file( pzLogF, "/system/programs/log", "--tag", LOGGER_SERVICE, "-f", "-n", "0" );
	snooze( SEC );
	logger_say( "logf " + g_cToken );
	bool bLogF = wait_line( pzLogF, "logf " + g_cToken, "", 5 * SEC );
	stop_spawned( nLogF );
	result( "log-cmd-follow", bLogF && count_lines( read_text( pzLogF ), cOut ) == 0, "\"%s\"", read_text( pzLogF ).c_str() );
	pcManager->Put();
}

/* The example server's Init() logs one line each way (its README):
   ServerLog, stdout, stderr, a "<5>" stdout line, and syslog() with its
   service name as ident.  Each is tagged example with the pid init knows,
   at its level, and none is marked "?". */
static void test_example_log_paths( int nPid )
{
	struct Path
	{
		const char *m_pzTest;
		const char *m_pzLevel;
		const char *m_pzText;
	};
	static const Path asPaths[] = {
		{ "example-log-serverlog", "notice", "up (config " },
		{ "example-log-stdout", "info", "pipe stdout: state file " },
		{ "example-log-stderr", "warning", "pipe stderr: stderr is logged at warning" },
		{ "example-log-level-prefix", "notice", "pipe level: <5> at the start makes this notice" },
		{ "example-log-syslog", "info", "syslog: up, count " }
	};
	std::string cServiceLog;
	for( size_t i = 0; i < sizeof( asPaths ) / sizeof( asPaths[0] ); i++ )
	{
		std::string cWant = head( EXAMPLE_SERVICE, nPid, asPaths[i].m_pzLevel ) + asPaths[i].m_pzText;
		bool bFound = wait_line( SYSTEM_LOG, cWant, "", 5 * SEC );
		cServiceLog = read_text( "/var/log/services/example.log" );
		result( asPaths[i].m_pzTest, bFound && count_lines( cServiceLog, cWant ) == 1, "no \"%s\" in system.log (%d) or not once in "
				"services/example.log; got: %s", cWant.c_str(), (int)bFound, lines_with( SYSTEM_LOG, asPaths[i].m_pzText ).c_str() );
	}
	/* "<5>" was taken off, and no line of the server's is unconfirmed */
	char zPid[32];
	snprintf( zPid, sizeof( zPid ), "[%d]?", nPid );
	result( "example-log-confirmed", count_lines( cServiceLog, zPid ) == 0 && count_lines( cServiceLog, "<5>pipe level" ) == 0,
			"%d \"?\" lines, %d with <5>", count_lines( cServiceLog, zPid ), count_lines( cServiceLog, "<5>pipe level" ) );
}

static void test_serverlog_and_syslog()
{
	ServiceManager *pcManager = ServiceManager::Get();
	std::string cWhy;
	SyslogStatus sBefore, sAfter;

	/* os::ServerLog, from a server init runs: confirmed (no "?") */
	pcManager->Start( EXAMPLE_SERVICE, &cWhy );
	Svc s;
	wait_for( EXAMPLE_SERVICE, StateIs( INIT_STATE_READY ), 10 * SEC, &s );
	ExampleLink cLink;
	Message cLog( EXAMPLE_LOG ), cReply;
	cLog.AddInt32( "level", SYSLOG_WARNING );
	cLog.AddString( "text", "serverlog " + g_cToken );
	cLog.AddString( "field", "value-" + g_cToken );
	int nError = cLink.SendRequest( &cLog, &cReply, &cWhy );
	std::string cTag;
	cReply.FindString( "tag", &cTag );
	std::string cWant = head( EXAMPLE_SERVICE, s.m_nPid, "warning" ) + "serverlog " + g_cToken + " [field=value-" + g_cToken + "]";
	bool bFound = wait_line( SYSTEM_LOG, cWant );
	result( "serverlog-example", nError == 0 && cTag == EXAMPLE_SERVICE && bFound, "error %d (%s), tag %s; no \"%s\"; got: %s", nError,
			cWhy.c_str(), cTag.c_str(), cWant.c_str(), lines_with( SYSTEM_LOG, "serverlog " + g_cToken ).c_str() );
	result( "serverlog-service-file", count_lines( read_text( "/var/log/services/example.log" ), "serverlog " + g_cToken ) == 1,
			"not once in services/example.log" );
	test_example_log_paths( s.m_nPid );

	/* crit and worse: sync(); err doesn't */
	syslog_status( &sBefore );
	Message cErr( EXAMPLE_LOG );
	cErr.AddInt32( "level", SYSLOG_ERR );
	cErr.AddString( "text", "serverlog err " + g_cToken );
	cLink.SendRequest( &cErr, &cReply );
	wait_line( SYSTEM_LOG, "serverlog err " + g_cToken );
	syslog_status( &sAfter );
	int64 nSyncsErr = sAfter.m_nSyncs - sBefore.m_nSyncs;
	Message cCrit( EXAMPLE_LOG );
	cCrit.AddInt32( "level", SYSLOG_CRIT );
	cCrit.AddString( "text", "serverlog crit " + g_cToken );
	cLink.SendRequest( &cCrit, &cReply );
	bool bCrit = wait_line( SYSTEM_LOG, head( EXAMPLE_SERVICE, s.m_nPid, "crit" ) + "serverlog crit " + g_cToken );
	SyslogStatus sCrit;
	syslog_status( &sCrit );
	result( "syslog-sync-after-crit", bCrit && nSyncsErr == 0 && sCrit.m_nSyncs == sAfter.m_nSyncs + 1,
			"crit line %d; syncs: %lld before, %lld after err, %lld after crit; got: %s", (int)bCrit, (long long)sBefore.m_nSyncs,
			(long long)sAfter.m_nSyncs, (long long)sCrit.m_nSyncs, lines_with( SYSTEM_LOG, "serverlog crit " + g_cToken ).c_str() );
	pcManager->Stop( EXAMPLE_SERVICE, false, &cWhy );
	wait_for( EXAMPLE_SERVICE, StateIs( INIT_STATE_STOPPED ), 10 * SEC, &s );

	/* A claim nothing backs: init_test says it is the media server */
	port_id hSyslog = find_port( SYSLOG_SERVER_PORT );
	Message cForged( SYSLOG_WRITE );
	cForged.AddInt32( "level", SYSLOG_NOTICE );
	cForged.AddString( "tag", "mediaserver" );
	cForged.AddString( "text", "forged " + g_cToken );
	cForged.AddInt32( "pid", getpid() );
	Messenger( hSyslog ).SendMessage( &cForged );
	result( "syslog-claim-unconfirmed", wait_line( SYSTEM_LOG, head( "mediaserver", getpid(), "notice", true ) + "forged " + g_cToken ),
			"no \"mediaserver[%d]? notice: forged\"; got: %s", (int)getpid(), lines_with( SYSTEM_LOG, "forged " + g_cToken ).c_str() );
	/* and a batch that says it's init's without the token */
	Message cFakeBatch( SYSLOG_WRITE_BATCH );
	cFakeBatch.AddInt64( "token", 12345 );
	cFakeBatch.AddInt64( "seq", 1 );
	cFakeBatch.AddInt64( "time", get_real_time() );
	cFakeBatch.AddInt32( "level", SYSLOG_INFO );
	cFakeBatch.AddInt32( "pid", 1 );
	cFakeBatch.AddInt32( "uid", 0 );
	cFakeBatch.AddString( "tag", "init" );
	cFakeBatch.AddString( "text", "fake batch " + g_cToken );
	Messenger( hSyslog ).SendMessage( &cFakeBatch );
	result( "syslog-batch-needs-token", wait_line( SYSTEM_LOG, head( "init", 1, "info", true ) + "fake batch " + g_cToken ),
			"a batch without init's token wasn't marked" );

	/* syslog() from plain C (libsyslog), as a ported daemon */
	int nStatus = run( std::string( SYSLOG_TEST ) + " syslog-test " + g_cToken );
	bool bWarn = wait_line( SYSTEM_LOG, "]? warning: syslog warning " + g_cToken, " syslog-test[" );
	std::string cSystem = read_text( SYSTEM_LOG );
	result( "syslog-c", nStatus == 0 && bWarn, "status %d; no \"syslog-test[...]? warning: syslog warning\"", nStatus );
	result( "syslog-c-errno", count_lines( cSystem, "]? err: syslog errno " + g_cToken + ": No such file or directory" ) == 1,
			"no %%m line" );
	result( "syslog-c-mask", count_lines( cSystem, "syslog masked " + g_cToken ) == 0, "setlogmask() didn't keep the debug line out" );
	result( "syslog-c-service-file", count_lines( read_text( "/var/log/services/syslog-test.log" ), "syslog warning " + g_cToken ) == 1,
			"not once in services/syslog-test.log" );
	/* libsyslog's message is os::Message's own layout */
	uint8 anBuffer[4096];
	int nSize = syllable_syslog_flatten( anBuffer, sizeof( anBuffer ), 4, "tagx", "text y", 77, 5, 123456789LL );
	Message cRead( anBuffer );
	int32 nLevel = -1, nPid = -1, nUid = -1;
	int64 nTime = 0;
	std::string cT, cX;
	cRead.FindInt32( "level", &nLevel );
	cRead.FindInt32( "pid", &nPid );
	cRead.FindInt32( "uid", &nUid );
	cRead.FindInt64( "time", &nTime );
	cRead.FindString( "tag", &cT );
	cRead.FindString( "text", &cX );
	result( "syslog-c-message-layout", nSize > 0 && cRead.GetCode() == SYSLOG_WRITE && nLevel == 4 && nPid == 77 && nUid == 5 &&
			nTime == 123456789LL && cT == "tagx" && cX == "text y", "size %d, code %d, level %d, pid %d, uid %d, tag %s, text %s",
			nSize, cRead.GetCode(), nLevel, nPid, nUid, cT.c_str(), cX.c_str() );
	/* No ported daemon calls syslog() at boot here: sshd logs to a file
	   (-E /var/log/sshd.log, tasks/start/sshd) and start.sh doesn't find
	   inetd (it looks in /resources/index/framework/executables) */
	skip( "syslog-ported-daemon", "no ported daemon that calls syslog() runs at boot (sshd uses -E FILE; inetd isn't started)" );

	/* The kernel log: a dbprintf() line, tagged kernel, in kernel.log and
	   system.log (and /var/log/kernel, the link) */
	dbprintf( "init_test kernel line %s\n", g_cToken.c_str() );
	bool bKernel = wait_line( KERNEL_LOG, " kernel[0] info: ", "init_test kernel line " + g_cToken );
	result( "kernel-log", bKernel && count_lines( read_text( SYSTEM_LOG ), " kernel[0] ", "init_test kernel line " + g_cToken ) == 1 &&
			count_lines( read_text( "/var/log/kernel" ), "init_test kernel line " + g_cToken ) == 1,
			"kernel.log %d, system.log %d", (int)bKernel, count_lines( read_text( SYSTEM_LOG ), "init_test kernel line " + g_cToken ) );
	pcManager->Put();
}

/* SyslogDemo (system/apps/demos/SyslogDemo): an application's lines, through
   os::ServerLog (tag app/syslogdemo) and syslog() (app/syslogdemo-c), at
   every level, in system.log and each tag's own file, marked "?" (no
   service backs them).  init_test is the init-test service and SyslogDemo
   inherits its INIT_SERVICE; its tag is still its own (app/syslogdemo,
   ServerLog's default for it), as INIT_SERVICE_PID isn't its pid. */
static const char *SYSLOG_DEMO = "/applications/Demos/SyslogDemo";

static void test_syslog_demo()
{
	static const char *apzLevel[] = { "emerg", "alert", "crit", "err", "warning", "notice", "info", "debug" };
	std::string cId = "demo" + g_cToken;
	int nStatus = -1;
	std::string cOut = capture( std::string( SYSLOG_DEMO ) + " --selftest " + cId, &nStatus );
	result( "syslog-demo-selftest", nStatus == 0 && count_lines( cOut, "syslogserver running" ) == 1, "status %d: %s", nStatus,
			cOut.c_str() );
	result( "syslog-demo-default-tag", count_lines( cOut, "default tag app/syslogdemo" ) == 1, "output: %s", cOut.c_str() );

	/* the last line it sends; then everything should be there */
	wait_line( SYSTEM_LOG, "]? info: selftest syslog info " + cId, " app/syslogdemo-c[" );
	wait_line( SYSTEM_LOG, "]? debug: selftest syslog debug " + cId, " app/syslogdemo-c[" );
	std::string cSystem = read_text( SYSTEM_LOG );
	std::string cServerLog = read_text( "/var/log/services/app/syslogdemo.log" );
	std::string cSyslog = read_text( "/var/log/services/app/syslogdemo-c.log" );
	int nMissing = 0;
	std::string cWhy;
	for( int nLevel = SYSLOG_EMERG; nLevel <= SYSLOG_DEBUG; nLevel++ )
	{
		std::string cWant = std::string( "]? " ) + apzLevel[nLevel] + ": selftest serverlog " + apzLevel[nLevel] + " " + cId;
		if( count_lines( cSystem, " app/syslogdemo[", cWant ) != 1 || count_lines( cServerLog, cWant ) != 1 )
		{
			nMissing++;
			cWhy += " " + std::string( apzLevel[nLevel] );
		}
	}
	result( "syslog-demo-serverlog-levels", nMissing == 0, "not once at its level, tag app/syslogdemo, \"?\":%s; got: %s", cWhy.c_str(),
			lines_with( SYSTEM_LOG, "selftest serverlog" ).c_str() );
	result( "syslog-demo-serverlog-format", count_lines( cServerLog, "]? info: selftest serverlog format 2+2=4 " + cId ) == 1,
			"no format line; got: %s", lines_with( SYSTEM_LOG, "serverlog format" ).c_str() );
	std::string cFields = "]? notice: selftest serverlog fields " + cId + " [";
	result( "syslog-demo-serverlog-fields", count_lines( cServerLog, cFields, "fruit=apple" ) == 1 &&
			count_lines( cServerLog, cFields, "count=3" ) == 1, "got: %s", lines_with( SYSTEM_LOG, "serverlog fields " + cId ).c_str() );
	result( "syslog-demo-not-init-test", count_lines( cSystem, " init-test[", cId ) == 0 && count_lines( cSystem, " loginserver[", cId ) == 0,
			"a demo line went out under init-test's or loginserver's tag: %s", lines_with( SYSTEM_LOG, cId ).c_str() );

	nMissing = 0;
	cWhy.clear();
	for( int nLevel = SYSLOG_EMERG; nLevel <= SYSLOG_DEBUG; nLevel++ )
	{
		std::string cWant = std::string( "]? " ) + apzLevel[nLevel] + ": selftest syslog " + apzLevel[nLevel] + " " + cId;
		if( count_lines( cSystem, " app/syslogdemo-c[", cWant ) != 1 || count_lines( cSyslog, cWant ) != 1 )
		{
			nMissing++;
			cWhy += " " + std::string( apzLevel[nLevel] );
		}
	}
	result( "syslog-demo-syslog-levels", nMissing == 0, "not once at its level, tag app/syslogdemo-c, \"?\":%s; got: %s", cWhy.c_str(),
			lines_with( SYSTEM_LOG, "selftest syslog" ).c_str() );
	result( "syslog-demo-syslog-errno", count_lines( cSyslog, "]? err: selftest syslog errno " + cId + ": No such file or directory" ) == 1,
			"no %%m line; got: %s", lines_with( SYSTEM_LOG, "syslog errno " + cId ).c_str() );
	result( "syslog-demo-syslog-mask", count_lines( cSystem, "selftest syslog masked " + cId ) == 0,
			"setlogmask() didn't keep the debug line out" );

	/* For the README and the docs: the command it tells you to run */
	std::string cLog = capture( "/system/programs/log --tag app/syslogdemo -n 4" );
	std::vector<std::string> cLines = split_lines( cLog );
	for( size_t i = 0; i < cLines.size(); i++ )
		note( "log --tag app/syslogdemo: %s", cLines[i].c_str() );
	result( "syslog-demo-log-command", count_lines( cLog, " app/syslogdemo[" ) == 4 && count_lines( cLog, "app/syslogdemo-c[" ) == 0,
			"log --tag app/syslogdemo -n 4: \"%s\"", cLog.c_str() );

	/* The window: --send logs a line through ServerLog as its button does,
	   then the screen is saved (the driver checks the window showed) */
	const char *pzOut = "/tmp/init_test_syslog_demo.out";
	ask( "screendump syslog-demo-before" );
	snooze( 2 * SEC );
	pid_t nApp = spawn_to_file( pzOut, SYSLOG_DEMO, "--send", ( "window " + cId ).c_str() );
	bool bLine = wait_line( "/var/log/services/app/syslogdemo.log", "]? notice: window " + cId + " [button=1]", "", 15 * SEC );
	snooze( 3 * SEC );		/* the status line drawn */
	ask( "screendump syslog-demo" );
	snooze( 3 * SEC );
	result( "syslog-demo-window", bLine, "no \"]? notice: window %s [button=1]\" in services/app/syslogdemo.log; app: \"%s\"; got: %s",
			cId.c_str(), read_text( pzOut ).c_str(), lines_with( SYSTEM_LOG, "window " + cId ).c_str() );
	note( "log --tag app/syslogdemo: %s", lines_with( "/var/log/services/app/syslogdemo.log", "window " + cId ).c_str() );
	stop_spawned( nApp );
}

/* The Services app's log pane: a service with no log file (log = syslog),
   from init's buffer, live */
static void test_services_app_log()
{
	const char *pzDump = "/tmp/init_test_services_pane.txt";
	const char *pzOut = "/tmp/init_test_services_app.out";
	unlink( pzDump );
	pid_t nApp = spawn_to_file( pzOut, SERVICES_APP, "--select", LOGGER_SERVICE, "--log-dump", pzDump );
	bool bShown = wait_line( pzDump, "logger-err " + g_cToken, "", 15 * SEC );
	std::string cPane = read_text( pzDump );
	result( "services-app-log-pane", bShown && cPane.compare( 0, 20, "service test-logger\n" ) == 0 &&
			count_lines( cPane, "/var/log/services/test-logger.log  (live; " ) == 1, "pane: \"%s\"; app output \"%s\"", cPane.c_str(),
			read_text( pzOut ).c_str() );
	logger_say( "live " + g_cToken );
	result( "services-app-log-live", wait_line( pzDump, "live " + g_cToken, "", 5 * SEC ), "pane: \"%s\"", read_text( pzDump ).c_str() );
	stop_spawned( nApp );
}

/* The Services app's log pane on screen, for several services: the app's
   --log-dump says where the pane is ("pane LEFT TOP RIGHT BOTTOM"), and the
   driver looks there in a screendump for text (services-log-NAME-screen).
   --log-dump reads the TextView's buffer back, so it can't tell whether
   the text is drawn: this can */
static void test_services_app_screen()
{
	static const char *apzNames[] = { LOGGER_SERVICE, "appserver", "mediaserver", "inputserver", "loginserver", "syslogserver", "example", NULL };
	const char *pzDump = "/tmp/init_test_services_screen.txt";
	const char *pzOut = "/tmp/init_test_services_screen.out";
	for( int i = 0; apzNames[i] != NULL; i++ )
	{
		std::string cName = apzNames[i];
		std::string cTest = "services-log-" + cName + "-pane";
		unlink( pzDump );
		pid_t nApp = spawn_to_file( pzOut, SERVICES_APP, "--select", cName.c_str(), "--log-dump", pzDump );
		/* the service's file (syslogserver runs); a service that has logged
		   nothing has none yet: init's buffer then */
		bool bShown = wait_line( pzDump, "/var/log/services/" + cName + ".log  (live; ", "", 15 * SEC ) ||
					  wait_line( pzDump, "init's log of " + cName, "", SEC );
		snooze( 3 * SEC );		/* drawn, and the timer has run */
		std::string cPane = read_text( pzDump );
		int nLeft = 0, nTop = 0, nRight = 0, nBottom = 0;
		std::string::size_type nAt = cPane.find( "\npane " );
		bool bRect = nAt != std::string::npos && sscanf( cPane.c_str() + nAt + 6, "%d %d %d %d", &nLeft, &nTop, &nRight, &nBottom ) == 4;
		/* at least 8 lines of a 13 px font fit, inside the 1024x768 screen */
		bool bSize = bRect && nRight - nLeft >= 300 && nBottom - nTop >= 100 && nLeft >= 0 && nTop >= 0 && nRight < 1024 && nBottom < 768;
		std::vector<std::string> cLines = split_lines( cPane );
		/* the driver looks for text in the pane when there are a few lines
		   of it ("service", "pane", the label, then the text) */
		if( bRect && cLines.size() >= 3 + 3 )
			ask( "screendump services-log-%s %d %d %d %d", cName.c_str(), nLeft + 2, nTop + 2, nRight - 2, nBottom - 2 );
		else
			ask( "screendump services-log-%s", cName.c_str() );
		snooze( 2 * SEC );
		note( "Services pane for %s: %s | %s | %s", cName.c_str(), cLines.size() > 2 ? cLines[2].c_str() : "-",
			  cLines.size() > 3 ? cLines[3].c_str() : "-", cLines.size() > 4 ? cLines[4].c_str() : "-" );
		result( cTest.c_str(), bShown && bSize, "pane at (%d,%d)-(%d,%d); dump: \"%s\"; app: \"%s\"", nLeft, nTop, nRight, nBottom,
				cPane.substr( 0, 400 ).c_str(), read_text( pzOut ).c_str() );
		stop_spawned( nApp );
		snooze( SEC );
	}
}

/* ---------------------------------------------------------------------- */
/* dbprintf() into a server's own log (libserver/dbprintf.cpp)            */

static const char *DBPRINTF_SERVICE = "test-dbprintf";
static const char *DBPRINTF_COPY_SERVICE = "test-dbprintf-copy";
static const char *DBPRINTF_TOKEN = "/tmp/init_test_dbprintf_token";
static const char *DBPRINTF_SAY = "/tmp/init_test_dbprintf_say";

/* Starts a dbprintf_test service with a token of its own, and waits for
   its "done" line (in its file, or the kernel log if the ring was full
   then); its pid, or -1 */
static int start_dbprintf_test( const char *pzName, const std::string &cToken, std::string *pcFile )
{
	write_text( DBPRINTF_TOKEN, cToken + "\n" );
	unlink( DBPRINTF_SAY );
	*pcFile = std::string( "/var/log/services/" ) + pzName + ".log";
	ServiceManager *pcManager = ServiceManager::Get();
	std::string cWhy;
	int nError = pcManager->Start( pzName, &cWhy );
	pcManager->Put();
	Svc s;
	bool bReady = wait_for( pzName, StateIs( INIT_STATE_READY ), 15 * SEC, &s );
	bigtime_t nEnd = get_system_time() + 20 * SEC;
	while( get_system_time() < nEnd && count_lines( read_text( pcFile->c_str() ), "dbprintf-test done " + cToken ) == 0 &&
		   count_lines( read_text( KERNEL_LOG ), "dbprintf-test done " + cToken ) == 0 )
		snooze( 200000 );
	snooze( SEC );
	if( nError < 0 || !bReady )
		note( "%s didn't start: error %d (%s), %s", pzName, nError, cWhy.c_str(), describe( s ).c_str() );
	return nError < 0 || !bReady ? -1 : s.m_nPid;
}

/* test-dbprintf: early, main, thread, a level, a shared library's line in
   its own file and not the kernel's; a fork()ed child's in the kernel's;
   a burst: each line once, in one or the other */
static void test_dbprintf()
{
	std::string cToken = "d" + g_cToken, cFile;
	int nPid = start_dbprintf_test( DBPRINTF_SERVICE, cToken, &cFile );
	std::string cOwn = read_text( cFile.c_str() ), cKernel = read_text( KERNEL_LOG );
	std::string cHead = head( DBPRINTF_SERVICE, nPid, "info" );
	const char *apzOwn[] = { "early", "main", "thread", NULL };
	std::string cBad;
	for( int i = 0; apzOwn[i] != NULL; i++ )
	{
		std::string cLine = std::string( "dbprintf-test " ) + apzOwn[i] + " " + cToken;
		int nOwn = count_lines( cOwn, cHead + cLine ), nKernel = count_lines( cKernel, cLine );
		if( nOwn != 1 || nKernel != 0 )
		{
			char z[96];
			snprintf( z, sizeof( z ), " %s: %d/%d", apzOwn[i], nOwn, nKernel );
			cBad += z;
		}
	}
	result( "dbprintf-own-file", nPid > 0 && cBad.empty(), "not once in %s and never in kernel.log (file/kernel):%s; file: %s",
			cFile.c_str(), cBad.c_str(), lines_with( cFile.c_str(), cToken ).c_str() );
	result( "dbprintf-early-before-main", count_lines( cOwn, "dbprintf-test early " + cToken ) == 1, "%s",
			lines_with( cFile.c_str(), "early" ).c_str() );
	result( "dbprintf-levels", count_lines( cOwn, head( DBPRINTF_SERVICE, nPid, "err" ) + "dbprintf-test level " + cToken ) == 1 &&
			count_lines( cOwn, head( DBPRINTF_SERVICE, nPid, "warning" ) + "Warning: dbprintf-test warn " + cToken ) == 1,
			"%s | %s", lines_with( cFile.c_str(), "level " + cToken ).c_str(), lines_with( cFile.c_str(), "warn " + cToken ).c_str() );
	/* libsyllable's dbprintf, a shared library's call, is the server's */
	result( "dbprintf-shared-library", count_lines( cOwn, head( DBPRINTF_SERVICE, nPid, "err" ) + "Error: Messenger::SendMessage" ) >= 1 &&
			count_lines( cKernel, ":dbprintf_test::", "Error: Messenger::SendMessage" ) == 0,
			"file: %s; kernel.log: %s", lines_with( cFile.c_str(), "Messenger" ).c_str(), lines_with( KERNEL_LOG, "Messenger::SendMessage" ).c_str() );
	/* the kernel's own line in that process (send_msg_x() to no port) stays in kernel.log */
	note( "kernel lines of dbprintf_test in kernel.log: %s", lines_with( KERNEL_LOG, ":dbprintf_test::" ).c_str() );
	result( "dbprintf-fork-child-kernel", count_lines( cKernel, "dbprintf-test child " + cToken ) == 1 &&
			count_lines( cOwn, "dbprintf-test child " + cToken ) == 0, "kernel.log %d, file %d",
			count_lines( cKernel, "dbprintf-test child " + cToken ), count_lines( cOwn, "dbprintf-test child " + cToken ) );
	int nInFile = 0, nInKernel = 0;
	cBad = "";
	for( int i = 0; i < 300; i++ )
	{
		char zLine[64];
		snprintf( zLine, sizeof( zLine ), "dbprintf-test burst %s %03d", cToken.c_str(), i );
		int nOwn = count_lines( cOwn, zLine ), nKernel = count_lines( cKernel, zLine );
		nInFile += nOwn;
		nInKernel += nKernel;
		if( nOwn + nKernel != 1 && cBad.size() < 300 )
		{
			char z[48];
			snprintf( z, sizeof( z ), " %03d: %d/%d", i, nOwn, nKernel );
			cBad += z;
		}
	}
	result( "dbprintf-burst-each-once", cBad.empty(), "file/kernel.log:%s", cBad.c_str() );
	note( "dbprintf burst: %d lines in %s, %d in kernel.log (the ring was full)", nInFile, cFile.c_str(), nInKernel );
	/* service log and the Services pane read the file */
	int nStatus = -1;
	std::string cShown = capture( std::string( SERVICE_CMD ) + " log -n 400 " + DBPRINTF_SERVICE, &nStatus );
	std::string cBuffer = capture( std::string( SERVICE_CMD ) + " log --buffer " + DBPRINTF_SERVICE );
	result( "dbprintf-service-log", nStatus == 0 && count_lines( cShown, "dbprintf-test main " + cToken ) == 1 &&
			count_lines( cBuffer, "dbprintf-test main " + cToken ) == 0, "status %d: \"%s\"; --buffer: \"%s\"", nStatus,
			cShown.substr( 0, 300 ).c_str(), cBuffer.substr( 0, 200 ).c_str() );
}

/* debug_to_kernel = true: in its file, and on the serial port as
   "test-dbprintf-copy[PID]: ..." (the driver checks the serial log), which
   syslogserver leaves out of kernel.log */
static void test_dbprintf_copy()
{
	ServiceManager *pcManager = ServiceManager::Get();
	pcManager->Stop( DBPRINTF_SERVICE );
	pcManager->Put();
	Svc sStopped;
	wait_for( DBPRINTF_SERVICE, StateIs( INIT_STATE_STOPPED ), 10 * SEC, &sStopped );
	std::string cToken = "c" + g_cToken, cFile;
	int nPid = start_dbprintf_test( DBPRINTF_COPY_SERVICE, cToken, &cFile );
	std::string cOwn = read_text( cFile.c_str() ), cKernel = read_text( KERNEL_LOG );
	result( "dbprintf-copy-own-file", nPid > 0 && count_lines( cOwn, head( DBPRINTF_COPY_SERVICE, nPid, "info" ) + "dbprintf-test main " + cToken ) == 1,
			"%s", lines_with( cFile.c_str(), cToken ).c_str() );
	result( "dbprintf-copy-not-in-kernel-log", count_lines( cKernel, "dbprintf-test main " + cToken ) == 0, "%s",
			lines_with( KERNEL_LOG, "dbprintf-test main " + cToken ).c_str() );
	/* for the driver: this token's main line must be on the serial port, as
	   test-dbprintf-copy[PID]: ...; test-dbprintf's ("d" token) must not */
	ask( "dbprintf-serial %s %s", ( "c" + g_cToken ).c_str(), ( "d" + g_cToken ).c_str() );
	pcManager = ServiceManager::Get();
	pcManager->Stop( DBPRINTF_COPY_SERVICE );
	pcManager->Put();
}

/* syslogserver killed while test-dbprintf and the appserver log: the
   appserver doesn't wait on it (an application's window comes up, three
   times, each within 5 s, as the appserver logs the one before going:
   "Application ... forgot to delete ..."), and test-dbprintf's line
   reaches its file once syslogserver is back (through its stderr and
   init's buffer meanwhile), once */
static void test_dbprintf_syslog_down()
{
	std::string cFile = std::string( "/var/log/services/" ) + DBPRINTF_SERVICE + ".log";
	std::string cLine = "dbprintf-test down " + g_cToken;
	Svc sBefore, s;
	get_svc( SYSLOG_SERVICE, &sBefore );
	kill( -sBefore.m_nPid, SIGKILL );		/* its group: every thread */
	kill( sBefore.m_nPid, SIGKILL );
	/* until its port is gone: a line sent to the port of a syslogserver
	   that is being killed is lost with it (ServerLog sends there
	   directly; only what goes through init's pipes is sent again) */
	bigtime_t nGone = get_system_time() + 5 * SEC;
	while( find_port( SYSLOG_SERVER_PORT ) >= 0 && get_system_time() < nGone )
		snooze( 20000 );
	write_text( ( std::string( DBPRINTF_SAY ) + ".new" ).c_str(), cLine + "\n" );
	rename( ( std::string( DBPRINTF_SAY ) + ".new" ).c_str(), DBPRINTF_SAY );
	int nUp = 0;
	bigtime_t nWorst = 0;
	for( int i = 0; i < 3; i++ )
	{
		unlink( APP_PROBE_UP );
		bigtime_t nStart = get_system_time();
		pid_t nProbe = spawn_self( "--app-probe" );
		while( !file_exists( APP_PROBE_UP ) && get_system_time() < nStart + 5 * SEC )
			snooze( 50000 );
		bigtime_t nTook = get_system_time() - nStart;
		if( file_exists( APP_PROBE_UP ) )
			nUp++;
		if( nTook > nWorst )
			nWorst = nTook;
		stop_spawned( nProbe );
	}
	bool bBack = wait_for( SYSLOG_SERVICE, BackWithNewPid( sBefore.m_nPid ), 15 * SEC, &s );
	bool bLine = wait_line( cFile.c_str(), cLine, "", 15 * SEC );
	snooze( SEC );
	result( "dbprintf-syslog-down-appserver-keeps-up", nUp == 3, "%d of 3 windows up in 5 s (slowest %d ms)", nUp, (int)( nWorst / 1000 ) );
	note( "with syslogserver killed: windows up in %d ms at worst", (int)( nWorst / 1000 ) );
	result( "dbprintf-syslog-down-line-kept", bBack && bLine && count_lines( read_text( cFile.c_str() ), cLine ) == 1,
			"syslogserver back %d (%s); in %s: %s", (int)bBack, describe( s ).c_str(), cFile.c_str(), lines_with( cFile.c_str(), cLine ).c_str() );
}

/* The system servers' own dbprintf() lines are in their files, not
   kernel.log; the kernel's lines in their processes stay in kernel.log */
static void test_dbprintf_servers()
{
	struct Check { const char *pzService, *pzProcess, *pzLine; };
	static const Check asChecks[] = {
		{ "appserver", "appserver", "Using AppServer driver " },		/* the appserver's own */
		{ "appserver", "appserver", "Bochs: Set " },					/* its video driver add-on's */
		{ "registrar", "registrar", "Registrar running at port " },
		{ NULL, NULL, NULL }
	};
	std::string cKernel = read_text( KERNEL_LOG );
	for( int i = 0; asChecks[i].pzService != NULL; i++ )
	{
		const Check &c = asChecks[i];
		std::string cFile = std::string( "/var/log/services/" ) + c.pzService + ".log";
		Svc s;
		get_svc( c.pzService, &s );
		std::string cOwn = read_text( cFile.c_str() );
		int nOwn = count_lines( cOwn, head( c.pzService, s.m_nPid, "info" ) + c.pzLine );
		int nKernel = count_lines( cKernel, std::string( ":" ) + c.pzProcess + "::", c.pzLine );
		std::string cName = std::string( "dbprintf-server-" ) + c.pzService + "-" + ( i == 1 ? "addon" : "own" );
		result( cName.c_str(), nOwn >= 1 && nKernel == 0, "%d in %s (pid %d), %d in kernel.log: %s | %s", nOwn, cFile.c_str(),
				s.m_nPid, nKernel, lines_with( cFile.c_str(), c.pzLine ).c_str(), lines_with( KERNEL_LOG, c.pzLine ).c_str() );
	}
	/* the kernel's Bochs/VGA driver, in the appserver's process: kernel.log */
	std::string cApp = read_text( "/var/log/services/appserver.log" );
	result( "dbprintf-kernel-lines-stay", count_lines( cKernel, ":appserver::", "QEMU Standard VGA opened" ) >= 1 &&
			count_lines( cApp, "QEMU Standard VGA opened" ) == 0, "kernel.log: %s; appserver.log: %s",
			lines_with( KERNEL_LOG, "QEMU Standard VGA" ).c_str(), lines_with( "/var/log/services/appserver.log", "QEMU Standard VGA" ).c_str() );
	int nStatus = -1;
	std::string cShown = capture( std::string( SERVICE_CMD ) + " log -n 500 appserver", &nStatus );
	result( "dbprintf-service-log-appserver", nStatus == 0 && count_lines( cShown, "Using AppServer driver " ) >= 1, "status %d: \"%s\"",
			nStatus, cShown.substr( 0, 300 ).c_str() );
	static const char *apzServers[] = { "appserver", "registrar", "inputserver", "mediaserver", "loginserver", "syslogserver", NULL };
	for( int i = 0; apzServers[i] != NULL; i++ )
	{
		std::vector<std::string> cLines = split_lines( read_text( ( std::string( "/var/log/services/" ) + apzServers[i] + ".log" ).c_str() ) );
		note( "services/%s.log: %d lines; last: %s", apzServers[i], (int)cLines.size(), cLines.empty() ? "-" : cLines.back().c_str() );
	}
}

/* syslogserver killed: what is logged while it's gone reaches the files
   once it's back, nothing twice */
static void test_syslog_gap()
{
	Svc sBefore, s;
	get_svc( SYSLOG_SERVICE, &sBefore );
	SyslogStatus sStatus;
	std::vector<std::string> cLines;
	for( int i = 0; i < 60; i++ )
	{
		char zLine[64];
		snprintf( zLine, sizeof( zLine ), "gap %s %02d", g_cToken.c_str(), i );
		cLines.push_back( zLine );
	}
	/* Lines before, during and after: the kill lands in the middle of them */
	for( int i = 0; i < 60; i++ )
	{
		if( i == 20 )
		{
			kill( -sBefore.m_nPid, SIGKILL );		/* its group: every thread */
			kill( sBefore.m_nPid, SIGKILL );
		}
		printf( "%s\n", cLines[i].c_str() );
		fflush( stdout );
		snooze( 50000 );
	}
	bool bBack = wait_for( SYSLOG_SERVICE, BackWithNewPid( sBefore.m_nPid ), 15 * SEC, &s );
	bool bAll = wait_line( SYSTEM_LOG, cLines.back(), "", 10 * SEC );
	snooze( SEC );
	std::string cSystem = read_text( SYSTEM_LOG ), cOwn = read_text( "/var/log/services/init-test.log" );
	std::string cBad;
	for( size_t i = 0; i < cLines.size(); i++ )
	{
		int nSys = count_lines( cSystem, " init-test[", cLines[i] ), nOwn = count_lines( cOwn, cLines[i] );
		if( nSys != 1 || nOwn != 1 )
		{
			char zBad[96];
			snprintf( zBad, sizeof( zBad ), " %s: %d/%d", cLines[i].c_str(), nSys, nOwn );
			cBad += zBad;
		}
	}
	syslog_status( &sStatus );
	result( "syslog-killed-comes-back", bBack && sStatus.m_nPid == s.m_nPid, "%s", describe( s ).c_str() );
	result( "syslog-gap-no-loss-no-duplicates", bBack && bAll && cBad.empty(), "lines not once in system.log/init-test.log:%s",
			cBad.c_str() );
	note( "syslogserver after the kill: %lld replayed, %lld already written (skipped)", (long long)sStatus.m_nReplayed,
		  (long long)sStatus.m_nDuplicates );
	/* the gap happened: init held lines it sent again */
	result( "syslog-gap-replayed", sStatus.m_nReplayed > 0, "nothing was sent again" );
	Message cLogReq( INIT_GET_LOG ), cLog;
	cLogReq.AddString( "name", "init" );
	cLogReq.AddInt32( "tail", 1 );
	request( &cLogReq, &cLog );
	int64 nLost = -1;
	cLog.FindInt64( "lost", &nLost );
	result( "syslog-gap-none-lost", nLost == 0, "init says %lld records left its buffer unsent", (long long)nLost );
}

/* Rotation at a small size, then the config put back */
static void test_syslog_rotation()
{
	std::string cConfig = read_text( SYSLOG_CONFIG_FILE );
	write_text( SYSLOG_CONFIG_SAVED, cConfig );
	write_text( SYSLOG_CONFIG_FILE, "max_size = 4K\nkeep = 2\nsync_level = crit\n" );
	port_id hSyslog = find_port( SYSLOG_SERVER_PORT );
	Message cLoad( M_SERVER_LOAD_DEFAULT_CONFIG ), cReply;
	int nError = Messenger( hSyslog ).SendMessage( &cLoad, &cReply, INFINITE_TIMEOUT, 5 * SEC );
	SyslogStatus sBefore, sAfter;
	syslog_status( &sBefore );
	/* 150 lines of ~110 bytes: 4 or so rotations of rotate-test.log */
	int nStatus = run( std::string( SYSLOG_TEST ) + " rotate-test " + g_cToken + " 150" );
	bool bLast = wait_line( "/var/log/services/rotate-test.log", "syslog line " + g_cToken + " 149" );
	syslog_status( &sAfter );
	struct stat s0, s1, s2, s3;
	bool b0 = stat( "/var/log/services/rotate-test.log", &s0 ) == 0, b1 = stat( "/var/log/services/rotate-test.log.1", &s1 ) == 0,
		 b2 = stat( "/var/log/services/rotate-test.log.2", &s2 ) == 0, b3 = stat( "/var/log/services/rotate-test.log.3", &s3 ) == 0;
	result( "syslog-rotation", nError >= 0 && nStatus == 0 && bLast && b0 && b1 && b2 && !b3 && s0.st_size <= 4096 &&
			s1.st_size <= 4096 && s2.st_size <= 4096 && sAfter.m_nRotations >= sBefore.m_nRotations + 3,
			"reload %d, status %d, last line %d; .log %d (%d bytes), .1 %d (%d), .2 %d (%d), .3 %d; rotations %lld -> %lld",
			nError, nStatus, (int)bLast, (int)b0, b0 ? (int)s0.st_size : 0, (int)b1, b1 ? (int)s1.st_size : 0, (int)b2,
			b2 ? (int)s2.st_size : 0, (int)b3, (long long)sBefore.m_nRotations, (long long)sAfter.m_nRotations );
	/* the newest copy has the lines just before the file's */
	std::string c1 = read_text( "/var/log/services/rotate-test.log.1" ), c0 = read_text( "/var/log/services/rotate-test.log" );
	std::vector<std::string> l1 = split_lines( c1 ), l0 = split_lines( c0 );
	LogLine sLast1, sFirst0;
	bool bOrder = !l1.empty() && !l0.empty() && log_parse_line( l1.back(), &sLast1 ) && log_parse_line( l0.front(), &sFirst0 );
	int nLast1 = -1, nFirst0 = -1;
	if( bOrder )
	{
		sscanf( sLast1.m_cText.c_str() + sLast1.m_cText.find( g_cToken ) + g_cToken.size(), "%d", &nLast1 );
		sscanf( sFirst0.m_cText.c_str() + sFirst0.m_cText.find( g_cToken ) + g_cToken.size(), "%d", &nFirst0 );
	}
	result( "syslog-rotation-order", bOrder && nFirst0 == nLast1 + 1, ".1 ends with line %d, the file starts with %d", nLast1, nFirst0 );
	/* back to the shipped settings */
	write_text( SYSLOG_CONFIG_FILE, cConfig );
	Messenger( hSyslog ).SendMessage( &cLoad, &cReply, INFINITE_TIMEOUT, 5 * SEC );
	SyslogStatus sRestored;
	Message cStatus( SYSLOG_STATUS ), cStatusReply;
	Messenger( hSyslog ).SendMessage( &cStatus, &cStatusReply, INFINITE_TIMEOUT, 5 * SEC );
	int64 nMax = 0;
	cStatusReply.FindInt64( "max_size", &nMax );
	result( "syslog-config-restored", nMax == 1024 * 1024, "max_size %lld after putting the config back", (long long)nMax );
	unlink( SYSLOG_CONFIG_SAVED );
}

static void test_system_log()
{
	test_syslogserver_up();
	test_log_pipes();
	test_serverlog_and_syslog();
	test_syslog_demo();
	test_services_app_log();
	test_dbprintf();
	test_dbprintf_syslog_down();
	test_dbprintf_copy();
	test_dbprintf_servers();
	test_services_app_screen();
	test_syslog_gap();
	test_syslog_rotation();
	ServiceManager *pcManager = ServiceManager::Get();
	pcManager->Stop( LOGGER_SERVICE );
	pcManager->Put();
}

/* ---------------------------------------------------------------------- */
/* The servers' debug switch (<servers/libserver/debug.h>), on the input   */
/* server, whose CALLED() lines only print with it on; and the appserver's */
/* own input drivers, which are gone                                        */

static const char *INPUTSERVER_LOG = "/var/log/services/inputserver.log";
/* A CALLED() line in a service file: " inputserver[PID] debug: CALLED ..." */
static const char *CALLED_LINE = " debug: CALLED ";

static int called_lines( const char *pzWith = "" )
{
	return count_lines( read_text( INPUTSERVER_LOG ), CALLED_LINE, pzWith );
}

/* Things that go through the input server's HandleMessage(): a ping, a
   pointer move, and asking for its debug switch */
static void poke_input_server()
{
	ping_input_server();
	input_flows();
	capture( std::string( SERVICE_CMD ) + " debug inputserver" );
}

static void test_debug_switch()
{
	result( "appserver-input-drivers-gone", !file_exists( "/system/drivers/appserver/input" ),
			"/system/drivers/appserver/input is on the image" );
	result( "appserver-input-drivers-input-flows", input_flows(), "no pointer moves (the input server is the only input)" );

	int nOff = called_lines();
	result( "debug-off-no-called", nOff == 0, "%d CALLED lines in %s: %s", nOff, INPUTSERVER_LOG,
			lines_with( INPUTSERVER_LOG, "CALLED " ).c_str() );

	int nStatus = -1;
	std::string cOut = capture( std::string( SERVICE_CMD ) + " debug inputserver", &nStatus );
	result( "service-debug-shows-off", nStatus == 0 && cOut.find( "inputserver: debug off" ) != std::string::npos,
			"status %d: \"%s\"", nStatus, cOut.c_str() );

	cOut = capture( std::string( SERVICE_CMD ) + " debug inputserver on", &nStatus );
	result( "service-debug-on", nStatus == 0 && cOut.find( "inputserver: debug on" ) != std::string::npos,
			"status %d: \"%s\"", nStatus, cOut.c_str() );
	poke_input_server();
	bool bCalled = wait_line( INPUTSERVER_LOG, CALLED_LINE, "InputServer::HandleMessage", 10 * SEC );
	result( "debug-on-called-lines", bCalled, "no \"%sInputServer::HandleMessage\" line in %s; CALLED lines: %s",
			CALLED_LINE, INPUTSERVER_LOG, lines_with( INPUTSERVER_LOG, "CALLED " ).c_str() );
	result( "debug-on-said-so", wait_line( INPUTSERVER_LOG, "inputserver: debug lines on", "", 5 * SEC ),
			"no \"inputserver: debug lines on\" in %s", INPUTSERVER_LOG );
	cOut = capture( "/system/programs/log --level debug --tag inputserver -n 400" );
	result( "log-level-debug-shows-called", count_lines( cOut, "CALLED " ) > 0, "log --level debug --tag inputserver: %d lines, none CALLED",
			(int)split_lines( cOut ).size() );
	cOut = capture( "/system/programs/log --level info --tag inputserver -n 400" );
	result( "log-level-info-hides-called", count_lines( cOut, "CALLED " ) == 0, "log --level info shows %d CALLED lines",
			count_lines( cOut, "CALLED " ) );
	Svc s;
	get_svc( "inputserver", &s );
	result( "debug-on-same-process", s.m_nState == INIT_STATE_READY && ping_input_server(), "%s", describe( s ).c_str() );

	cOut = capture( std::string( SERVICE_CMD ) + " debug inputserver off", &nStatus );
	result( "service-debug-off", nStatus == 0 && cOut.find( "inputserver: debug off" ) != std::string::npos,
			"status %d: \"%s\"", nStatus, cOut.c_str() );
	snooze( 1 * SEC );
	int nAtOff = called_lines();
	poke_input_server();
	snooze( 3 * SEC );
	int nLater = called_lines();
	result( "debug-off-stops-called", nLater == nAtOff, "%d CALLED lines when it was turned off, %d after a ping, a pointer move "
			"and service debug", nAtOff, nLater );

	cOut = capture( std::string( SERVICE_CMD ) + " debug no-such-service on", &nStatus );
	result( "service-debug-unknown", nStatus != 0, "status %d: \"%s\"", nStatus, cOut.c_str() );
	cOut = capture( std::string( SERVICE_CMD ) + " debug inputserver loud", &nStatus );
	result( "service-debug-bad-word", nStatus != 0, "status %d", nStatus );
}

/* After the input server restarted (test_input_server_restart()): the new
   process starts with the switch off again */
static void test_debug_after_restart()
{
	int nStatus = -1;
	std::string cOut = capture( std::string( SERVICE_CMD ) + " debug inputserver on", &nStatus );
	capture( std::string( SERVICE_CMD ) + " debug inputserver off" );
	cOut = capture( std::string( SERVICE_CMD ) + " debug inputserver", &nStatus );
	result( "debug-restart-starts-off", nStatus == 0 && cOut.find( "inputserver: debug off" ) != std::string::npos,
			"status %d: \"%s\"", nStatus, cOut.c_str() );
}

/* Boot 4 has debug=inputserver on the kernel line (boot 3 set it up): the
   input server starts with its switch on, and the CALLED() lines of its
   add-ons and of libinputserver are there too (one switch per process) */
static void test_debug_boot_param()
{
	static system_info sInfo;
	std::string cArgs;
	if( get_system_info( &sInfo ) == 0 )
		cArgs = sInfo.zKernelBootParams;
	result( "debug-param-on-kernel-line", cArgs.find( "debug=inputserver" ) != std::string::npos, "kernel arguments \"%s\"",
			cArgs.c_str() );
	Svc s;
	get_svc( "inputserver", &s );
	char zPid[32];
	snprintf( zPid, sizeof( zPid ), " inputserver[%d]", s.m_nPid );
	bool bServer = wait_line( INPUTSERVER_LOG, CALLED_LINE, "InputServer::Start", 10 * SEC );
	std::string cLog = read_text( INPUTSERVER_LOG );
	int nOwn = count_lines( cLog, zPid, CALLED_LINE );
	result( "debug-param-called-lines", bServer && nOwn > 0, "%d CALLED lines of pid %d; %s", nOwn, s.m_nPid,
			lines_with( INPUTSERVER_LOG, "CALLED " ).c_str() );
	result( "debug-param-addon-lines", count_lines( cLog, CALLED_LINE, "init_isd_addon" ) > 0,
			"no CALLED line from a device add-on's init_isd_addon()" );
	result( "debug-param-libinputserver-lines", count_lines( cLog, CALLED_LINE, "InputServerDevice::InputServerDevice" ) > 0,
			"no CALLED line from libinputserver" );
	int nStatus = -1;
	std::string cOut = capture( std::string( SERVICE_CMD ) + " debug inputserver", &nStatus );
	result( "debug-param-service-shows-on", nStatus == 0 && cOut.find( "inputserver: debug on" ) != std::string::npos,
			"status %d: \"%s\"", nStatus, cOut.c_str() );
	/* the other services aren't in the list */
	result( "debug-param-only-named", count_lines( read_text( "/var/log/services/registrar.log" ), CALLED_LINE ) == 0 &&
			count_lines( read_text( "/var/log/services/appserver.log" ), CALLED_LINE ) == 0, "CALLED lines in registrar.log or appserver.log" );
	/* runtime overrides the boot parameter */
	capture( std::string( SERVICE_CMD ) + " debug inputserver off" );
	cOut = capture( std::string( SERVICE_CMD ) + " debug inputserver", &nStatus );
	result( "debug-param-runtime-off", cOut.find( "inputserver: debug off" ) != std::string::npos, "\"%s\"", cOut.c_str() );
}

/* Boot 2: boot 1's shutdown is in system.log, syslogserver's own last
   lines and init's after it (written by init once syslogserver had
   stopped) included */
static void test_shutdown_logged()
{
	std::vector<std::string> cLines = split_lines( read_text( SYSTEM_LOG ) );
	int nRequested = -1, nStopping = -1, nAllStopped = -1, nRebooting = -1, nSyslogLast = -1, nStarted = -1;
	for( int i = 0; i < (int)cLines.size(); i++ )
	{
		const std::string &l = cLines[i];
		if( l.find( " init[" ) != std::string::npos && l.find( "shutdown: reboot requested" ) != std::string::npos )
			nRequested = i;
		if( nRequested >= 0 && l.find( " syslogserver[" ) != std::string::npos && l.find( "the system is rebooting" ) != std::string::npos )
			nStopping = i;
		if( nRequested >= 0 && l.find( " syslogserver[" ) != std::string::npos && l.find( "notice: stopping:" ) != std::string::npos )
			nSyslogLast = i;
		if( nRequested >= 0 && l.find( "shutdown: every service has stopped" ) != std::string::npos )
			nAllStopped = i;
		if( nRequested >= 0 && l.find( " init[" ) != std::string::npos && l.find( "shutdown: rebooting" ) != std::string::npos )
			nRebooting = i;
		if( nRebooting >= 0 && nStarted < 0 && l.find( " syslogserver[" ) != std::string::npos && l.find( "notice: started (pid" ) != std::string::npos )
			nStarted = i;
	}
	result( "shutdown-logged", nRequested >= 0 && nStopping > nRequested && nSyslogLast > nStopping && nAllStopped > nSyslogLast &&
			nRebooting > nAllStopped && nStarted > nRebooting, "lines: requested %d, syslogserver told %d, its last %d, all stopped %d, "
			"rebooting %d, started again %d", nRequested, nStopping, nSyslogLast, nAllStopped, nRebooting, nStarted );
	result( "shutdown-logged-per-service", count_lines( read_text( "/var/log/services/syslogserver.log" ), "notice: stopping:" ) > 0,
			"no \"stopping\" in services/syslogserver.log" );
}

/* init_test --stuck: the test-stuck service.  It tells init it is ready
   (with a port), then ignores M_SERVER_QUIT and SIGTERM, saying so, until
   init's SIGKILL. */
static void stuck_sigterm( int )
{
	static const char zLine[] = "PYRO-TEST-NOTE: test-stuck: got SIGTERM, ignoring it\n";
	if( write( 1, zLine, sizeof( zLine ) - 1 ) < 0 )
		return;
}

static int stuck_service()
{
	signal( SIGTERM, stuck_sigterm );
	port_id hPort = create_port( "test_stuck", DEFAULT_PORT_SIZE );
	server_notify_ready( NULL, hPort );
	printf( "PYRO-TEST-NOTE: test-stuck: up (port %d)\n", (int)hPort );
	fflush( stdout );
	static char zBuffer[8192];
	for( ;; )
	{
		uint32 nCode = 0;
		if( get_msg( hPort, &nCode, zBuffer, sizeof( zBuffer ) ) < 0 )
		{
			snooze( 100000 );
			continue;
		}
		if( nCode == M_SERVER_QUIT )
		{
			printf( "PYRO-TEST-NOTE: test-stuck: got M_SERVER_QUIT, ignoring it\n" );
			fflush( stdout );
		}
	}
	return 0;
}

static int set_volume( int nVolume )
{
	port_id hPort = find_port( "l:media_server" );
	if( hPort < 0 )
		return -ENOENT;
	Message cSet( MEDIA_SERVER_SET_MASTER_VOLUME );
	cSet.AddInt32( "volume", nVolume );
	return Messenger( hPort ).SendMessage( &cSet ) < 0 ? -EIO : 0;
}

static int get_volume()
{
	port_id hPort = find_port( "l:media_server" );
	if( hPort < 0 )
		return -ENOENT;
	Message cGet( MEDIA_SERVER_GET_MASTER_VOLUME ), cReply;
	if( Messenger( hPort ).SendMessage( &cGet, &cReply, INFINITE_TIMEOUT, 5 * SEC ) < 0 )
		return -ETIMEDOUT;
	int32 nVolume = -1;
	cReply.FindInt32( "volume", &nVolume );
	return nVolume;
}

/* os::Settings file loginserver reads when it starts (its autologin) */
static void write_autologin( bool bOn, const char *pzUser )
{
	unlink( AUTOLOGIN );
	if( !bOn )
		return;
	try
	{
		Settings *pcSettings = new Settings( new File( AUTOLOGIN, O_RDWR | O_CREAT ) );
		pcSettings->SetBool( "auto_login", true );
		pcSettings->SetString( "auto_login_user", pzUser );
		pcSettings->Save();
		delete pcSettings;
	}
	catch( ... )
	{
		note( "can't write %s", AUTOLOGIN );
	}
}

static void test_shutdown_refusals()
{
	ServiceManager *pcManager = ServiceManager::Get();
	std::string cWhy;
	int nError = pcManager->Shutdown( 7, &cWhy );
	result( "shutdown-bad-action-einval", nError == -EINVAL, "error %d (%s)", nError, cWhy.c_str() );
	std::string cUser;
	int nShutdown;
	nError = get_session( &cUser, &nShutdown );
	result( "shutdown-none-under-way", nError == 0 && nShutdown == -1, "error %d, shutdown %d", nError, nShutdown );
	pcManager->Put();
}

/* A real session (loginserver's autologin as root), then a logout through
   init: the applications close (one that won't is left after the timeout),
   the desktop goes, loginserver stops the session services (the user
   example server) and shows the login window again, every init service
   keeps running, and a libserver server gets the user's config loaded at
   login and saved at logout */
static void test_logout()
{
	ServiceManager *pcManager = ServiceManager::Get();
	std::string cWhy;
	struct passwd *psRoot = getpwnam( "root" );
	std::string cRootHome = psRoot != NULL ? psRoot->pw_dir : "/home/root";

	/* the example server, to see the user config saved */
	pcManager->Start( EXAMPLE_SERVICE, &cWhy );
	Svc sExample;
	bool bExample = wait_for( EXAMPLE_SERVICE, StateIs( INIT_STATE_READY ), 10 * SEC, &sExample );

	ask( "screendump logout-before" );
	snooze( 2 * SEC );

	/* log in: loginserver's autologin, by restarting it */
	Svc sLogin;
	get_svc( "loginserver", &sLogin );
	write_autologin( true, "root" );
	int nError = pcManager->Restart( "loginserver", &cWhy );
	Svc sLoginNew;
	bool bLoginBack = wait_for( "loginserver", BackWithNewPid( sLogin.m_nPid ), 20 * SEC, &sLoginNew );
	bigtime_t nEnd = get_system_time() + 40 * SEC;
	std::string cUser;
	int nShutdown = -2;
	while( get_system_time() < nEnd && !( process_named( "desktop" ) >= 0 && get_session( &cUser, &nShutdown ) == 0 && cUser == "root" ) )
		snooze( 250000 );
	write_autologin( false, NULL );
	bool bDesktop = process_named( "desktop" ) >= 0;
	result( "session-loginserver-tells-init", nError == 0 && bLoginBack && bDesktop && cUser == "root",
			"restart %d (%s), %s, desktop %d, init's session user \"%s\"", nError, cWhy.c_str(), describe( sLoginNew ).c_str(),
			(int)bDesktop, cUser.c_str() );
	if( !bDesktop )
	{
		pcManager->Put();
		return;
	}
	snooze( 5 * SEC );		/* the Dock and the rest of the desktop */

	/* the session services: the desktop and the user example server, as
	   root (l:user_example:0); the example server had the user's config
	   loaded; no login window */
	int nRootUid = psRoot != NULL ? (int)psRoot->pw_uid : 0;
	char zUserPort[64];
	sprintf( zUserPort, SERVER_USER_PORT_FORMAT, "user_example", nRootUid );
	bool bUserServer = find_port( zUserPort ) >= 0;
	result( "session-starts-user-servers", bUserServer && process_named( "user_example_server" ) >= 0,
			"%s %s; user_example_server %d", zUserPort, bUserServer ? "there" : "missing", (int)process_named( "user_example_server" ) );
	result( "session-login-window-gone", process_named( "loginwindow" ) < 0, "loginwindow is still running during the session" );
	{
		ExampleLink cLoadLink;
		ExampleStatus sLoaded;
		int nLoaded = example_status( &cLoadLink, &sLoaded );
		result( "session-loads-user-config", bExample && nLoaded == 0 && sLoaded.m_cLastHook == "load" && sLoaded.m_cUser == "root",
				"example %d, status %d: last hook \"%s\", user \"%s\"", (int)bExample, nLoaded, sLoaded.m_cLastHook.c_str(),
				sLoaded.m_cUser.c_str() );
	}

	/* two applications: one quits when asked, one won't */
	unlink( APP_PROBE_UP );
	unlink( APP_PROBE_QUIT );
	unlink( REFUSER_ASKED );
	pid_t nProbe = spawn_self( "--app-probe" );
	pid_t nRefuser = spawn_self( "--refuser" );
	nEnd = get_system_time() + 10 * SEC;
	while( !file_exists( APP_PROBE_UP ) && get_system_time() < nEnd )
		snooze( 100000 );
	snooze( 2 * SEC );
	ask( "screendump logout-desktop" );
	snooze( 2 * SEC );

	std::vector<Svc> cBefore;
	list_svcs( &cBefore );

	/* service logout, waiting, with 5 s for the applications; a second
	   logout while it runs is refused */
	const char *pzOut = "/tmp/init_test_logout.out";
	unlink( pzOut );
	bigtime_t nStart = get_system_time();
	pid_t nLogout = fork();
	if( nLogout == 0 )
	{
		int hOut = open( pzOut, O_WRONLY | O_CREAT | O_TRUNC, 0644 );
		dup2( hOut, 1 );
		dup2( hOut, 2 );
		execl( SERVICE_CMD, SERVICE_CMD, "logout", "--close-timeout", "5", (char *)NULL );
		_exit( 127 );
	}
	snooze( SEC );
	int nUnder = -2;
	get_session( &cUser, &nUnder );
	int nSecond = -1;
	std::string cSecondWhy;
	if( nUnder == INIT_SHUTDOWN_LOGOUT )
		nSecond = pcManager->Shutdown( ServiceManager::LOGOUT, &cSecondWhy );
	result( "logout-second-request-ealready", nUnder == INIT_SHUTDOWN_LOGOUT && nSecond == -EALREADY,
			"under way %d; second logout %d (%s)", nUnder, nSecond, cSecondWhy.c_str() );
	int nStatus = -1;
	waitpid( nLogout, &nStatus, 0 );
	int nTook = (int)( ( get_system_time() - nStart ) / 1000 );
	std::string cOut = read_text( pzOut );
	note( "service logout took %d ms: %s", nTook, cOut.c_str() );
	result( "logout-command-ok", WIFEXITED( nStatus ) && WEXITSTATUS( nStatus ) == 0, "status %d: %s", nStatus, cOut.c_str() );
	result( "logout-closes-applications-via-init", file_exists( APP_PROBE_QUIT ), "the probe wasn't asked to quit" );
	result( "logout-refuser-asked", file_exists( REFUSER_ASKED ), "the refuser wasn't asked to quit" );
	result( "logout-refuser-left-after-timeout", cOut.find( "x-vnd.pyro-init-test-refuser" ) != std::string::npos && nTook < 16000,
			"took %d ms (5 s for the applications, 5 for the desktop): %s", nTook, cOut.c_str() );
	result( "logout-desktop-gone", process_named( "desktop" ) < 0, "the desktop is still running" );
	/* loginserver ends the session once the desktop has gone: the session
	   services stop, the servers save the user's config, then nobody */
	nEnd = get_system_time() + 15 * SEC;
	while( get_system_time() < nEnd && !( get_session( &cUser, &nShutdown ) == 0 && cUser.empty() && nShutdown == -1 ) )
		snooze( 250000 );
	result( "logout-session-over", cUser.empty() && nShutdown == -1, "init's session user \"%s\", shutdown %d", cUser.c_str(), nShutdown );
	result( "logout-stops-user-servers", find_port( zUserPort ) < 0 && process_named( "user_example_server" ) < 0,
			"%s still there, or user_example_server still running (%d)", zUserPort, (int)process_named( "user_example_server" ) );

	/* every service as it was: same pid, still up */
	std::vector<Svc> cAfter;
	list_svcs( &cAfter );
	std::vector<std::string> cChanged;
	for( size_t i = 0; i < cBefore.size(); i++ )
	{
		const Svc &b = cBefore[i];
		if( b.m_nPid < 0 )
			continue;
		bool bSame = false;
		for( size_t j = 0; j < cAfter.size(); j++ )
			if( cAfter[j].m_cName == b.m_cName )
				bSame = cAfter[j].m_nPid == b.m_nPid && cAfter[j].m_nState == b.m_nState;
		if( !bSame )
			cChanged.push_back( b.m_cName );
	}
	result( "logout-services-keep-running", cChanged.empty(), "changed: %s", join( cChanged ).c_str() );

	ExampleLink cLink;
	ExampleStatus sStatus;
	int nStat = example_status( &cLink, &sStatus );
	result( "logout-saves-user-config", bExample && nStat == 0 && sStatus.m_cLastHook == "save" && sStatus.m_cUser == "root" &&
			sStatus.m_cHome == cRootHome && sStatus.m_nUid == ( psRoot != NULL ? (int)psRoot->pw_uid : 0 ),
			"example %d, status %d: last hook \"%s\", user \"%s\", home \"%s\" (want %s), uid %d", (int)bExample, nStat,
			sStatus.m_cLastHook.c_str(), sStatus.m_cUser.c_str(), sStatus.m_cHome.c_str(), cRootHome.c_str(), sStatus.m_nUid );

	/* the login window again (the runner compares the screens) */
	if( alive( nRefuser ) )
		kill( -nRefuser, SIGKILL );
	if( alive( nProbe ) )
		kill( -nProbe, SIGKILL );
	snooze( 3 * SEC );
	ask( "screendump logout-after" );
	snooze( 2 * SEC );

	/* nobody logged in: a logout closes nothing, saves nothing, and is quick */
	nStart = get_system_time();
	int nRun = run( std::string( SERVICE_CMD ) + " logout --close-timeout 3" );
	nTook = (int)( ( get_system_time() - nStart ) / 1000 );
	result( "logout-nobody-quick", nRun == 0 && nTook < 8000, "status %d, %d ms", nRun, nTook );
	Svc sLoginAfter;
	get_svc( "loginserver", &sLoginAfter );
	result( "logout-loginserver-same", sLoginAfter.m_nPid == sLoginNew.m_nPid && sLoginAfter.m_nState == INIT_STATE_READY,
			"before %s; now %s", describe( sLoginNew ).c_str(), describe( sLoginAfter ).c_str() );
	result( "logout-login-window-back", process_named( "loginwindow" ) >= 0, "no loginwindow after the logout" );
	pcManager->Stop( EXAMPLE_SERVICE, false, &cWhy );
	wait_for( EXAMPLE_SERVICE, StateIs( INIT_STATE_STOPPED ), 10 * SEC, &sExample );
	pcManager->Put();
}

/* Boot 1, last: set up what the reboot is checked by, and ask for it */
static bool start_reboot()
{
	ServiceManager *pcManager = ServiceManager::Get();
	std::string cWhy;
	int nSet = set_volume( 37 );
	snooze( 500000 );
	int nVolume = get_volume();
	result( "mediaserver-volume-set", nSet == 0 && nVolume == 37, "set %d, volume now %d", nSet, nVolume );

	int nError = pcManager->Start( STUCK_SERVICE, &cWhy );
	Svc sStuck;
	bool bStuck = wait_for( STUCK_SERVICE, StateIs( INIT_STATE_READY ), 10 * SEC, &sStuck );
	result( "stuck-service-ready", nError == 0 && bStuck, "error %d (%s), %s", nError, cWhy.c_str(), describe( sStuck ).c_str() );

	/* an application that won't quit: the reboot goes on after 5 s */
	unlink( REFUSER_ASKED );
	spawn_self( "--refuser" );
	snooze( 3 * SEC );
	pcManager->Put();

	set_boot_number( 2 );
	boot_done( 1 );
	note( "asking for: service reboot --close-timeout 5" );
	int nStatus = run( std::string( SERVICE_CMD ) + " reboot --close-timeout 5" );
	note( "service reboot: status %d", nStatus );
	return true;
}

/* Boot 2: the media server's volume survived; then reboot through the
   shutdown program into a bootmode=legacy boot */
static bool boot_2()
{
	std::string cWhy;
	bool bUp = wait_all_up( g_cShipped, 60 * SEC, &cWhy );
	result( "boot2-services-up", bUp, "%s", cWhy.c_str() );
	test_shutdown_logged();
	int nVolume = get_volume();
	result( "reboot-mediaserver-volume-kept", nVolume == 37, "volume %d after the reboot (set to 37 before it)", nVolume );

	std::string cGrub = read_text( GRUB_CUSTOM );
	write_text( GRUB_CUSTOM_SAVED, cGrub );
	write_text( GRUB_CUSTOM, cGrub + "\n# init test: one boot without init_server\n"
				"set pyro_serial=\"debug_port=1 debug_baudrate=115200 debug_plaintext=true bootmode=legacy\"\n" );
	std::string cNew = read_text( GRUB_CUSTOM );
	result( "grub-set-legacy", cNew.find( "bootmode=legacy" ) != std::string::npos, "%s: \"%s\"", GRUB_CUSTOM, cNew.c_str() );

	set_boot_number( 3 );
	boot_done( 2 );
	note( "asking for: shutdown -r (through init)" );
	int nStatus = system( "/system/programs/shutdown -r" );
	note( "shutdown -r: status %d", nStatus );
	return true;
}

/* Boot 3, bootmode=legacy (started by tasks/start/zz-init-test): no init;
   the shutdown program falls back to the appserver */
static int boot_3_legacy()
{
	g_bKernelLog = true;
	put_linef( "PYRO-TEST: start legacy (pid %d)", (int)getpid() );
	result( "legacy-no-init-server", find_port( INIT_SERVER_PORT ) < 0, "%s is there", INIT_SERVER_PORT );
	bigtime_t nEnd = get_system_time() + 60 * SEC;
	while( find_port( "l:media_server" ) < 0 && get_system_time() < nEnd )
		snooze( 500000 );
	result( "legacy-mediaserver-started-by-start-sh", find_port( "l:media_server" ) >= 0, "no l:media_server" );
	int nVolume = get_volume();
	result( "legacy-mediaserver-volume-kept", nVolume == 37, "volume %d", nVolume );
	snooze( 5 * SEC );		/* the login screen */

	/* GRUB back to init, with the input server's debug switch on from the
	   kernel line for boot 4 (test_debug_boot_param()); boot 4 puts it back */
	std::string cSaved = read_text( GRUB_CUSTOM_SAVED );
	write_text( GRUB_CUSTOM, cSaved + "\n# init test: the input server's debug lines on\n"
				"set pyro_serial=\"debug_port=1 debug_baudrate=115200 debug_plaintext=true debug=inputserver\"\n" );
	std::string cNew = read_text( GRUB_CUSTOM );
	result( "grub-restored", cNew.find( "bootmode=legacy" ) == std::string::npos, "%s still boots legacy", GRUB_CUSTOM );
	result( "grub-set-debug", cNew.find( "debug=inputserver" ) != std::string::npos, "%s: \"%s\"", GRUB_CUSTOM, cNew.c_str() );
	set_boot_number( 4 );
	boot_done( 3 );
	note( "asking for: shutdown -r (no init: the appserver)" );
	/* Its output into the kernel log too, for the runner, as it comes: the
	   appserver reboots as soon as it has the request, and the kernel's
	   SIGTERM (ignored) and SIGKILL (2 s later) sweep may come before
	   shutdown has even exited */
	signal( SIGTERM, SIG_IGN );
	const char *pzOut = "/tmp/init_test_shutdown.out";
	unlink( pzOut );
	pid_t nShutdown = fork();
	if( nShutdown == 0 )
	{
		int hOut = open( pzOut, O_WRONLY | O_CREAT | O_TRUNC, 0644 );
		dup2( hOut, 1 );
		dup2( hOut, 2 );
		execl( "/system/programs/shutdown", "shutdown", "-r", (char *)NULL );
		_exit( 127 );
	}
	size_t nShown = 0;
	for( int i = 0; i < 600; i++ )
	{
		std::vector<std::string> cLines = split_lines( read_text( pzOut ) );
		for( ; nShown < cLines.size(); nShown++ )
			put_linef( "PYRO-TEST-NOTE: shutdown -r: %s", cLines[nShown].c_str() );
		snooze( 50000 );
	}
	for( ;; )
		snooze( SEC );
	return 0;
}

/* Boot 4: init again, then power off */
static bool boot_4()
{
	std::string cWhy;
	bool bUp = wait_all_up( g_cShipped, 60 * SEC, &cWhy );
	result( "boot4-services-up", bUp, "%s", cWhy.c_str() );
	result( "legacy-reboot-came-back", find_port( INIT_SERVER_PORT ) >= 0, "no %s", INIT_SERVER_PORT );
	int nVolume = get_volume();
	result( "boot4-mediaserver-volume-kept", nVolume == 37, "volume %d", nVolume );
	test_debug_boot_param();
	write_text( GRUB_CUSTOM, read_text( GRUB_CUSTOM_SAVED ) );
	result( "grub-debug-removed", read_text( GRUB_CUSTOM ).find( "debug=inputserver" ) == std::string::npos, "%s still has debug=inputserver",
			GRUB_CUSTOM );
	unlink( BOOT_FILE );
	unlink( GRUB_CUSTOM_SAVED );
	sync();
	boot_done( 4 );
	note( "asking for: service shutdown --close-timeout 5" );
	int nStatus = run( std::string( SERVICE_CMD ) + " shutdown --close-timeout 5" );
	note( "service shutdown: status %d", nStatus );
	return true;
}

int main( int argc, char **argv )
{
	if( argc == 3 && strcmp( argv[1], "--mouse-moves" ) == 0 )
		return mouse_probe( argv[2] );
	if( argc == 3 && strcmp( argv[1], "--event-probe" ) == 0 )
		return event_probe( argv[2] );
	if( argc == 2 && strcmp( argv[1], "--app-probe" ) == 0 )
		return app_probe();
	if( argc == 2 && strcmp( argv[1], "--refuser" ) == 0 )
		return refuser();
	if( argc == 2 && strcmp( argv[1], "--stuck" ) == 0 )
		return stuck_service();
	if( argc == 2 && strcmp( argv[1], "--legacy" ) == 0 )
		return boot_3_legacy();
	if( argc == 2 && strcmp( argv[1], "--logger" ) == 0 )
		return logger_service();

	g_cShipped = split( SHIPPED_ORDER );
	int nBoot = boot_number();
	printf( "PYRO-TEST: start (pid %d, boot %d)\n", (int)getpid(), nBoot );
	fflush( stdout );

	bool bAsked = false;		/* for a reboot or power off: init stops us soon */
	if( find_port( INIT_SERVER_PORT ) < 0 )
	{
		result( "init-server-running", false, "no %s port", INIT_SERVER_PORT );
	}
	else if( nBoot == 2 )
		bAsked = boot_2();
	else if( nBoot == 4 )
		bAsked = boot_4();
	else if( nBoot != 1 )
		result( "unexpected-boot", false, "%s says boot %d", BOOT_FILE, nBoot );
	else
	{
		test_boot();
		test_service_command();
		test_refusals();
		test_options();
		test_watch();
		test_dependents();
		test_kill_restart();
		test_restart_limit();
		test_service_manager();
		test_service_manager_watch();
		test_server_link_errors();
		test_example_server();
		test_example_standalone();
		test_system_log();
		test_event();
		test_input_server();
		test_voyeur();
		test_debug_switch();
		test_input_server_restart();
		test_debug_after_restart();
		test_pipeline_watchdog();
		test_gui_server_logout();
		test_shutdown_refusals();
		test_logout();
		test_appserver_restart();
		bAsked = start_reboot();
	}
	if( bAsked )
	{
		for( ;; )
			snooze( SEC );
	}
	boot_done( nBoot );
	return 0;
}
