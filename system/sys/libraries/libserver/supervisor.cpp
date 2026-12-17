/*
 *  libserver: os::Supervisor (see <servers/libserver/supervisor.h>).  This
 *  is init_server's supervision code, moved here unchanged in what it does
 *  so that loginserver runs the session services the same way.
 *
 *  Everything runs on the supervisor's thread.  Children are forked from it,
 *  so it is also the thread that reaps them: Syllable's wait4() only sees
 *  children of the calling thread.
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <unistd.h>
#include <sys/wait.h>
#include <atheos/msgport.h>
#include <util/message.h>
#include <servers/libserver/protocol.h>
#include <servers/libserver/supervisor.h>
#include <servers/libserver/servicegraph.h>
#include <servers/libserver/servicepolicy.h>
#include <servers/libserver/serviceshutdown.h>
#define __SERVER_DEBUG_NO_KDEBUG
#include <servers/libserver/debug.h>

using namespace os;

std::vector<std::string> os::supervisor_split_command( const std::string &cLine )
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

/* The pid in decimal, in the child: snprintf() isn't async-signal-safe */
static void pid_to_string( unsigned nValue, char *pzOut )
{
	char zRev[16];
	int nLen = 0;
	do
	{
		zRev[nLen++] = '0' + nValue % 10;
		nValue /= 10;
	} while( nValue != 0 && nLen < 15 );
	for( int i = 0; i < nLen; i++ )
		pzOut[i] = zRev[nLen - 1 - i];
	pzOut[nLen] = '\0';
}

Supervisor::Supervisor( const std::string &cPort )
	: m_cPort( cPort ), m_cLocalDir( INIT_SERVICE_LOCAL_DIR )
{
}

Supervisor::~Supervisor()
{
	for( ServiceMap::iterator i = m_cServices.begin(); i != m_cServices.end(); ++i )
		delete i->second;
}

/* ---------------------------------------------------------------------- */
/* Hooks: the defaults                                                     */

void Supervisor::LogLine( int nKind, const std::string &cLine )
{
	printf( "%s%s\n", nKind == LOG_MARK ? "* " : "", cLine.c_str() );
	fflush( stdout );
}

void Supervisor::ExpandArgs( Service *, std::vector<std::string> * )
{
}

bool Supervisor::BeforeFork( Service * )
{
	return true;
}

void Supervisor::ForkFailed( Service * )
{
}

bool Supervisor::ChildOutput( Service * )
{
	return false;
}

void Supervisor::InChild( Service * )
{
}

void Supervisor::AfterFork( Service *, pid_t )
{
}

void Supervisor::ServiceReady( Service * )
{
}

void Supervisor::ServiceStopping( Service * )
{
}

void Supervisor::ServiceExited( Service *, int )
{
}

void Supervisor::ServiceExitDecided( Service *, int )
{
}

void Supervisor::Log( int nKind, const char *pzFormat, ... )
{
	char zLine[1024];
	va_list hArgs;
	va_start( hArgs, pzFormat );
	vsnprintf( zLine, sizeof( zLine ), pzFormat, hArgs );
	va_end( hArgs );
	LogLine( nKind, zLine );
}

/* ---------------------------------------------------------------------- */
/* The services                                                            */

void Supervisor::AddService( Service *pcService )
{
	ServiceMap::iterator i = m_cServices.find( pcService->m_cName );
	if( i != m_cServices.end() )
	{
		if( i->second == pcService )
			return;
		delete i->second;
	}
	m_cServices[pcService->m_cName] = pcService;
}

int Supervisor::DeleteStoppedServices()
{
	int nLeft = 0;
	for( ServiceMap::iterator i = m_cServices.begin(); i != m_cServices.end(); )
	{
		if( i->second->m_nPid >= 0 )
		{
			nLeft++;
			++i;
			continue;
		}
		delete i->second;
		m_cServices.erase( i++ );
	}
	ComputeOrder();
	return nLeft;
}

Service *Supervisor::Find( const std::string &cName )
{
	ServiceMap::iterator i = m_cServices.find( cName );
	return i == m_cServices.end() ? NULL : i->second;
}

Service *Supervisor::FindPid( pid_t nPid )
{
	for( ServiceMap::iterator i = m_cServices.begin(); i != m_cServices.end(); ++i )
		if( i->second->m_nPid == nPid )
			return i->second;
	return NULL;
}

void Supervisor::ComputeOrder()
{
	std::vector<std::vector<std::string> > cCycles;
	init_compute_order( m_cServices, &m_cOrder, &cCycles );
	for( size_t i = 0; i < cCycles.size(); i++ )
	{
		std::string cCycle = init_join( cCycles[i] );
		Log( LOG_INFO, "dependency cycle: %s", cCycle.c_str() );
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
	Log( LOG_MARK, "order: %s", init_join( m_cOrder ).c_str() );
}

std::vector<Service *> Supervisor::GetRunning()
{
	return init_still_running( m_cServices, m_cOrder );
}

void Supervisor::SetState( Service *pcService, int nState, const std::string &cReason )
{
	bool bChanged = pcService->m_nState != nState || pcService->m_cReason != cReason;
	pcService->m_nState = nState;
	pcService->m_cReason = cReason;
	if( bChanged && nState != INIT_STATE_WAITING )
	{
		if( cReason.empty() )
			Log( LOG_MARK, "%s %s", pcService->m_cName.c_str(), init_state_name( nState ) );
		else
			Log( LOG_MARK, "%s %s (%s)", pcService->m_cName.c_str(), init_state_name( nState ), cReason.c_str() );
	}
}

/* ---------------------------------------------------------------------- */
/* Starting, stopping, exits                                               */

void Supervisor::Tick()
{
	Reap();
	CheckTimers();
	Evaluate();
}

void Supervisor::Evaluate()
{
	bigtime_t nNow = Now();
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
		/* A oneshot runs once; only a start or restart request runs it
		   again (they clear m_bRan) */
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

bool Supervisor::Start( Service *pcService )
{
	std::vector<std::string> cArgs = supervisor_split_command( pcService->m_cExec );
	if( cArgs.empty() )
	{
		SetState( pcService, INIT_STATE_FAILED, "empty exec" );
		return false;
	}
	ExpandArgs( pcService, &cArgs );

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

	if( !BeforeFork( pcService ) )
	{
		pcService->m_nNextStart = Now() + 1000000;
		return false;
	}

	pid_t nPid = fork();
	if( nPid < 0 )
	{
		ForkFailed( pcService );
		Log( LOG_INFO, "can't fork for %s: %s", pcService->m_cName.c_str(), strerror( errno ) );
		pcService->m_nNextStart = Now() + 1000000;
		return false;
	}
	if( nPid == 0 )
	{
		/* The child.  Only async-signal-safe calls from here on. */
		setenv( INIT_SERVICE_ENV, pcService->m_cName.c_str(), 1 );
		/* and its pid, so the service can tell itself from the programs
		   it starts, which inherit INIT_SERVICE (os::ServerLog) */
		char zPid[16];
		pid_to_string( (unsigned)getpid(), zPid );
		setenv( INIT_SERVICE_PID_ENV, zPid, 1 );
		/* Where its M_SERVER_READY goes (os::server_ready()) */
		if( m_cPort.empty() )
			unsetenv( INIT_SUPERVISOR_ENV );
		else
			setenv( INIT_SUPERVISOR_ENV, m_cPort.c_str(), 1 );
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
		int hNull = open( "/dev/null", O_RDWR );
		if( hNull >= 0 )
			dup2( hNull, 0 );
		bool bOwnOutput = ChildOutput( pcService );
		if( bOwnOutput )
		{
			/* the supervisor's own (log pipes) */
		}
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
		/* The supervisor ignores these; the service shouldn't */
		signal( SIGTERM, SIG_DFL );
		signal( SIGINT, SIG_DFL );
		signal( SIGHUP, SIG_DFL );
		int nIgnored = chdir( "/" );
		(void)nIgnored;
		InChild( pcService );
		execv( cArgv[0], &cArgv[0] );
		printf( "%s: can't run %s: %s\n", pcService->m_cName.c_str(), cArgv[0], strerror( errno ) );
		fflush( stdout );
		_exit( 127 );
	}

	AfterFork( pcService, nPid );
	pcService->m_nPid = nPid;
	pcService->m_hPort = -1;
	pcService->m_cRestart = pcService->m_cRestartSetting;	/* INIT_SET_SERVICE_OPTION's applies from here */
	pcService->m_bKilled = false;
	pcService->m_nStopStage = INIT_STOP_NONE;
	pcService->m_bServerCore = false;
	pcService->m_nOrphanSince = 0;
	pcService->m_bRan = true;
	pcService->m_nStartedAt = Now();
	pcService->m_nDeadline = pcService->m_nStartedAt + (bigtime_t)pcService->m_nReadyTimeout * 1000000;
	SetState( pcService, INIT_STATE_STARTING );
	Log( LOG_INFO, "started %s (pid %d): %s", pcService->m_cName.c_str(), (int)nPid, pcService->m_cExec.c_str() );
	if( pcService->m_cReady == "started" )
		MarkReady( pcService, -1 );
	return true;
}

void Supervisor::MarkReady( Service *pcService, port_id hPort )
{
	if( pcService->m_nState != INIT_STATE_STARTING )
		return;
	if( hPort >= 0 )
		pcService->m_hPort = hPort;
	SetState( pcService, INIT_STATE_READY );
	ServiceReady( pcService );
	Evaluate();
}

bool Supervisor::HandleReady( const std::string &cName, port_id hPort, pid_t nPid, bool bServerCore )
{
	Service *pcService = Find( cName );
	if( pcService == NULL || ( nPid >= 0 && pcService->m_nPid != nPid ) )
	{
		Log( LOG_INFO, "ignoring ready from \"%s\" (pid %d)", cName.c_str(), (int)nPid );
		return false;
	}
	pcService->m_bServerCore = bServerCore;
	MarkReady( pcService, hPort );
	return true;
}

void Supervisor::Stop( Service *pcService, const char *pzWhy )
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

	Log( LOG_INFO, "stopping %s (%s)", pcService->m_cName.c_str(), pzWhy );
	ServiceStopping( pcService );
	/* M_SERVER_QUIT (stop = message), else SIGTERM; then, if it hasn't
	   gone, CheckTimers() escalates (init_stop_escalate()) */
	bool bSent = false;
	if( pcService->m_cStop == "message" && pcService->m_hPort >= 0 )
		bSent = SendQuit( pcService );
	if( !bSent )
		kill( pcService->m_nPid, SIGTERM );
	init_stop_begin( pcService, bSent, Now() );
	SetState( pcService, INIT_STATE_STOPPING, pzWhy );
}

void Supervisor::StopDependents( Service *pcService, const char *pzWhy )
{
	std::vector<Service *> cList = init_dependents_to_stop( m_cServices, pcService->m_cName );
	for( size_t i = 0; i < cList.size(); i++ )
		Stop( cList[i], pzWhy );
}

void Supervisor::Exited( Service *pcService, int nStatus )
{
	int nExit = WIFEXITED( nStatus ) ? WEXITSTATUS( nStatus ) : ( WIFSIGNALED( nStatus ) ? -WTERMSIG( nStatus ) : -1 );
	bool bWasStopping = pcService->m_nState == INIT_STATE_STOPPING;
	bool bWasReady = pcService->m_nState == INIT_STATE_READY;
	pcService->m_nPid = -1;
	pcService->m_hPort = -1;
	pcService->m_nLastExit = nExit;
	if( nExit >= 0 )
		Log( LOG_INFO, "%s exited with status %d", pcService->m_cName.c_str(), nExit );
	else
		Log( LOG_INFO, "%s was killed by signal %d", pcService->m_cName.c_str(), -nExit );

	ServiceExited( pcService, nExit );
	StopDependents( pcService, ( pcService->m_cName + " exited" ).c_str() );

	ExitDecision sDecision = init_decide_exit( pcService, nExit, bWasStopping, bWasReady, Now() );
	if( sDecision.m_bRestart )
		Log( LOG_MARK, "%s restarting in %d ms (restart %d)", pcService->m_cName.c_str(), (int)( sDecision.m_nDelay / 1000 ),
			 pcService->m_nRestarts );
	SetState( pcService, sDecision.m_nState, sDecision.m_cReason );
	ServiceExitDecided( pcService, nExit );
}

void Supervisor::Reap()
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
bool Supervisor::CheckGone( Service *pcService, bigtime_t nNow )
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
		Log( LOG_INFO, "%s has finished (waitpid didn't report it)", pcService->m_cName.c_str() );
		Exited( pcService, 0 );
		return true;
	}
	bool bGroup = !( kill( -nPid, 0 ) < 0 && errno == ESRCH );
	if( !bGroup )
	{
		/* Gone, and waitpid() didn't say.  Exited() decodes a wait status:
		   SIGKILL for "killed by SIGKILL", 0 for "exit 0". */
		Log( LOG_INFO, "%s is gone (waitpid didn't report it)", pcService->m_cName.c_str() );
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
		Log( LOG_INFO, "%s: the main thread is gone but other threads are left; killing them", pcService->m_cName.c_str() );
		kill( -nPid, SIGKILL );
		pcService->m_bKilled = true;
	}
	return false;
}

void Supervisor::CheckTimers()
{
	bigtime_t nNow = Now();
	for( ServiceMap::iterator i = m_cServices.begin(); i != m_cServices.end(); ++i )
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
				Log( LOG_INFO, "%s didn't get ready in %d s; killing it", pcService->m_cName.c_str(), pcService->m_nReadyTimeout );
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
				Log( LOG_MARK, "%s sigterm (no exit %d s after M_SERVER_QUIT)", pcService->m_cName.c_str(), pcService->m_nStopTimeout );
				kill( pcService->m_nPid, SIGTERM );
			}
			else
			{
				if( nWas != INIT_STOP_KILL )
					Log( LOG_MARK, "%s sigkill (still running after SIGTERM)", pcService->m_cName.c_str() );
				kill( -pcService->m_nPid, SIGKILL );	/* its group: every thread */
				pcService->m_bKilled = true;
			}
		}
		else
			init_reset_backoff( pcService, nNow );		/* up for a minute: the backoff starts over */
	}
}

/* ---------------------------------------------------------------------- */
/* Requests                                                                */

int Supervisor::RequestStart( Service *pcService, std::string *pcReason )
{
	int nError = init_check_start( pcService, pcReason );
	if( nError < 0 )
		return nError;
	init_reset_for_start( pcService );
	if( pcService->m_nState != INIT_STATE_STOPPING )
		SetState( pcService, INIT_STATE_WAITING );
	Log( LOG_INFO, "start %s requested", pcService->m_cName.c_str() );
	Evaluate();
	return 0;
}

int Supervisor::RequestStop( Service *pcService, bool bWithDependents, std::vector<std::string> *pcDependents,
							 std::string *pcReason )
{
	int nError = init_check_stop( m_cServices, pcService, bWithDependents, pcDependents, pcReason );
	if( nError == -EPERM )
		Log( LOG_INFO, "refused to stop %s (control = system)", pcService->m_cName.c_str() );
	if( nError < 0 )
		return nError;
	Log( LOG_INFO, "stop %s requested", pcService->m_cName.c_str() );
	pcService->m_bWanted = false;
	Stop( pcService, "requested" );
	return 0;
}

int Supervisor::RequestRestart( Service *pcService )
{
	Log( LOG_INFO, "restart %s requested", pcService->m_cName.c_str() );
	init_reset_for_start( pcService );
	if( pcService->m_nPid >= 0 )
		Stop( pcService, "restart requested" );
	else
	{
		SetState( pcService, INIT_STATE_WAITING );
		Evaluate();
	}
	return 0;
}

/* ---------------------------------------------------------------------- */
/* Ending                                                                  */

void Supervisor::StopWanting( const char *pzWhy )
{
	for( ServiceMap::iterator i = m_cServices.begin(); i != m_cServices.end(); ++i )
	{
		Service *pcService = i->second;
		pcService->m_bWanted = false;
		if( pcService->m_nPid < 0 && pcService->m_nState == INIT_STATE_WAITING )
			SetState( pcService, INIT_STATE_STOPPED, pzWhy );
	}
}

std::vector<Service *> Supervisor::StopNext( const char *pzWhy )
{
	std::vector<Service *> cNext = init_shutdown_next( m_cServices, m_cOrder );
	for( size_t i = 0; i < cNext.size(); i++ )
		Stop( cNext[i], pzWhy );
	return init_still_running( m_cServices, m_cOrder );
}

/* ---------------------------------------------------------------------- */

void Supervisor::AddFields( Message *pcMsg, Service *pcService, bool bFull )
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
		pcMsg->AddString( "override_file", m_cLocalDir + "/" + pcService->m_cName );
		pcMsg->AddBool( "server_core", pcService->m_bServerCore );
	}
}
