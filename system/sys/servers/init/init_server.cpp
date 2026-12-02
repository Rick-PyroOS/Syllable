/*
 *  init_server: Syllable's init (see init_server.h)
 *
 *  Everything runs on the looper thread.  Children are forked from it, so
 *  it is also their parent and the thread that reaps them: Syllable's
 *  wait4() only sees children of the calling thread.  A 100 ms timer reaps,
 *  checks timeouts and readiness, and starts whatever can start.
 *
 *  Output goes to init's stdout, which the kernel copies to its debug log
 *  (the serial port under sb run).  Lines that start with "PYRO-INIT:" are
 *  for the boot test.  Each is also a log record (tag "init"), and so is
 *  every line the services write on their stdout and stderr pipes, which
 *  init copies to its stdout as well ("tag[pid]: text"): initlog.h.
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <atheos/msgport.h>
#include <atheos/threads.h>
#include <atheos/time.h>
#include <atheos/kernel.h>
#include <atheos/power.h>
#include <util/messenger.h>
#include <appserver/protocol.h>
#include <servers/libserver/protocol.h>
#include <servers/libserver/config.h>
#include <servers/libserver/server.h>
#include <servers/libserver/log.h>
#define __SERVER_DEBUG_NO_KDEBUG
#include <servers/libserver/debug.h>

#include "init_server.h"
#include "initlog.h"
#include "graph.h"
#include "policy.h"
#include "shutdown.h"

using namespace os;

enum { TICK_TIMER = 1 };

/* The os::Event init posts a change to (os::Event::SetToRemote() and
   SetMonitorEnabled() to follow it): the INIT_SERVICE_CHANGED fields */
#define INIT_EVENT_ID		"os/Init/ServiceChanged"
/* What the appserver sends init if a program posts to the event (ignored) */
enum { INIT_EVENT_CALLED = INIT_PRIVATE_FIRST + 1 };
static const bigtime_t TICK = 100000;			/* 100 ms */

/* policy.cpp can't include <servers/libserver/server.h> (the unit tests
   build it on the host), so it has its own copy of the restart status */
typedef char init_exit_restart_matches[ (int)INIT_EXIT_RESTART == (int)SERVER_EXIT_RESTART ? 1 : -1 ];

/* A line on init's stdout, kept as a log record too (InitLog::Own()) */
static void init_log( int nLevel, const char *pzPrefix, const char *pzFormat, ... ) __attribute__ ((format (printf, 3, 4)));
static void init_log( int nLevel, const char *pzPrefix, const char *pzFormat, ... )
{
	va_list hArgs;
	va_start( hArgs, pzFormat );
	InitLog::Get().Own( nLevel, pzPrefix, pzFormat, hArgs );
	va_end( hArgs );
}
#define LOG( ... ) init_log( SYSLOG_INFO, "init_server: ", __VA_ARGS__ )
#define MARK( ... ) init_log( SYSLOG_NOTICE, "PYRO-INIT: ", __VA_ARGS__ )

/* Splits a command line on spaces; "double quotes" keep spaces in one argument */
static std::vector<std::string> split_command( const std::string &cLine )
{
	std::vector<std::string> cArgs;
	std::string cArg;
	bool bQuoted = false, bHave = false;
	for( size_t i = 0; i < cLine.size(); i++ )
	{
		char c = cLine[i];
		if( c == '"' )
		{
			bQuoted = !bQuoted;
			bHave = true;
		}
		else if( ( c == ' ' || c == '\t' ) && !bQuoted )
		{
			if( bHave )
				cArgs.push_back( cArg );
			cArg = "";
			bHave = false;
		}
		else
		{
			cArg += c;
			bHave = true;
		}
	}
	if( bHave )
		cArgs.push_back( cArg );
	return cArgs;
}

InitServer::InitServer( const std::string &cBootMode, const std::string &cAppserverPath )
	: Looper( INIT_SERVER_NAME, NORMAL_PRIORITY, DEFAULT_PORT_SIZE ),
	  m_cBootMode( cBootMode ), m_cAppserverPath( cAppserverPath ), m_hEventPort( -1 ), m_nShutdownAction( -1 ),
	  m_nShutdownPhase( SD_NONE ), m_nCloseCookie( 0 ), m_nShutdownStart( 0 ), m_nPhaseDeadline( 0 ),
	  m_nShutdownDeadline( 0 ), m_pcWaitingLogout( NULL ), m_bEventFullLogged( false )
{
}

InitServer::~InitServer()
{
}

bool InitServer::OkToQuit()
{
	return false;		/* init never quits */
}

/* ---------------------------------------------------------------------- */
/* Service files                                                           */

int InitServer::LoadServices()
{
	std::vector<std::string> cErrors;
	std::vector<Service *> cLoaded = init_load_services( INIT_SERVICE_DIR, INIT_SERVICE_LOCAL_DIR, m_cBootMode,
														 m_cAppserverPath, &cErrors );
	for( size_t i = 0; i < cErrors.size(); i++ )
		LOG( "%s", cErrors[i].c_str() );
	for( size_t i = 0; i < cLoaded.size(); i++ )
	{
		Service *pcService = cLoaded[i];
		pcService->m_bWanted = pcService->m_bEnabled;
		if( pcService->m_cExec.empty() )
			SetState( pcService, INIT_STATE_FAILED, "no exec in the service file" );
		else if( pcService->m_bEnabled )
			SetState( pcService, INIT_STATE_WAITING );
		m_cServices[pcService->m_cName] = pcService;
	}
	/* Everything wants the log server (syslogserver): it starts first and
	   stops last, and nothing fails without it */
	for( ServiceMap::iterator i = m_cServices.begin(); i != m_cServices.end(); ++i )
	{
		if( !i->second->m_bLogServer || !i->second->m_bEnabled )
			continue;
		for( ServiceMap::iterator j = m_cServices.begin(); j != m_cServices.end(); ++j )
			if( !j->second->m_bLogServer && !init_contains( j->second->m_cWants, i->first ) &&
				!init_contains( j->second->m_cRequires, i->first ) )
				j->second->m_cWants.push_back( i->first );
	}
	ComputeOrder();
	return m_cServices.size();
}

/* The start order (init_compute_order()).  Services in a cycle are marked
   failed; the rest still boot. */
void InitServer::ComputeOrder()
{
	std::vector<std::vector<std::string> > cCycles;
	init_compute_order( m_cServices, &m_cOrder, &cCycles );
	for( size_t i = 0; i < cCycles.size(); i++ )
	{
		std::string cCycle = init_join( cCycles[i] );
		LOG( "dependency cycle: %s", cCycle.c_str() );
		for( size_t j = 0; j < cCycles[i].size(); j++ )
		{
			Service *pcService = Find( cCycles[i][j] );
			if( pcService != NULL )
			{
				pcService->m_bWanted = false;
				SetState( pcService, INIT_STATE_FAILED, "dependency cycle: " + cCycle );
			}
		}
	}
	MARK( "order: %s", init_join( m_cOrder ).c_str() );
}

Service *InitServer::Find( const std::string &cName )
{
	std::map<std::string, Service *>::iterator i = m_cServices.find( cName );
	return i == m_cServices.end() ? NULL : i->second;
}

Service *InitServer::FindPid( pid_t nPid )
{
	for( std::map<std::string, Service *>::iterator i = m_cServices.begin(); i != m_cServices.end(); ++i )
		if( i->second->m_nPid == nPid )
			return i->second;
	return NULL;
}

void InitServer::SetState( Service *pcService, int nState, const std::string &cReason )
{
	bool bChanged = pcService->m_nState != nState || pcService->m_cReason != cReason;
	pcService->m_nState = nState;
	pcService->m_cReason = cReason;
	if( bChanged && nState != INIT_STATE_WAITING )
	{
		if( cReason.empty() )
			MARK( "%s %s", pcService->m_cName.c_str(), init_state_name( nState ) );
		else
			MARK( "%s %s (%s)", pcService->m_cName.c_str(), init_state_name( nState ), cReason.c_str() );
	}
}

/* ---------------------------------------------------------------------- */
/* Starting, stopping, exits                                               */

void InitServer::Evaluate()
{
	bigtime_t nNow = get_system_time();
	for( size_t i = 0; i < m_cOrder.size(); i++ )
	{
		Service *pcService = Find( m_cOrder[i] );
		if( pcService == NULL || !pcService->m_bWanted )
			continue;
		if( pcService->m_nState != INIT_STATE_WAITING && pcService->m_nState != INIT_STATE_STOPPED )
			continue;
		if( pcService->m_nState == INIT_STATE_STOPPED )
			SetState( pcService, INIT_STATE_WAITING );
		if( nNow < pcService->m_nNextStart )
			continue;
		/* A oneshot runs once per boot; only a start or restart request
		   runs it again (they clear m_bRan) */
		if( pcService->m_cType == "oneshot" && pcService->m_bRan )
			continue;

		std::string cWhy;
		if( !init_dependencies_ready( m_cServices, pcService, &cWhy ) )
		{
			pcService->m_cReason = cWhy;
			continue;
		}
		Start( pcService );
	}
}

bool InitServer::Start( Service *pcService )
{
	std::vector<std::string> cArgs = split_command( pcService->m_cExec );
	if( cArgs.empty() )
	{
		SetState( pcService, INIT_STATE_FAILED, "empty exec" );
		return false;
	}
	for( size_t i = 0; i < cArgs.size(); i++ )
		if( cArgs[i] == "$BOOTMODE" )
			cArgs[i] = m_cBootMode;

	if( pcService->m_bProfile )
	{
		/* What start.sh's children got: /etc/profile's PATH, DLL_PATH, TEMP
		   and the rest (the old start.sh sourced it before starting them) */
		std::vector<std::string> cShell;
		cShell.push_back( "/bin/sh" );
		cShell.push_back( "-c" );
		cShell.push_back( ". /etc/profile > /dev/null 2>&1; exec \"$0\" \"$@\"" );
		cShell.insert( cShell.end(), cArgs.begin(), cArgs.end() );
		cArgs = cShell;
	}

	std::vector<char *> cArgv;
	for( size_t i = 0; i < cArgs.size(); i++ )
		cArgv.push_back( const_cast<char *>( cArgs[i].c_str() ) );
	cArgv.push_back( NULL );

	/* log = syslog (the default; "inherit" is the same): stdout and stderr
	   to pipes init reads (initlog.h).  none and file:PATH as before. */
	InitLog::Pipes sPipes;
	bool bPipes = pcService->m_cLog != "none" && pcService->m_cLog.compare( 0, 5, "file:" ) != 0 &&
		InitLog::Get().MakePipes( &sPipes );
	std::string cToken = pcService->m_bLogServer ? InitLog::Get().GetToken() : "";

	pid_t nPid = fork();
	if( nPid < 0 )
	{
		if( bPipes )
			InitLog::Get().ClosePipes( &sPipes );
		LOG( "can't fork for %s: %s", pcService->m_cName.c_str(), strerror( errno ) );
		pcService->m_nNextStart = get_system_time() + 1000000;
		return false;
	}
	if( nPid == 0 )
	{
		/* The child.  Only async-signal-safe calls from here on. */
		setenv( INIT_SERVICE_ENV, pcService->m_cName.c_str(), 1 );
		/* and its pid, so the service can tell itself from the programs
		   it starts, which inherit INIT_SERVICE (os::ServerLog).  By hand:
		   snprintf() isn't async-signal-safe. */
		{
			char zPid[16];
			int nLen = 0;
			unsigned nValue = (unsigned)getpid();
			char zRev[16];
			do
			{
				zRev[nLen++] = '0' + nValue % 10;
				nValue /= 10;
			} while( nValue != 0 && nLen < 15 );
			for( int i = 0; i < nLen; i++ )
				zPid[i] = zRev[nLen - 1 - i];
			zPid[nLen] = '\0';
			setenv( INIT_SERVICE_PID_ENV, zPid, 1 );
		}
		setenv( "BOOTMODE", m_cBootMode.c_str(), 1 );
		/* debug_to_kernel = true: libserver's dbprintf() copies its lines
		   to the kernel log (serial port) as well as the service's log */
		if( pcService->m_bDebugToKernel )
			setenv( "INIT_DEBUG_TO_KERNEL", "1", 1 );
		else
			unsetenv( "INIT_DEBUG_TO_KERNEL" );
		/* debug = true: the server's debug switch starts on
		   (<servers/libserver/debug.h>); only this service gets it */
		if( pcService->m_bDebug )
			setenv( SERVER_DEBUG_ENV, "1", 1 );
		else
			unsetenv( SERVER_DEBUG_ENV );
		if( !cToken.empty() )
			setenv( SYSLOG_INIT_TOKEN_ENV, cToken.c_str(), 1 );
		int hNull = open( "/dev/null", O_RDWR );
		if( hNull >= 0 )
			dup2( hNull, 0 );
		if( bPipes )
			InitLog::ChildSide( &sPipes );
		else if( pcService->m_cLog == "none" && hNull >= 0 )
		{
			dup2( hNull, 1 );
			dup2( hNull, 2 );
		}
		else if( pcService->m_cLog.compare( 0, 5, "file:" ) == 0 )
		{
			int hLog = open( pcService->m_cLog.c_str() + 5, O_WRONLY | O_CREAT | O_APPEND, 0644 );
			if( hLog >= 0 )
			{
				dup2( hLog, 1 );
				dup2( hLog, 2 );
				close( hLog );
			}
		}
		if( hNull > 2 )
			close( hNull );
		for( int i = 3; i < 256; i++ )
			close( i );
		/* Its own process group (its pid): a thread of the service can
		   outlive the main thread (Looper quit is exit_thread(), and a
		   signal's default action ends only the thread it hit), and
		   kill( pid ) then finds only the zombie main thread.  kill( -pid )
		   reaches every thread of the service. */
		setpgid( 0, 0 );
		/* init ignores these; the service shouldn't */
		signal( SIGTERM, SIG_DFL );
		signal( SIGINT, SIG_DFL );
		signal( SIGHUP, SIG_DFL );
		chdir( "/" );
		execv( cArgv[0], &cArgv[0] );
		printf( "init_server: can't run %s: %s\n", cArgv[0], strerror( errno ) );
		_exit( 127 );
	}

	if( bPipes )
		InitLog::Get().ParentSide( &sPipes, pcService->m_cName, nPid );
	pcService->m_nPid = nPid;
	pcService->m_hPort = -1;
	pcService->m_cRestart = pcService->m_cRestartSetting;	/* INIT_SET_SERVICE_OPTION's applies from here */
	pcService->m_bKilled = false;
	pcService->m_nStopStage = INIT_STOP_NONE;
	pcService->m_bServerCore = false;
	pcService->m_nOrphanSince = 0;
	pcService->m_bRan = true;
	pcService->m_nStartedAt = get_system_time();
	pcService->m_nDeadline = pcService->m_nStartedAt + (bigtime_t)pcService->m_nReadyTimeout * 1000000;
	SetState( pcService, INIT_STATE_STARTING );
	LOG( "started %s (pid %d): %s", pcService->m_cName.c_str(), (int)nPid, pcService->m_cExec.c_str() );
	if( pcService->m_cReady == "started" )
		MarkReady( pcService, -1 );
	return true;
}

void InitServer::MarkReady( Service *pcService, port_id hPort )
{
	if( pcService->m_nState != INIT_STATE_STARTING )
		return;
	if( hPort >= 0 )
		pcService->m_hPort = hPort;
	SetState( pcService, INIT_STATE_READY );
	if( pcService->m_bDisplayServer )
		RegisterEvent( pcService );
	if( pcService->m_bLogServer && pcService->m_hPort >= 0 )
	{
		LOG( "%s is up (port %d): sending it the log records it hasn't got", pcService->m_cName.c_str(),
			 (int)pcService->m_hPort );
		InitLog::Get().ServerUp( pcService->m_hPort );
	}
	Evaluate();
}

void InitServer::Stop( Service *pcService, const char *pzWhy )
{
	if( pcService->m_nPid < 0 )
	{
		if( pcService->m_nState != INIT_STATE_FAILED )
			SetState( pcService, pcService->m_bWanted ? INIT_STATE_WAITING : INIT_STATE_STOPPED );
		return;
	}
	if( pcService->m_nState == INIT_STATE_STOPPING )
		return;

	StopDependents( pcService, ( pcService->m_cName + " is stopping" ).c_str() );

	LOG( "stopping %s (%s)", pcService->m_cName.c_str(), pzWhy );
	/* Records sent after its M_SERVER_QUIT would be lost: hold them (it gets
	   them when it is back, or init writes them itself at power off) */
	if( pcService->m_bLogServer )
		InitLog::Get().ServerDown();
	/* M_SERVER_QUIT (stop = message), else SIGTERM; then, if it hasn't
	   gone, CheckTimers() escalates (init_stop_escalate()) */
	bool bSent = false;
	if( pcService->m_cStop == "message" && pcService->m_hPort >= 0 )
	{
		Message cQuit( M_SERVER_QUIT );
		bSent = SendNow( pcService->m_hPort, &cQuit );
	}
	if( !bSent )
		kill( pcService->m_nPid, SIGTERM );
	init_stop_begin( pcService, bSent, get_system_time() );
	SetState( pcService, INIT_STATE_STOPPING, pzWhy );
}

/* Stops everything that requires this service (init_dependents_to_stop():
   not a oneshot).  They stay wanted, so they start again once it's back. */
void InitServer::StopDependents( Service *pcService, const char *pzWhy )
{
	std::vector<Service *> cList = init_dependents_to_stop( m_cServices, pcService->m_cName );
	for( size_t i = 0; i < cList.size(); i++ )
		Stop( cList[i], pzWhy );
}

void InitServer::Exited( Service *pcService, int nStatus )
{
	int nExit = WIFEXITED( nStatus ) ? WEXITSTATUS( nStatus ) : ( WIFSIGNALED( nStatus ) ? -WTERMSIG( nStatus ) : -1 );
	bool bWasStopping = pcService->m_nState == INIT_STATE_STOPPING;
	bool bWasReady = pcService->m_nState == INIT_STATE_READY;
	pcService->m_nPid = -1;
	pcService->m_hPort = -1;
	pcService->m_nLastExit = nExit;
	if( nExit >= 0 )
		LOG( "%s exited with status %d", pcService->m_cName.c_str(), nExit );
	else
		LOG( "%s was killed by signal %d", pcService->m_cName.c_str(), -nExit );

	if( pcService->m_bLogServer )
		InitLog::Get().ServerDown();
	if( pcService->m_bDisplayServer )
	{
		/* New os::Applications must wait for the next appserver instead of
		   getting the dead one's port (kernel.c never clears it). */
		set_app_server_port( -1 );
		m_hEventPort = -1;		/* the next appserver has no events: register again when it's ready */
	}
	StopDependents( pcService, ( pcService->m_cName + " exited" ).c_str() );

	ExitDecision sDecision = init_decide_exit( pcService, nExit, bWasStopping, bWasReady, get_system_time() );
	if( sDecision.m_bRestart )
		MARK( "%s restarting in %d ms (restart %d)", pcService->m_cName.c_str(), (int)( sDecision.m_nDelay / 1000 ), pcService->m_nRestarts );
	SetState( pcService, sDecision.m_nState, sDecision.m_cReason );
}

void InitServer::Reap()
{
	for( ;; )
	{
		int nStatus = 0;
		pid_t nPid = waitpid( -1, &nStatus, WNOHANG );
		if( nPid <= 0 )
			break;
		Service *pcService = FindPid( nPid );
		if( pcService != NULL )
			Exited( pcService, nStatus );
	}
}

/* What waitpid() misses.  The kernel delivers a signal to one thread, and a
   signal's default action or a Looper's quit (exit_thread()) ends only the
   thread: the main thread can die and leave the service's other threads
   running.  And a child whose main thread died before the rest is never
   reported by waitpid(), even after the whole process is gone.  So, each
   tick: kill( pid, 0 ) asks for the main thread, kill( -pid, 0 ) for the
   service's process group (Start() gives each its own).
   Returns true when the service was found gone (Exited() was called). */
bool InitServer::CheckGone( Service *pcService, bigtime_t nNow )
{
	pid_t nPid = pcService->m_nPid;
	bool bMain = !( kill( nPid, 0 ) < 0 && errno == ESRCH );
	if( bMain )
	{
		pcService->m_nOrphanSince = 0;
		return false;
	}
	/* A oneshot whose main thread is gone has finished: done (exit 0), now.
	   Its group is left alone: the daemons it started live there. */
	if( pcService->m_cType == "oneshot" )
	{
		LOG( "%s has finished (waitpid didn't report it)", pcService->m_cName.c_str() );
		Exited( pcService, 0 );
		return true;
	}
	bool bGroup = !( kill( -nPid, 0 ) < 0 && errno == ESRCH );
	if( !bGroup )
	{
		/* Gone, and waitpid() didn't say.  Exited() decodes a wait status:
		   SIGKILL for "killed by SIGKILL", 0 for "exit 0". */
		LOG( "%s is gone (waitpid didn't report it)", pcService->m_cName.c_str() );
		int nStatus = SIGKILL;
		if( !pcService->m_bKilled && pcService->m_nState == INIT_STATE_STOPPING )
			nStatus = 0;
		Exited( pcService, nStatus );
		return true;
	}
	/* The main thread died and left threads behind */
	if( pcService->m_nOrphanSince == 0 )
		pcService->m_nOrphanSince = nNow;
	else if( nNow - pcService->m_nOrphanSince >= 1000000 && !pcService->m_bKilled )
	{
		LOG( "%s: the main thread is gone but other threads are left; killing them", pcService->m_cName.c_str() );
		kill( -nPid, SIGKILL );
		pcService->m_bKilled = true;
	}
	return false;
}

void InitServer::CheckTimers()
{
	bigtime_t nNow = get_system_time();
	for( std::map<std::string, Service *>::iterator i = m_cServices.begin(); i != m_cServices.end(); ++i )
	{
		Service *pcService = i->second;
		if( pcService->m_nPid < 0 )
			continue;
		if( CheckGone( pcService, nNow ) )
			continue;
		if( pcService->m_nState == INIT_STATE_STARTING )
		{
			if( pcService->m_cReady.compare( 0, 5, "port:" ) == 0 )
			{
				port_id hPort = find_port( pcService->m_cReady.c_str() + 5 );
				if( hPort >= 0 )
				{
					MarkReady( pcService, hPort );
					continue;
				}
			}
			if( pcService->m_cType != "oneshot" && nNow > pcService->m_nDeadline )
			{
				LOG( "%s didn't get ready in %d s; killing it", pcService->m_cName.c_str(), pcService->m_nReadyTimeout );
				kill( -pcService->m_nPid, SIGKILL );	/* its group: every thread */
				pcService->m_bKilled = true;
				pcService->m_nDeadline = nNow + 5000000;
			}
		}
		else if( pcService->m_nState == INIT_STATE_STOPPING && nNow > pcService->m_nDeadline )
		{
			/* QUIT unanswered: SIGTERM; SIGTERM unanswered: SIGKILL */
			int nWas = pcService->m_nStopStage;
			if( init_stop_escalate( pcService, nNow ) == INIT_STOP_TERM )
			{
				MARK( "%s sigterm (no exit %d s after M_SERVER_QUIT)", pcService->m_cName.c_str(), pcService->m_nStopTimeout );
				kill( pcService->m_nPid, SIGTERM );
			}
			else
			{
				if( nWas != INIT_STOP_KILL )
					MARK( "%s sigkill (still running after SIGTERM)", pcService->m_cName.c_str() );
				kill( -pcService->m_nPid, SIGKILL );	/* its group: every thread */
				pcService->m_bKilled = true;
			}
		}
		else
			init_reset_backoff( pcService, nNow );		/* up for a minute: the backoff starts over */
	}
}

void InitServer::TimerTick( int nID )
{
	if( nID != TICK_TIMER )
		return;
	Reap();
	CheckTimers();
	Evaluate();
	ShutdownTick();
	Flush();
	InitLog::Get().Tick();
}

/* ---------------------------------------------------------------------- */
/* Requests                                                                */

void InitServer::Reply( Message *pcRequest, Message *pcReply, int nError, const std::string &cReason )
{
	if( !pcRequest->IsSourceWaiting() )
		return;
	pcReply->AddInt32( "error", nError );
	if( !cReason.empty() )
		pcReply->AddString( "reason", cReason );
	pcRequest->SendReply( pcReply );
}

void InitServer::HandleRequest( Message *pcMessage )
{
	int nCode = pcMessage->GetCode();
	Message cReply( nCode );

	if( nCode == INIT_LIST_SERVICES || nCode == INIT_GET_ORDER )
	{
		for( size_t i = 0; i < m_cOrder.size(); i++ )
		{
			Service *pcService = Find( m_cOrder[i] );
			if( pcService == NULL )
				continue;
			if( nCode == INIT_LIST_SERVICES )
				AddFields( &cReply, pcService, false );
			else
				cReply.AddString( "name", pcService->m_cName );
		}
		Reply( pcMessage, &cReply, 0 );
		return;
	}
	if( nCode == INIT_WATCH || nCode == INIT_UNWATCH )
	{
		HandleWatch( pcMessage );
		return;
	}

	std::string cName;
	if( pcMessage->FindString( "name", &cName ) != 0 )
	{
		Reply( pcMessage, &cReply, -EINVAL, "no \"name\"" );
		return;
	}
	Service *pcService = Find( cName );
	if( pcService == NULL )
	{
		Reply( pcMessage, &cReply, -ENOENT, "no service called " + cName );
		return;
	}

	switch( nCode )
	{
		case INIT_GET_SERVICE:
			AddFields( &cReply, pcService, true );
			Reply( pcMessage, &cReply, 0 );
			break;

		case INIT_SET_SERVICE_OPTION:
			SetOption( pcMessage, pcService );
			break;

		case INIT_START_SERVICE:
		{
			std::string cWhy;
			int nError = init_check_start( pcService, &cWhy );
			if( m_nShutdownAction > INIT_SHUTDOWN_LOGOUT )
			{
				nError = -EBUSY;
				cWhy = "the system is shutting down";
			}
			if( nError < 0 )
			{
				Reply( pcMessage, &cReply, nError, cWhy );
				break;
			}
			init_reset_for_start( pcService );
			if( pcService->m_nState != INIT_STATE_STOPPING )
				SetState( pcService, INIT_STATE_WAITING );
			LOG( "start %s requested", cName.c_str() );
			Evaluate();
			Reply( pcMessage, &cReply, 0 );
			break;
		}

		case INIT_STOP_SERVICE:
		{
			bool bWithDependents = false;
			pcMessage->FindBool( "with_dependents", &bWithDependents );
			std::vector<std::string> cNames;
			std::string cWhy;
			int nError = init_check_stop( m_cServices, pcService, bWithDependents, &cNames, &cWhy );
			if( nError == -EPERM )
				LOG( "refused to stop %s (control = system)", cName.c_str() );
			if( nError == -EBUSY )
				cReply.AddString( "dependents", init_join( cNames ) );
			if( nError < 0 )
			{
				Reply( pcMessage, &cReply, nError, cWhy );
				break;
			}
			LOG( "stop %s requested", cName.c_str() );
			pcService->m_bWanted = false;
			Stop( pcService, "requested" );
			Reply( pcMessage, &cReply, 0 );
			break;
		}

		case INIT_RESTART_SERVICE:
			if( m_nShutdownAction > INIT_SHUTDOWN_LOGOUT )
			{
				Reply( pcMessage, &cReply, -EBUSY, "the system is shutting down" );
				break;
			}
			LOG( "restart %s requested", cName.c_str() );
			init_reset_for_start( pcService );
			if( pcService->m_nPid >= 0 )
				Stop( pcService, "restart requested" );
			else
			{
				SetState( pcService, INIT_STATE_WAITING );
				Evaluate();
			}
			Reply( pcMessage, &cReply, 0 );
			break;

		default:
			Reply( pcMessage, &cReply, -EINVAL, "unknown request" );
			break;
	}
}

void InitServer::HandleMessage( Message *pcMessage )
{
	int nCode = pcMessage->GetCode();
	if( nCode == M_SERVER_READY )
	{
		std::string cName;
		int32 hPort = -1, nPid = -1;
		bool bCore = false;
		pcMessage->FindString( "name", &cName );
		pcMessage->FindInt32( "port", &hPort );
		pcMessage->FindInt32( "pid", &nPid );
		pcMessage->FindBool( "server_core", &bCore );
		Service *pcService = Find( cName );
		if( pcService == NULL || ( nPid >= 0 && pcService->m_nPid != nPid ) )
		{
			LOG( "ignoring ready from \"%s\" (pid %d)", cName.c_str(), (int)nPid );
			return;
		}
		pcService->m_bServerCore = bCore;
		MarkReady( pcService, hPort );
		Flush();
		return;
	}
	if( nCode == M_SERVER_PING )
	{
		server_handle_control( pcMessage );
		return;
	}
	if( nCode == INIT_EVENT_CALLED )
		return;			/* someone posted to os/Init/ServiceChanged: only init does */
	if( nCode == M_SYSTEM_SHUTDOWN )
	{
		HandleShutdown( pcMessage );
		Flush();
		return;
	}
	if( nCode == INIT_SET_SESSION || nCode == INIT_GET_SESSION )
	{
		HandleSession( pcMessage );
		return;
	}
	if( nCode == SYSLOG_ACK )
	{
		int64 nSeq = 0;
		if( pcMessage->FindInt64( "seq", &nSeq ) == 0 )
			InitLog::Get().Acked( nSeq );
		return;
	}
	if( nCode == INIT_GET_LOG )
	{
		HandleGetLog( pcMessage );
		return;
	}
	if( nCode == DR_CLOSE_WINDOWS )
	{
		SessionClosed( pcMessage );		/* the appserver's reply */
		Flush();
		return;
	}
	if( nCode >= INIT_LIST_SERVICES && nCode < INIT_PRIVATE_FIRST && nCode != INIT_SERVICE_CHANGED )
	{
		HandleRequest( pcMessage );
		Flush();		/* tell the watchers what the request changed */
		return;
	}
	Looper::HandleMessage( pcMessage );
}

/* INIT_GET_LOG: the records init keeps (initlog.h) of one service (or
   tag: "init" is init's own), or of every one ("name" "") */
void InitServer::HandleGetLog( Message *pcMessage )
{
	Message cReply( INIT_GET_LOG );
	std::string cName;
	int64 nAfter = 0;
	int32 nTail = 0, nMax = 0;
	pcMessage->FindString( "name", &cName );
	pcMessage->FindInt64( "after", &nAfter );
	pcMessage->FindInt32( "tail", &nTail );
	pcMessage->FindInt32( "max_bytes", &nMax );
	Service *pcService = cName.empty() ? NULL : Find( cName );
	if( !cName.empty() && pcService == NULL && !InitLog::Get().HasTag( cName ) )
	{
		Reply( pcMessage, &cReply, -ENOENT, "no service called " + cName );
		return;
	}
	if( pcService != NULL )
		cReply.AddString( "log", pcService->m_cLog );
	InitLog::Get().FillReply( &cReply, cName, nAfter, nTail, nMax );
	Reply( pcMessage, &cReply, 0 );
}

/* ---------------------------------------------------------------------- */
/* Watchers and service options                                            */

void InitServer::AddFields( Message *pcMsg, Service *pcService, bool bFull )
{
	pcMsg->AddString( "name", pcService->m_cName );
	pcMsg->AddInt32( "state", pcService->m_nState );
	pcMsg->AddString( "reason", pcService->m_cReason );
	pcMsg->AddInt32( "pid", pcService->m_nPid );
	pcMsg->AddInt32( "restarts", pcService->m_nRestarts );
	pcMsg->AddInt32( "last_exit", pcService->m_nLastExit );
	pcMsg->AddString( "description", pcService->m_cDescription );
	pcMsg->AddString( "type", pcService->m_cType );
	pcMsg->AddString( "control", pcService->m_cControl );
	pcMsg->AddString( "restart", pcService->m_cRestartSetting );
	pcMsg->AddString( "log", pcService->m_cLog );
	pcMsg->AddString( "requires", init_join( pcService->m_cRequires ) );
	pcMsg->AddString( "wants", init_join( pcService->m_cWants ) );
	pcMsg->AddBool( "enabled", pcService->m_bEnabled );
	pcMsg->AddBool( "wanted", pcService->m_bWanted );
	pcMsg->AddBool( "override", pcService->m_bOverride );
	if( bFull )
	{
		pcMsg->AddInt32( "port", pcService->m_hPort );
		pcMsg->AddString( "exec", pcService->m_cExec );
		pcMsg->AddString( "file", pcService->m_cPath );
		pcMsg->AddString( "override_file", std::string( INIT_SERVICE_LOCAL_DIR ) + "/" + pcService->m_cName );
	}
}

/* Everything a watcher is told about, as one string to compare */
std::string InitServer::Key( Service *pcService )
{
	char zNumbers[64];
	sprintf( zNumbers, "%d %d %d %d %d%d%d ", pcService->m_nState, (int)pcService->m_nPid, pcService->m_nRestarts,
			 pcService->m_nLastExit, pcService->m_bEnabled, pcService->m_bWanted, pcService->m_bOverride );
	return zNumbers + pcService->m_cRestartSetting + " " + pcService->m_cReason;
}

/* Sends without blocking init (send_msg() waits while a port is full, and
   Messenger's time-outs aren't implemented): a full port is reported, not
   waited on.  Changes are batched per tick, so a client that reads its port
   rarely finds it full. */
int InitServer::Send( const Watcher &sWatcher, Message *pcMsg )
{
	if( sWatcher.m_hPort >= 0 )
	{
		port_info sInfo;
		if( get_port_info( sWatcher.m_hPort, &sInfo ) < 0 )
			return GONE;
		if( sInfo.pi_cur_count >= sInfo.pi_max_count )
			return PORT_FULL;
	}
	return sWatcher.m_cTarget.SendMessage( pcMsg ) >= 0 ? SENT : GONE;
}

/* Every service, as it is now */
void InitServer::Snapshot( Message *pcMsg )
{
	pcMsg->AddBool( "snapshot", true );
	for( size_t i = 0; i < m_cOrder.size(); i++ )
	{
		Service *pcService = Find( m_cOrder[i] );
		if( pcService != NULL )
			AddFields( pcMsg, pcService, false );
	}
}

/* Tells the watchers what changed since the last Flush().  A watcher whose
   port was full missed something: it gets a snapshot as soon as there's room.
   One that stays full for 30 s has stopped reading and is dropped, and so is
   one whose port is gone. */
void InitServer::Flush()
{
	Message cChanged( INIT_SERVICE_CHANGED );
	int nChanged = 0;
	for( size_t i = 0; i < m_cOrder.size(); i++ )
	{
		Service *pcService = Find( m_cOrder[i] );
		if( pcService == NULL )
			continue;
		std::string cKey = Key( pcService );
		if( cKey == pcService->m_cSentKey )
			continue;
		pcService->m_cSentKey = cKey;
		AddFields( &cChanged, pcService, false );
		nChanged++;
	}
	if( nChanged > 0 )
		PostEvent( &cChanged );

	bigtime_t nNow = get_system_time();
	Message cSnapshot( INIT_SERVICE_CHANGED );
	bool bHaveSnapshot = false;
	for( size_t i = 0; i < m_cWatchers.size(); )
	{
		Watcher &sWatcher = m_cWatchers[i];
		bool bBehind = sWatcher.m_nBehindSince != 0;
		if( !bBehind && nChanged == 0 )
		{
			i++;
			continue;
		}
		if( bBehind && !bHaveSnapshot )
		{
			Snapshot( &cSnapshot );
			bHaveSnapshot = true;
		}
		int nResult = Send( sWatcher, bBehind ? &cSnapshot : &cChanged );
		if( nResult == SENT )
			sWatcher.m_nBehindSince = 0;
		else if( nResult == PORT_FULL && sWatcher.m_nBehindSince == 0 )
			sWatcher.m_nBehindSince = nNow;
		if( nResult == GONE || ( nResult == PORT_FULL && nNow - sWatcher.m_nBehindSince > 30000000 ) )
		{
			LOG( "dropped a watcher (port %d): %s", (int)sWatcher.m_hPort, nResult == GONE ? "it's gone" : "it stopped reading" );
			m_cWatchers.erase( m_cWatchers.begin() + i );
		}
		else
			i++;
	}
}

/* INIT_WATCH / INIT_UNWATCH.  The watcher is the request's reply handler, or
   with no reply handler, "port" (its default handler). */
void InitServer::HandleWatch( Message *pcMessage )
{
	int nCode = pcMessage->GetCode();
	Message cReply( nCode );
	int32 hPort = -1;
	pcMessage->FindInt32( "port", &hPort );
	Watcher sWatcher;
	if( pcMessage->IsSourceWaiting() )
		sWatcher.m_cTarget = pcMessage->ReturnAddress();
	else if( hPort >= 0 )
		sWatcher.m_cTarget = Messenger( hPort );
	else
	{
		LOG( "watch request with no reply handler and no \"port\"" );
		return;
	}
	sWatcher.m_hPort = hPort;
	sWatcher.m_nBehindSince = 0;

	for( size_t i = 0; i < m_cWatchers.size(); i++ )
	{
		if( m_cWatchers[i].m_cTarget == sWatcher.m_cTarget )
		{
			m_cWatchers.erase( m_cWatchers.begin() + i );
			break;
		}
	}
	Reply( pcMessage, &cReply, 0 );
	if( nCode == INIT_UNWATCH )
		return;

	Message cSnapshot( INIT_SERVICE_CHANGED );
	Snapshot( &cSnapshot );
	int nResult = Send( sWatcher, &cSnapshot );
	if( nResult == GONE )
	{
		LOG( "can't send the snapshot to a new watcher (port %d)", (int)hPort );
		return;
	}
	if( nResult == PORT_FULL )
		sWatcher.m_nBehindSince = get_system_time();		/* the next Flush() tries again */
	m_cWatchers.push_back( sWatcher );
	LOG( "watcher added (port %d), %d now", (int)hPort, (int)m_cWatchers.size() );
}

/* A message to the appserver, without ever waiting on it (as Send() does
   for watchers): false when its port is gone or full */
bool InitServer::SendToAppserver( Message *pcMsg )
{
	port_info sInfo;
	if( m_hEventPort < 0 || get_port_info( m_hEventPort, &sInfo ) < 0 )
	{
		m_hEventPort = -1;
		return false;
	}
	if( sInfo.pi_cur_count >= sInfo.pi_max_count )
	{
		if( !m_bEventFullLogged )
			LOG( "the appserver's port is full: not posting %s", INIT_EVENT_ID );
		m_bEventFullLogged = true;
		return false;
	}
	m_bEventFullLogged = false;
	return Messenger( m_hEventPort ).SendMessage( pcMsg ) >= 0;
}

/* The appserver is ready: register os/Init/ServiceChanged with it (what
   os::Event::Register() sends; init is no os::Application, so it can't use
   os::Event itself) */
void InitServer::RegisterEvent( Service *pcAppserver )
{
	m_hEventPort = pcAppserver->m_hPort >= 0 ? pcAppserver->m_hPort : get_app_server_port();
	Message cReg( EV_REGISTER );
	cReg.AddString( "id", INIT_EVENT_ID );
	cReg.AddInt64( "process", get_process_id( NULL ) );
	cReg.AddString( "description", "init_server: services changed (the fields of INIT_SERVICE_CHANGED)" );
	cReg.AddInt64( "target", GetMsgPort() );
	cReg.AddInt64( "token", GetToken() );
	cReg.AddInt64( "message_code", INIT_EVENT_CALLED );
	port_id hPort = m_hEventPort;
	if( SendToAppserver( &cReg ) )
		LOG( "registered the %s event with the appserver (port %d)", INIT_EVENT_ID, (int)hPort );
	else
	{
		LOG( "can't register the %s event with the appserver (port %d)", INIT_EVENT_ID, (int)hPort );
		m_hEventPort = -1;
	}
}

/* What changed, to the event's monitors (through the appserver).  Nothing
   while the appserver isn't up. */
void InitServer::PostEvent( Message *pcChanged )
{
	if( m_hEventPort < 0 )
		return;
	Message cCall( EV_CALL );
	cCall.AddString( "id", INIT_EVENT_ID );
	cCall.AddInt64( "process", get_process_id( NULL ) );
	cCall.AddMessage( "data", pcChanged );
	cCall.AddInt64( "target", GetMsgPort() );
	SendToAppserver( &cCall );
}

/* INIT_SET_SERVICE_OPTION: "enabled" and "restart", into the override file */
void InitServer::SetOption( Message *pcMessage, Service *pcService )
{
	Message cReply( INIT_SET_SERVICE_OPTION );
	const std::string &cName = pcService->m_cName;
	bool bEnabled = pcService->m_bEnabled;
	bool bHaveEnabled = pcMessage->FindBool( "enabled", &bEnabled ) == 0;
	std::string cRestart;
	bool bHaveRestart = pcMessage->FindString( "restart", &cRestart ) == 0;
	std::string cWhy;
	int nError = init_check_option( pcService, bHaveEnabled, bHaveRestart, cRestart, &cWhy );
	if( nError == -EPERM )
		LOG( "refused to change %s's options (control = system)", cName.c_str() );
	if( nError < 0 )
	{
		Reply( pcMessage, &cReply, nError, cWhy );
		return;
	}

	std::string cPath = std::string( INIT_SERVICE_LOCAL_DIR ) + "/" + cName;
	mkdir( INIT_SERVICE_LOCAL_DIR, 0755 );
	nError = init_write_override( cPath, bHaveEnabled, bEnabled, bHaveRestart, cRestart, &cWhy );
	if( nError < 0 )
	{
		Reply( pcMessage, &cReply, nError, cWhy );
		return;
	}
	if( !cWhy.empty() )
		LOG( "%s", cWhy.c_str() );

	std::string cNote;
	if( bHaveEnabled )
	{
		pcService->m_bEnabled = bEnabled;
		cNote = std::string( bEnabled ? "enabled" : "disabled" ) + " from the next boot";
	}
	if( bHaveRestart )
	{
		pcService->m_cRestartSetting = cRestart;
		cNote += std::string( cNote.empty() ? "" : "; " ) + "restart = " + cRestart + " from the next start of " + cName;
	}
	pcService->m_bOverride = true;
	LOG( "%s: wrote %s (%s)", cName.c_str(), cPath.c_str(), cNote.c_str() );
	cReply.AddString( "file", cPath );
	cReply.AddString( "note", cNote );
	Reply( pcMessage, &cReply, 0 );
}

/* ---------------------------------------------------------------------- */
/* Logout and shutdown                                                     */
/*
 * M_SYSTEM_SHUTDOWN (protocol.h) runs in phases, one at a time, driven by
 * the tick (ShutdownTick()), so init answers requests throughout:
 *
 *   SD_CLOSING   the session ends: the appserver closes the applications
 *                (DR_CLOSE_WINDOWS with a reply handler: close only, never
 *                power off, reply when done or after the timeout, saying
 *                what was still open).  Servers (APP_SERVER), dlogin, the
 *                registrar and the media server stay.  Then the servers
 *                that take them (M_SERVER_READY's "server_core") get
 *                M_SERVER_SAVE_USER_CONFIG for whoever was logged in
 *                (INIT_SET_SESSION, from dlogin) and M_SYSTEM_SHUTDOWN.
 *                A logout ends here: dlogin shows the login window again
 *                when the desktop has gone, and every service keeps running.
 *   SD_STOPPING  power off and reboot: nothing is restarted any more, and
 *                each service is stopped once nothing running requires or
 *                wants it (init_shutdown_next()): M_SERVER_QUIT or SIGTERM,
 *                then SIGTERM, then SIGKILL to its group (CheckTimers()).
 *   SD_FINAL     sync(), then apm_poweroff() or reboot().
 *
 * The whole of it has a deadline (INIT_SHUTDOWN_DEADLINE, or longer for a
 * longer close_timeout): past it init syncs and powers off or reboots with
 * whatever is still running.  Every step is logged with a PYRO-INIT
 * "shutdown:" line for the tests.
 *
 * Anyone may ask, as anyone could run shutdown before: the kernel doesn't
 * yet say who sent a message (design doc Section 2.12, item 5).
 */

/* The appserver's request port while it is up, else -1 */
port_id InitServer::AppserverPort()
{
	for( ServiceMap::iterator i = m_cServices.begin(); i != m_cServices.end(); ++i )
	{
		Service *pcService = i->second;
		if( pcService->m_bDisplayServer && pcService->m_nState == INIT_STATE_READY && pcService->m_nPid >= 0 )
			return pcService->m_hPort >= 0 ? pcService->m_hPort : get_app_server_port();
	}
	return -1;
}

/* A message that must not block init: false when the port is gone or full */
bool InitServer::SendNow( port_id hPort, Message *pcMsg, Handler *pcReplyHandler )
{
	port_info sInfo;
	if( hPort < 0 || get_port_info( hPort, &sInfo ) < 0 || sInfo.pi_cur_count >= sInfo.pi_max_count )
		return false;
	return Messenger( hPort ).SendMessage( pcMsg, pcReplyHandler ) >= 0;
}

void InitServer::HandleSession( Message *pcMessage )
{
	Message cReply( pcMessage->GetCode() );
	if( pcMessage->GetCode() == INIT_GET_SESSION )
	{
		cReply.AddString( "user", m_sSession.m_cUser );
		cReply.AddInt32( "uid", m_sSession.m_nUid );
		cReply.AddInt32( "gid", m_sSession.m_nGid );
		cReply.AddString( "home", m_sSession.m_cHome );
		cReply.AddInt32( "shutdown", m_nShutdownAction );
		Reply( pcMessage, &cReply, 0 );
		return;
	}
	Session sSession;
	int32 nValue;
	pcMessage->FindString( "user", &sSession.m_cUser );
	if( !sSession.m_cUser.empty() )
	{
		if( pcMessage->FindInt32( "uid", &nValue ) == 0 )
			sSession.m_nUid = nValue;
		if( pcMessage->FindInt32( "gid", &nValue ) == 0 )
			sSession.m_nGid = nValue;
		pcMessage->FindString( "home", &sSession.m_cHome );
	}
	if( sSession.m_cUser.empty() )
		MARK( "session: nobody logged in" );
	else
		MARK( "session: %s (uid %d, home %s)", sSession.m_cUser.c_str(), sSession.m_nUid, sSession.m_cHome.c_str() );
	m_sSession = sSession;
	Reply( pcMessage, &cReply, 0 );
}

void InitServer::HandleShutdown( Message *pcMessage )
{
	Message cReply( M_SYSTEM_SHUTDOWN );
	int32 nAction = -1, nTimeout = 0;
	bool bWait = false;
	pcMessage->FindInt32( "action", &nAction );
	pcMessage->FindInt32( "close_timeout", &nTimeout );
	pcMessage->FindBool( "wait", &bWait );
	std::string cWhy;
	int nError = init_check_shutdown( nAction, m_nShutdownAction, &cWhy );
	if( nError < 0 )
	{
		MARK( "shutdown: refused a request (action %d): %s", (int)nAction, cWhy.c_str() );
		Reply( pcMessage, &cReply, nError, cWhy );
		return;
	}

	bigtime_t nNow = get_system_time();
	int nClose = init_close_timeout( nTimeout );
	m_nShutdownAction = nAction;
	m_nShutdownStart = nNow;
	m_sShutdownSession = m_sSession;
	MARK( "shutdown: %s requested (%s)", init_shutdown_name( nAction ),
		  m_sSession.m_cUser.empty() ? "nobody logged in" : ( "user " + m_sSession.m_cUser ).c_str() );
	if( nAction == INIT_SHUTDOWN_LOGOUT && bWait && pcMessage->IsSourceWaiting() )
		m_pcWaitingLogout = DetachCurrentMessage();		/* SessionEnded() replies */
	else
		Reply( pcMessage, &cReply, 0 );

	if( nAction != INIT_SHUTDOWN_LOGOUT )
	{
		int nDeadline = INIT_SHUTDOWN_DEADLINE;
		if( nDeadline < nClose + 30 )
			nDeadline = nClose + 30;
		m_nShutdownDeadline = nNow + (bigtime_t)nDeadline * 1000000;
		/* Nothing starts or restarts from here on */
		for( ServiceMap::iterator i = m_cServices.begin(); i != m_cServices.end(); ++i )
		{
			Service *pcService = i->second;
			pcService->m_bWanted = false;
			if( pcService->m_nPid < 0 && pcService->m_nState == INIT_STATE_WAITING )
				SetState( pcService, INIT_STATE_STOPPED, "shutdown" );
		}
	}

	/* The session: the appserver closes the applications and says when */
	port_id hAppserver = AppserverPort();
	if( hAppserver >= 0 )
	{
		Message cClose( DR_CLOSE_WINDOWS );
		cClose.AddInt32( "action", 0 );		/* close only: init does the rest */
		cClose.AddInt64( "timeout", (bigtime_t)nClose * 1000000 );
		cClose.AddInt32( "cookie", ++m_nCloseCookie );
		if( SendNow( hAppserver, &cClose, this ) )
		{
			m_nShutdownPhase = SD_CLOSING;
			m_nPhaseDeadline = nNow + (bigtime_t)( nClose + 5 ) * 1000000;
			MARK( "shutdown: closing applications (%d s)", nClose );
			return;
		}
		MARK( "shutdown: can't ask the appserver to close the applications" );
	}
	else
		MARK( "shutdown: the appserver isn't up: no applications to close" );
	std::vector<std::string> cNone;
	SessionEnded( cNone );
}

/* The appserver's reply to DR_CLOSE_WINDOWS: "still_open" (strings) */
void InitServer::SessionClosed( Message *pcReply )
{
	int32 nCookie = -1;
	pcReply->FindInt32( "cookie", &nCookie );
	if( m_nShutdownPhase != SD_CLOSING || nCookie != m_nCloseCookie )
	{
		LOG( "ignoring a late reply from the appserver (cookie %d)", (int)nCookie );
		return;
	}
	std::vector<std::string> cOpen;
	std::string cName;
	for( int i = 0; pcReply->FindString( "still_open", &cName, i ) == 0; i++ )
		cOpen.push_back( cName );
	if( cOpen.empty() )
		MARK( "shutdown: applications closed" );
	else
		MARK( "shutdown: still open after the timeout: %s", init_join( cOpen ).c_str() );
	SessionEnded( cOpen );
}

/* The session has ended (or the appserver didn't say): save the user's
   config, then a logout is over and a shutdown stops the services */
void InitServer::SessionEnded( const std::vector<std::string> &cStillOpen )
{
	NotifyServers();
	if( m_nShutdownAction != INIT_SHUTDOWN_LOGOUT )
	{
		m_nShutdownPhase = SD_STOPPING;
		MARK( "shutdown: stopping services" );
		StopForShutdown( get_system_time() );
		return;
	}
	MARK( "shutdown: logout done in %d ms", (int)( ( get_system_time() - m_nShutdownStart ) / 1000 ) );
	if( m_pcWaitingLogout != NULL )
	{
		Message cReply( M_SYSTEM_SHUTDOWN );
		for( size_t i = 0; i < cStillOpen.size(); i++ )
			cReply.AddString( "still_open", cStillOpen[i] );
		Reply( m_pcWaitingLogout, &cReply, 0 );
		delete m_pcWaitingLogout;
		m_pcWaitingLogout = NULL;
	}
	m_nShutdownAction = -1;
	m_nShutdownPhase = SD_NONE;
}

/* M_SERVER_SAVE_USER_CONFIG (for whoever was logged in) and the shutdown
   notice to the servers that take them, last started first */
void InitServer::NotifyServers()
{
	const Session &sUser = m_sShutdownSession;
	if( sUser.m_cUser.empty() )
		MARK( "shutdown: nobody logged in: no user config to save" );
	std::vector<Service *> cRunning = init_still_running( m_cServices, m_cOrder );
	for( size_t i = 0; i < cRunning.size(); i++ )
	{
		Service *pcService = cRunning[i];
		if( !pcService->m_bServerCore || pcService->m_hPort < 0 )
			continue;
		if( !sUser.m_cUser.empty() )
		{
			Message cSave( M_SERVER_SAVE_USER_CONFIG );
			cSave.AddInt32( "uid", sUser.m_nUid );
			cSave.AddInt32( "gid", sUser.m_nGid );
			cSave.AddString( "user", sUser.m_cUser );
			cSave.AddString( "home", sUser.m_cHome );
			if( SendNow( pcService->m_hPort, &cSave ) )
				MARK( "shutdown: %s save-user-config %s", pcService->m_cName.c_str(), sUser.m_cUser.c_str() );
			else
				MARK( "shutdown: %s: can't send save-user-config (port full or gone)", pcService->m_cName.c_str() );
		}
		Message cNotice( M_SYSTEM_SHUTDOWN );
		cNotice.AddInt32( "action", m_nShutdownAction );
		SendNow( pcService->m_hPort, &cNotice );
	}
}

/* SD_STOPPING: stop what can stop now; power off when all have gone */
void InitServer::StopForShutdown( bigtime_t nNow )
{
	std::vector<Service *> cNext = init_shutdown_next( m_cServices, m_cOrder );
	for( size_t i = 0; i < cNext.size(); i++ )
		Stop( cNext[i], "shutdown" );
	std::vector<Service *> cLeft = init_still_running( m_cServices, m_cOrder );
	if( cLeft.empty() )
	{
		MARK( "shutdown: every service has stopped (%d ms)", (int)( ( nNow - m_nShutdownStart ) / 1000 ) );
		PowerOff();
	}
	else if( nNow > m_nShutdownDeadline )
	{
		std::vector<std::string> cNames;
		for( size_t i = 0; i < cLeft.size(); i++ )
			cNames.push_back( cLeft[i]->m_cName );
		MARK( "shutdown: deadline passed; still running: %s", init_join( cNames ).c_str() );
		PowerOff();
	}
}

void InitServer::ShutdownTick()
{
	if( m_nShutdownAction < 0 || m_nShutdownPhase == SD_FINAL )
		return;
	bigtime_t nNow = get_system_time();
	if( m_nShutdownAction != INIT_SHUTDOWN_LOGOUT && nNow > m_nShutdownDeadline && m_nShutdownPhase == SD_CLOSING )
	{
		MARK( "shutdown: deadline passed while closing applications" );
		PowerOff();
		return;
	}
	if( m_nShutdownPhase == SD_CLOSING )
	{
		if( nNow > m_nPhaseDeadline )
		{
			MARK( "shutdown: the appserver didn't answer; going on" );
			std::vector<std::string> cNone;
			SessionEnded( cNone );
		}
		return;
	}
	if( m_nShutdownPhase == SD_STOPPING )
		StopForShutdown( nNow );
}

void InitServer::PowerOff()
{
	m_nShutdownPhase = SD_FINAL;
	MARK( "shutdown: sync" );
	MARK( "shutdown: %s", m_nShutdownAction == INIT_SHUTDOWN_REBOOT ? "rebooting" : "powering off" );
	/* syslogserver has stopped (last): what it didn't get, into the files
	   from here, so the whole shutdown is in the log */
	int nWritten = InitLog::Get().WriteUnacked();
	printf( "PYRO-INIT: shutdown: wrote %d log records to %s/system.log after syslogserver stopped\n", nWritten,
			SYSLOG_DIR );
	fflush( stdout );
	sync();
	if( m_nShutdownAction == INIT_SHUTDOWN_REBOOT )
		reboot();
	else
		apm_poweroff();
	MARK( "shutdown: %s failed", init_shutdown_name( m_nShutdownAction ) );
}

/* ---------------------------------------------------------------------- */

/* Falls back to the old boot: /system/programs/init --legacy forks the
   appserver and runs start.sh. */
static void legacy_boot( int argc, char **argv )
{
	std::vector<char *> cArgv;
	cArgv.push_back( const_cast<char *>( "init" ) );
	cArgv.push_back( const_cast<char *>( "--legacy" ) );
	for( int i = 1; i < argc; i++ )
		cArgv.push_back( argv[i] );
	cArgv.push_back( NULL );
	execv( "/system/programs/init", &cArgv[0] );
	printf( "init_server: can't run /system/programs/init --legacy: %s\n", strerror( errno ) );
}

int main( int argc, char **argv )
{
	/* The arguments init got from the kernel: [-p appserver] [bootmode] */
	std::string cAppserver, cBootMode = "normal";
	for( int i = 1; i < argc; i++ )
	{
		if( strcmp( argv[i], "-p" ) == 0 && i + 1 < argc )
			cAppserver = argv[++i];
		else if( argv[i][0] != '-' )
			cBootMode = argv[i];
	}

	signal( SIGTERM, SIG_IGN );
	signal( SIGINT, SIG_IGN );
	signal( SIGHUP, SIG_IGN );
	setenv( "BOOTMODE", cBootMode.c_str(), 1 );

	InitLog::Get().Start();
	MARK( "init_server %d, boot mode %s", (int)getpid(), cBootMode.c_str() );

	InitServer *pcInit = NULL;
	try
	{
		pcInit = new InitServer( cBootMode, cAppserver );
		if( pcInit->LoadServices() == 0 )
		{
			LOG( "no services in %s for boot mode %s; using the old boot", INIT_SERVICE_DIR, cBootMode.c_str() );
			legacy_boot( argc, argv );
			return 1;
		}
		pcInit->SetPublic( true );
		pcInit->AddTimer( pcInit, TICK_TIMER, TICK, false );
	}
	catch( ... )
	{
		LOG( "failed to start; using the old boot" );
		legacy_boot( argc, argv );
		return 1;
	}

	thread_id hThread = pcInit->Run();
	if( hThread < 0 )
	{
		LOG( "can't start the looper thread; using the old boot" );
		legacy_boot( argc, argv );
		return 1;
	}
	wait_for_thread( hThread );

	/* The looper thread never ends on purpose.  If it does, the services it
	   started have lost their parent: keep the process alive so the system
	   doesn't lose init too, and say so. */
	LOG( "the looper thread ended; services are no longer supervised" );
	for( ;; )
		snooze( 10000000 );
	return 0;
}
