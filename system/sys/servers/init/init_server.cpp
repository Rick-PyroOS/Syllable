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
 *  for the boot test.
 */
#include <stdio.h>
#include <stdlib.h>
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
#include <util/messenger.h>
#include <servers/libserver/protocol.h>
#include <servers/libserver/config.h>
#include <servers/libserver/server.h>

#include "init_server.h"

using namespace os;

enum { TICK_TIMER = 1 };
static const bigtime_t TICK = 100000;			/* 100 ms */
static const bigtime_t MAX_DELAY = 30000000;	/* restart backoff cap */

#define LOG( ... ) do { printf( "init_server: " __VA_ARGS__ ); printf( "\n" ); fflush( stdout ); } while( 0 )
#define MARK( ... ) do { printf( "PYRO-INIT: " __VA_ARGS__ ); printf( "\n" ); fflush( stdout ); } while( 0 )

static bool contains( const std::vector<std::string> &cList, const std::string &cItem )
{
	for( size_t i = 0; i < cList.size(); i++ )
		if( cList[i] == cItem )
			return true;
	return false;
}

static std::string join( const std::vector<std::string> &cList )
{
	std::string cResult;
	for( size_t i = 0; i < cList.size(); i++ )
	{
		if( i > 0 )
			cResult += " ";
		cResult += cList[i];
	}
	return cResult;
}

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

Service::Service()
	: m_nReadyTimeout( 15 ), m_nRestartDelay( 1 ), m_nRestartLimit( 5 ), m_nRestartWindow( 60 ),
	  m_nStopTimeout( 5 ), m_bEnabled( true ), m_bDisplayServer( false ), m_bProfile( false ), m_bOverride( false ),
	  m_nState( INIT_STATE_STOPPED ), m_bWanted( false ), m_nPid( -1 ), m_hPort( -1 ),
	  m_nRestarts( 0 ), m_nLastExit( 0 ), m_nStartedAt( 0 ), m_nNextStart( 0 ), m_nDeadline( 0 ),
	  m_nCurrentDelay( 0 ), m_bKilled( false ), m_bRan( false ), m_nOrphanSince( 0 )
{
}

InitServer::InitServer( const std::string &cBootMode, const std::string &cAppserverPath )
	: Looper( INIT_SERVER_NAME, NORMAL_PRIORITY, DEFAULT_PORT_SIZE ),
	  m_cBootMode( cBootMode ), m_cAppserverPath( cAppserverPath )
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

static void read_dir( const char *pzDir, std::vector<std::string> *pcNames )
{
	DIR *pDir = opendir( pzDir );
	if( pDir == NULL )
		return;
	struct dirent *psEntry;
	while( ( psEntry = readdir( pDir ) ) != NULL )
	{
		if( psEntry->d_name[0] == '.' )
			continue;
		std::string cPath = std::string( pzDir ) + "/" + psEntry->d_name;
		struct stat sStat;
		if( stat( cPath.c_str(), &sStat ) == 0 && S_ISREG( sStat.st_mode ) )
			pcNames->push_back( psEntry->d_name );
	}
	closedir( pDir );
}

int InitServer::LoadServices()
{
	std::vector<std::string> cNames;
	read_dir( INIT_SERVICE_DIR, &cNames );
	std::vector<std::string> cLocal;
	read_dir( INIT_SERVICE_LOCAL_DIR, &cLocal );
	for( size_t i = 0; i < cLocal.size(); i++ )
		if( !contains( cNames, cLocal[i] ) )
			cNames.push_back( cLocal[i] );

	for( size_t i = 0; i < cNames.size(); i++ )
	{
		const std::string &cName = cNames[i];
		ServerConfig cConfig;
		std::string cPath = std::string( INIT_SERVICE_DIR ) + "/" + cName;
		std::string cLocalPath = std::string( INIT_SERVICE_LOCAL_DIR ) + "/" + cName;
		bool bShipped = access( cPath.c_str(), R_OK ) == 0, bLocal = access( cLocalPath.c_str(), R_OK ) == 0;
		if( bShipped && cConfig.Load( cPath ) < 0 )
			LOG( "%s line %d: %s", cPath.c_str(), cConfig.GetErrorLine(), cConfig.GetError().c_str() );
		if( bLocal && cConfig.Load( cLocalPath ) < 0 )
			LOG( "%s line %d: %s", cLocalPath.c_str(), cConfig.GetErrorLine(), cConfig.GetError().c_str() );

		std::vector<std::string> cBoot = cConfig.GetList( "boot" );
		if( cBoot.empty() )
			cBoot.push_back( "normal" );
		if( !contains( cBoot, m_cBootMode ) )
			continue;

		Service *pcService = new Service();
		pcService->m_cName = cName;
		pcService->m_cPath = bShipped ? cPath : cLocalPath;
		pcService->m_bOverride = bLocal;
		pcService->m_cDescription = cConfig.GetString( "description" );
		pcService->m_cExec = cConfig.GetString( "exec" );
		pcService->m_cRequires = cConfig.GetList( "requires" );
		pcService->m_cWants = cConfig.GetList( "wants" );
		pcService->m_cType = cConfig.GetString( "type", "simple" );
		pcService->m_cReady = cConfig.GetString( "ready", "message" );
		pcService->m_cRestartSetting = cConfig.GetString( "restart", "on-failure" );
		pcService->m_cRestart = pcService->m_cRestartSetting;
		pcService->m_cStop = cConfig.GetString( "stop", "message" );
		pcService->m_cControl = cConfig.GetString( "control", "admin" );
		pcService->m_cLog = cConfig.GetString( "log", "inherit" );
		pcService->m_nReadyTimeout = cConfig.GetInt( "ready_timeout", 15 );
		pcService->m_nRestartDelay = cConfig.GetInt( "restart_delay", 1 );
		pcService->m_nStopTimeout = cConfig.GetInt( "stop_timeout", 5 );
		pcService->m_bEnabled = cConfig.GetBool( "enabled", true );
		pcService->m_bDisplayServer = cConfig.GetBool( "display_server", false );
		pcService->m_bProfile = cConfig.GetBool( "profile", false );
		std::string cLimit = cConfig.GetString( "restart_limit", "5/60" );
		int nCount = 5, nWindow = 60;
		if( sscanf( cLimit.c_str(), "%d/%d", &nCount, &nWindow ) == 2 )
		{
			pcService->m_nRestartLimit = nCount;
			pcService->m_nRestartWindow = nWindow;
		}
		if( pcService->m_bDisplayServer && !m_cAppserverPath.empty() )
			pcService->m_cExec = m_cAppserverPath;	/* the kernel's appserver= argument */

		pcService->m_bWanted = pcService->m_bEnabled;
		if( pcService->m_cExec.empty() )
			SetState( pcService, INIT_STATE_FAILED, "no exec in the service file" );
		else if( pcService->m_bEnabled )
			SetState( pcService, INIT_STATE_WAITING );
		m_cServices[cName] = pcService;
	}
	ComputeOrder();
	return m_cServices.size();
}

/* Depth-first topological sort over requires and wants.  Services in a
   cycle are marked failed; the rest still boot. */
void InitServer::ComputeOrder()
{
	m_cOrder.clear();
	std::map<std::string, int> cMark;	/* 0 new, 1 visiting, 2 done */

	struct Visitor
	{
		static bool Visit( InitServer *pcInit, std::map<std::string, Service *> &cServices,
						   std::map<std::string, int> &cMark, std::vector<std::string> &cOrder,
						   const std::string &cName, std::vector<std::string> &cPath )
		{
			std::map<std::string, Service *>::iterator i = cServices.find( cName );
			if( i == cServices.end() )
				return true;		/* missing: handled when it's needed */
			int &nMark = cMark[cName];
			if( nMark == 2 )
				return true;
			if( nMark == 1 )
			{
				cPath.push_back( cName );
				return false;
			}
			nMark = 1;
			cPath.push_back( cName );
			std::vector<std::string> cDeps = i->second->m_cRequires;
			cDeps.insert( cDeps.end(), i->second->m_cWants.begin(), i->second->m_cWants.end() );
			for( size_t j = 0; j < cDeps.size(); j++ )
			{
				if( !Visit( pcInit, cServices, cMark, cOrder, cDeps[j], cPath ) )
					return false;
			}
			cPath.pop_back();
			nMark = 2;
			cOrder.push_back( cName );
			return true;
		}
	};

	for( std::map<std::string, Service *>::iterator i = m_cServices.begin(); i != m_cServices.end(); ++i )
	{
		std::vector<std::string> cPath;
		if( !Visitor::Visit( this, m_cServices, cMark, m_cOrder, i->first, cPath ) )
		{
			std::string cCycle = join( cPath );
			LOG( "dependency cycle: %s", cCycle.c_str() );
			for( size_t j = 0; j < cPath.size(); j++ )
			{
				Service *pcService = Find( cPath[j] );
				if( pcService != NULL )
				{
					pcService->m_bWanted = false;
					SetState( pcService, INIT_STATE_FAILED, "dependency cycle: " + cCycle );
				}
				if( cMark[cPath[j]] == 1 )
				{
					cMark[cPath[j]] = 2;
					if( !contains( m_cOrder, cPath[j] ) )
						m_cOrder.push_back( cPath[j] );
				}
			}
		}
	}
	MARK( "order: %s", join( m_cOrder ).c_str() );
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

bool InitServer::DependencyReady( const std::string &cName, std::string *pcWhy, bool bRequired )
{
	Service *pcDep = Find( cName );
	if( pcDep == NULL )
	{
		if( bRequired )
			*pcWhy = "requires " + cName + ", which has no service file";
		return !bRequired;
	}
	switch( pcDep->m_nState )
	{
		case INIT_STATE_READY:
		case INIT_STATE_DONE:
			return true;
		case INIT_STATE_FAILED:
			*pcWhy = cName + " failed";
			return !bRequired;
		case INIT_STATE_STOPPED:
			if( !pcDep->m_bWanted )
			{
				*pcWhy = cName + " is stopped";
				return !bRequired;
			}
			/* fall through */
		default:
			*pcWhy = "waiting for " + cName;
			return false;
	}
}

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
		bool bGo = true;
		for( size_t j = 0; j < pcService->m_cRequires.size() && bGo; j++ )
			bGo = DependencyReady( pcService->m_cRequires[j], &cWhy, true );
		for( size_t j = 0; j < pcService->m_cWants.size() && bGo; j++ )
			bGo = DependencyReady( pcService->m_cWants[j], &cWhy, false );
		if( !bGo )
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

	pid_t nPid = fork();
	if( nPid < 0 )
	{
		LOG( "can't fork for %s: %s", pcService->m_cName.c_str(), strerror( errno ) );
		pcService->m_nNextStart = get_system_time() + 1000000;
		return false;
	}
	if( nPid == 0 )
	{
		/* The child.  Only async-signal-safe calls from here on. */
		setenv( INIT_SERVICE_ENV, pcService->m_cName.c_str(), 1 );
		setenv( "BOOTMODE", m_cBootMode.c_str(), 1 );
		int hNull = open( "/dev/null", O_RDWR );
		if( hNull >= 0 )
			dup2( hNull, 0 );
		if( pcService->m_cLog == "none" && hNull >= 0 )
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

	pcService->m_nPid = nPid;
	pcService->m_hPort = -1;
	pcService->m_cRestart = pcService->m_cRestartSetting;	/* INIT_SET_SERVICE_OPTION's applies from here */
	pcService->m_bKilled = false;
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
	bool bSent = false;
	if( pcService->m_cStop == "message" && pcService->m_hPort >= 0 )
	{
		Message cQuit( M_SERVER_QUIT );
		bSent = Messenger( pcService->m_hPort ).SendMessage( &cQuit ) >= 0;
	}
	if( !bSent )
		kill( pcService->m_nPid, SIGTERM );
	pcService->m_nDeadline = get_system_time() + (bigtime_t)pcService->m_nStopTimeout * 1000000;
	SetState( pcService, INIT_STATE_STOPPING, pzWhy );
}

std::vector<Service *> InitServer::RunningDependents( Service *pcService )
{
	std::vector<Service *> cList;
	for( std::map<std::string, Service *>::iterator i = m_cServices.begin(); i != m_cServices.end(); ++i )
	{
		Service *pcDep = i->second;
		if( pcDep->m_nPid >= 0 && contains( pcDep->m_cRequires, pcService->m_cName ) )
			cList.push_back( pcDep );
	}
	return cList;
}

/* Stops everything that requires this service.  They stay wanted, so they
   start again once it's back.  Not a oneshot: its requires only order its
   start (start.sh needs the appserver up, not kept up), and running it again
   would start its daemons twice. */
void InitServer::StopDependents( Service *pcService, const char *pzWhy )
{
	std::vector<Service *> cList = RunningDependents( pcService );
	for( size_t i = 0; i < cList.size(); i++ )
		if( cList[i]->m_cType != "oneshot" )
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

	if( pcService->m_bDisplayServer )
	{
		/* New os::Applications must wait for the next appserver instead of
		   getting the dead one's port (kernel.c never clears it). */
		set_app_server_port( -1 );
	}
	StopDependents( pcService, ( pcService->m_cName + " exited" ).c_str() );

	if( bWasStopping )
	{
		pcService->m_nNextStart = 0;
		SetState( pcService, pcService->m_bWanted ? INIT_STATE_WAITING : INIT_STATE_STOPPED );
		return;
	}
	if( pcService->m_cType == "oneshot" && nExit == 0 )
	{
		SetState( pcService, INIT_STATE_DONE );
		return;
	}

	bool bRestart = pcService->m_cRestart == "always" || ( pcService->m_cRestart == "on-failure" && nExit != 0 );
	if( !bRestart || !pcService->m_bWanted )
	{
		pcService->m_bWanted = false;
		char zWhy[64];
		sprintf( zWhy, nExit >= 0 ? "exit %d" : "signal %d", nExit >= 0 ? nExit : -nExit );
		SetState( pcService, nExit == 0 ? INIT_STATE_STOPPED : INIT_STATE_FAILED, nExit == 0 ? "" : zWhy );
		return;
	}

	/* Restart limit */
	bigtime_t nNow = get_system_time();
	bigtime_t nWindow = (bigtime_t)pcService->m_nRestartWindow * 1000000;
	std::vector<bigtime_t> cRecent;
	for( size_t i = 0; i < pcService->m_cRestartTimes.size(); i++ )
		if( nNow - pcService->m_cRestartTimes[i] < nWindow )
			cRecent.push_back( pcService->m_cRestartTimes[i] );
	cRecent.push_back( nNow );
	pcService->m_cRestartTimes = cRecent;
	if( (int)cRecent.size() > pcService->m_nRestartLimit )
	{
		pcService->m_bWanted = false;
		char zWhy[96];
		sprintf( zWhy, "restarted %d times in %d s", pcService->m_nRestartLimit, pcService->m_nRestartWindow );
		SetState( pcService, INIT_STATE_FAILED, zWhy );
		return;
	}

	/* Backoff: the first delay, doubling, up to 30 s.  An unexpected signal
	   on a service that was up, or SERVER_EXIT_RESTART, restarts at once. */
	bigtime_t nDelay;
	if( nExit == SERVER_EXIT_RESTART || ( bWasReady && nExit < 0 && pcService->m_nCurrentDelay == 0 ) )
		nDelay = 0;
	else
	{
		if( pcService->m_nCurrentDelay == 0 )
			pcService->m_nCurrentDelay = (bigtime_t)pcService->m_nRestartDelay * 1000000;
		else
			pcService->m_nCurrentDelay *= 2;
		if( pcService->m_nCurrentDelay > MAX_DELAY )
			pcService->m_nCurrentDelay = MAX_DELAY;
		nDelay = pcService->m_nCurrentDelay;
	}
	pcService->m_nRestarts++;
	pcService->m_nNextStart = nNow + nDelay;
	MARK( "%s restarting in %d ms (restart %d)", pcService->m_cName.c_str(), (int)( nDelay / 1000 ), pcService->m_nRestarts );
	SetState( pcService, INIT_STATE_WAITING, "restart delay" );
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
			LOG( "%s didn't stop in %d s; killing it", pcService->m_cName.c_str(), pcService->m_nStopTimeout );
			kill( -pcService->m_nPid, SIGKILL );	/* its group: every thread */
			pcService->m_bKilled = true;
			pcService->m_nDeadline = nNow + 5000000;
		}
		else if( pcService->m_nState == INIT_STATE_READY && pcService->m_nCurrentDelay != 0 &&
				 nNow - pcService->m_nStartedAt > 60000000 )
		{
			pcService->m_nCurrentDelay = 0;		/* up for a minute: the backoff starts over */
		}
	}
}

void InitServer::TimerTick( int nID )
{
	if( nID != TICK_TIMER )
		return;
	Reap();
	CheckTimers();
	Evaluate();
	Flush();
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
			if( pcService->m_nPid >= 0 && pcService->m_nState != INIT_STATE_STOPPING )
			{
				Reply( pcMessage, &cReply, -EALREADY, cName + " is already running" );
				break;
			}
			pcService->m_bWanted = true;
			pcService->m_bRan = false;		/* asked for: a oneshot may run again */
			pcService->m_cRestartTimes.clear();
			pcService->m_nCurrentDelay = 0;
			pcService->m_nNextStart = 0;
			if( pcService->m_nState != INIT_STATE_STOPPING )
				SetState( pcService, INIT_STATE_WAITING );
			LOG( "start %s requested", cName.c_str() );
			Evaluate();
			Reply( pcMessage, &cReply, 0 );
			break;

		case INIT_STOP_SERVICE:
		{
			if( pcService->m_cControl == "system" )
			{
				LOG( "refused to stop %s (control = system)", cName.c_str() );
				Reply( pcMessage, &cReply, -EPERM, cName + " is a system service (control = system): it can be restarted, not stopped" );
				break;
			}
			bool bWithDependents = false;
			pcMessage->FindBool( "with_dependents", &bWithDependents );
			std::vector<Service *> cDeps = RunningDependents( pcService );
			if( !cDeps.empty() && !bWithDependents )
			{
				std::vector<std::string> cNames;
				for( size_t i = 0; i < cDeps.size(); i++ )
					cNames.push_back( cDeps[i]->m_cName );
				cReply.AddString( "dependents", join( cNames ) );
				Reply( pcMessage, &cReply, -EBUSY, "these require " + cName + " and would stop too: " + join( cNames ) );
				break;
			}
			LOG( "stop %s requested", cName.c_str() );
			pcService->m_bWanted = false;
			Stop( pcService, "requested" );
			Reply( pcMessage, &cReply, 0 );
			break;
		}

		case INIT_RESTART_SERVICE:
			LOG( "restart %s requested", cName.c_str() );
			pcService->m_bWanted = true;
			pcService->m_bRan = false;		/* asked for: a oneshot may run again */
			pcService->m_cRestartTimes.clear();
			pcService->m_nCurrentDelay = 0;
			pcService->m_nNextStart = 0;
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
		pcMessage->FindString( "name", &cName );
		pcMessage->FindInt32( "port", &hPort );
		pcMessage->FindInt32( "pid", &nPid );
		Service *pcService = Find( cName );
		if( pcService == NULL || ( nPid >= 0 && pcService->m_nPid != nPid ) )
		{
			LOG( "ignoring ready from \"%s\" (pid %d)", cName.c_str(), (int)nPid );
			return;
		}
		MarkReady( pcService, hPort );
		Flush();
		return;
	}
	if( nCode == M_SERVER_PING )
	{
		server_handle_control( pcMessage );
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
	pcMsg->AddString( "requires", join( pcService->m_cRequires ) );
	pcMsg->AddString( "wants", join( pcService->m_cWants ) );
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

/* INIT_SET_SERVICE_OPTION: "enabled" and "restart", into the override file */
void InitServer::SetOption( Message *pcMessage, Service *pcService )
{
	Message cReply( INIT_SET_SERVICE_OPTION );
	const std::string &cName = pcService->m_cName;
	if( pcService->m_cControl == "system" )
	{
		LOG( "refused to change %s's options (control = system)", cName.c_str() );
		Reply( pcMessage, &cReply, -EPERM, cName + " is a system service (control = system): its options can't be changed here" );
		return;
	}
	bool bEnabled = pcService->m_bEnabled;
	bool bHaveEnabled = pcMessage->FindBool( "enabled", &bEnabled ) == 0;
	std::string cRestart;
	bool bHaveRestart = pcMessage->FindString( "restart", &cRestart ) == 0;
	if( !bHaveEnabled && !bHaveRestart )
	{
		Reply( pcMessage, &cReply, -EINVAL, "no \"enabled\" or \"restart\"" );
		return;
	}
	if( bHaveRestart && cRestart != "always" && cRestart != "on-failure" && cRestart != "never" )
	{
		Reply( pcMessage, &cReply, -EINVAL, "restart must be always, on-failure or never, not \"" + cRestart + "\"" );
		return;
	}

	/* The override file holds only what was changed: the shipped file is
	   read first and this on top of it (LoadServices()) */
	std::string cPath = std::string( INIT_SERVICE_LOCAL_DIR ) + "/" + cName;
	mkdir( INIT_SERVICE_LOCAL_DIR, 0755 );
	ServerConfig cConfig;
	if( access( cPath.c_str(), R_OK ) == 0 && cConfig.Load( cPath ) < 0 )
		LOG( "%s line %d: %s (kept the lines that parsed)", cPath.c_str(), cConfig.GetErrorLine(), cConfig.GetError().c_str() );
	if( bHaveEnabled )
		cConfig.Set( "enabled", bEnabled ? "true" : "false" );
	if( bHaveRestart )
		cConfig.Set( "restart", cRestart );
	if( cConfig.Save( cPath ) < 0 )
	{
		int nError = errno;
		Reply( pcMessage, &cReply, -nError, "can't write " + cPath + ": " + strerror( nError ) );
		return;
	}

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
