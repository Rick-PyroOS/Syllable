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
static const char *SHIPPED_ORDER = "appserver inputserver registrar mediaserver dlogin startup";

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
		if( cChanges[i] == "dlogin:stopping" || cChanges[i] == "inputserver:stopping" )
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

/* os::Settings file dlogin reads at start (appsettings.cpp) */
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

/* A real session (dlogin's autologin as root), then a logout through init:
   the applications close (one that won't is left after the timeout), the
   desktop goes, dlogin shows the login window again, every service keeps
   running, and a libserver server gets the user's config saved */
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

	/* log in: dlogin's autologin, by restarting it */
	Svc sLogin;
	get_svc( "dlogin", &sLogin );
	write_autologin( true, "root" );
	int nError = pcManager->Restart( "dlogin", &cWhy );
	Svc sLoginNew;
	bool bLoginBack = wait_for( "dlogin", BackWithNewPid( sLogin.m_nPid ), 20 * SEC, &sLoginNew );
	bigtime_t nEnd = get_system_time() + 40 * SEC;
	std::string cUser;
	int nShutdown = -2;
	while( get_system_time() < nEnd && !( process_named( "desktop" ) >= 0 && get_session( &cUser, &nShutdown ) == 0 && cUser == "root" ) )
		snooze( 250000 );
	write_autologin( false, NULL );
	bool bDesktop = process_named( "desktop" ) >= 0;
	result( "session-dlogin-tells-init", nError == 0 && bLoginBack && bDesktop && cUser == "root",
			"restart %d (%s), %s, desktop %d, init's session user \"%s\"", nError, cWhy.c_str(), describe( sLoginNew ).c_str(),
			(int)bDesktop, cUser.c_str() );
	if( !bDesktop )
	{
		pcManager->Put();
		return;
	}
	snooze( 5 * SEC );		/* the Dock and the rest of the desktop */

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
	get_session( &cUser, &nShutdown );
	result( "logout-session-over", cUser.empty() && nShutdown == -1, "init's session user \"%s\", shutdown %d", cUser.c_str(), nShutdown );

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
	get_svc( "dlogin", &sLoginAfter );
	result( "logout-dlogin-same", sLoginAfter.m_nPid == sLoginNew.m_nPid && sLoginAfter.m_nState == INIT_STATE_READY,
			"before %s; now %s", describe( sLoginNew ).c_str(), describe( sLoginAfter ).c_str() );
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

	std::string cSaved = read_text( GRUB_CUSTOM_SAVED );
	if( !cSaved.empty() )
		write_text( GRUB_CUSTOM, cSaved );
	result( "grub-restored", read_text( GRUB_CUSTOM ).find( "bootmode=legacy" ) == std::string::npos, "%s still boots legacy", GRUB_CUSTOM );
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
		test_event();
		test_input_server();
		test_voyeur();
		test_input_server_restart();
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
