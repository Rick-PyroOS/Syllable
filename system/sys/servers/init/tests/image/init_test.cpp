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
 *  The tests change things (they stop, kill and restart services) and run
 *  in an order that leaves the system up between them: the appserver
 *  restart is last.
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
#include <util/message.h>
#include <util/messenger.h>
#include <util/looper.h>
#include <util/locker.h>
#include <util/application.h>
#include <gui/window.h>
#include <gui/view.h>
#include <servers/libserver/protocol.h>
#include <servers/libserver/server.h>

using namespace os;

static const bigtime_t SEC = 1000000;
static const char *SERVICE_CMD = "/system/programs/service";
static const char *SELF = "/system/tests/init_test";

/* The services that ship in /system/config/services, in their start order */
static const char *SHIPPED_ORDER = "appserver inputserver registrar mediaserver dlogin startup";

static int g_nPassed = 0, g_nFailed = 0, g_nSkipped = 0;

static void out( const char *pzPrefix, const char *pzFormat, va_list hArgs )
{
	char zLine[1024];
	vsnprintf( zLine, sizeof( zLine ), pzFormat, hArgs );
	printf( "%s%s\n", pzPrefix, zLine );
	fflush( stdout );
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
		printf( "PYRO-TEST: %s pass\n", pzName );
		g_nPassed++;
	}
	else
	{
		printf( "PYRO-TEST: %s fail (%s)\n", pzName, zWhy[0] ? zWhy : "no detail" );
		g_nFailed++;
	}
	fflush( stdout );
	return bPass;
}

/* A test that can't be decided here (says why); counted apart */
static void skip( const char *pzName, const char *pzWhy )
{
	printf( "PYRO-TEST: %s skip (%s)\n", pzName, pzWhy );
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
	bool bAppBack = wait_for( "appserver", BackWithNewPid( sApp.m_nPid ), 30 * SEC, &sNew );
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
	pcWatcher->PostMessage( M_QUIT );
}

int main( int argc, char **argv )
{
	if( argc == 3 && strcmp( argv[1], "--mouse-moves" ) == 0 )
		return mouse_probe( argv[2] );

	g_cShipped = split( SHIPPED_ORDER );
	printf( "PYRO-TEST: start (pid %d)\n", (int)getpid() );
	fflush( stdout );

	if( find_port( INIT_SERVER_PORT ) < 0 )
	{
		result( "init-server-running", false, "no %s port", INIT_SERVER_PORT );
	}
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
		test_input_server();
		test_voyeur();
		test_input_server_restart();
		test_pipeline_watchdog();
		test_appserver_restart();
	}
	printf( "PYRO-TEST: done %d passed %d failed %d skipped\n", g_nPassed, g_nFailed, g_nSkipped );
	fflush( stdout );
	return 0;
}
