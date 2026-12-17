/*
 *  libserver: decisions about one supervised service (see <servers/libserver/servicepolicy.h>)
 */
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <servers/libserver/protocol.h>
#include <servers/libserver/config.h>
#include <servers/libserver/servicegraph.h>
#include <servers/libserver/servicepolicy.h>

using namespace os;

Service::Service()
	: m_nReadyTimeout( 15 ), m_nRestartDelay( 1 ), m_nRestartLimit( 5 ), m_nRestartWindow( 60 ),
	  m_nStopTimeout( 5 ), m_bEnabled( true ), m_bDisplayServer( false ), m_bLogServer( false ), m_bDebugToKernel( false ), m_bDebug( false ), m_bProfile( false ), m_bOverride( false ), m_bEndsSession( false ),
	  m_nState( INIT_STATE_STOPPED ), m_bWanted( false ), m_nPid( -1 ), m_hPort( -1 ),
	  m_nRestarts( 0 ), m_nLastExit( 0 ), m_nStartedAt( 0 ), m_nNextStart( 0 ), m_nDeadline( 0 ),
	  m_nCurrentDelay( 0 ), m_bKilled( false ), m_nStopStage( 0 ), m_bServerCore( false ), m_bRan( false ),
	  m_nOrphanSince( 0 )
{
}

/* ---------------------------------------------------------------------- */
/* Service files                                                           */

static void add_error( std::vector<std::string> *pcErrors, const std::string &cPath, const ServerConfig &cConfig )
{
	if( pcErrors == NULL )
		return;
	char zLine[32];
	snprintf( zLine, sizeof( zLine ), " line %d: ", cConfig.GetErrorLine() );
	pcErrors->push_back( cPath + zLine + cConfig.GetError() );
}

Service *init_load_service( const std::string &cName, const std::string &cPath, const std::string &cLocalPath,
							const std::string &cBootMode, const std::string &cAppserverPath,
							std::vector<std::string> *pcErrors )
{
	ServerConfig cConfig;
	bool bShipped = access( cPath.c_str(), R_OK ) == 0, bLocal = access( cLocalPath.c_str(), R_OK ) == 0;
	if( bShipped && cConfig.Load( cPath ) < 0 )
		add_error( pcErrors, cPath, cConfig );
	if( bLocal && cConfig.Load( cLocalPath ) < 0 )
		add_error( pcErrors, cLocalPath, cConfig );

	std::vector<std::string> cBoot = cConfig.GetList( "boot" );
	if( cBoot.empty() )
		cBoot.push_back( "normal" );
	if( !init_contains( cBoot, cBootMode ) )
		return NULL;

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
	pcService->m_cLog = cConfig.GetString( "log", "syslog" );
	pcService->m_nReadyTimeout = cConfig.GetInt( "ready_timeout", 15 );
	pcService->m_nRestartDelay = cConfig.GetInt( "restart_delay", 1 );
	pcService->m_nStopTimeout = cConfig.GetInt( "stop_timeout", 5 );
	pcService->m_bEnabled = cConfig.GetBool( "enabled", true );
	pcService->m_bDisplayServer = cConfig.GetBool( "display_server", false );
	pcService->m_bLogServer = cConfig.GetBool( "log_server", false );
	pcService->m_bDebugToKernel = cConfig.GetBool( "debug_to_kernel", false );
	pcService->m_bDebug = cConfig.GetBool( "debug", false );
	pcService->m_bProfile = cConfig.GetBool( "profile", false );
	pcService->m_bEndsSession = cConfig.GetBool( "ends_session", false );
	std::string cLimit = cConfig.GetString( "restart_limit", "5/60" );
	int nCount = 5, nWindow = 60;
	if( sscanf( cLimit.c_str(), "%d/%d", &nCount, &nWindow ) == 2 )
	{
		pcService->m_nRestartLimit = nCount;
		pcService->m_nRestartWindow = nWindow;
	}
	if( pcService->m_bDisplayServer && !cAppserverPath.empty() )
		pcService->m_cExec = cAppserverPath;	/* the kernel's appserver= argument */
	return pcService;
}

static void read_dir( const std::string &cDir, std::vector<std::string> *pcNames )
{
	DIR *pDir = opendir( cDir.c_str() );
	if( pDir == NULL )
		return;
	struct dirent *psEntry;
	while( ( psEntry = readdir( pDir ) ) != NULL )
	{
		if( psEntry->d_name[0] == '.' )
			continue;
		std::string cPath = cDir + "/" + psEntry->d_name;
		struct stat sStat;
		if( stat( cPath.c_str(), &sStat ) == 0 && S_ISREG( sStat.st_mode ) )
			pcNames->push_back( psEntry->d_name );
	}
	closedir( pDir );
}

std::vector<Service *> init_load_services( const std::string &cDir, const std::string &cLocalDir,
										   const std::string &cBootMode, const std::string &cAppserverPath,
										   std::vector<std::string> *pcErrors )
{
	std::vector<std::string> cNames;
	read_dir( cDir, &cNames );
	std::vector<std::string> cLocal;
	read_dir( cLocalDir, &cLocal );
	for( size_t i = 0; i < cLocal.size(); i++ )
		if( !init_contains( cNames, cLocal[i] ) )
			cNames.push_back( cLocal[i] );

	std::vector<Service *> cServices;
	for( size_t i = 0; i < cNames.size(); i++ )
	{
		Service *pcService = init_load_service( cNames[i], cDir + "/" + cNames[i], cLocalDir + "/" + cNames[i],
												cBootMode, cAppserverPath, pcErrors );
		if( pcService != NULL )
			cServices.push_back( pcService );
	}
	return cServices;
}

/* ---------------------------------------------------------------------- */
/* Exits                                                                   */

ExitDecision init_decide_exit( Service *pcService, int nExit, bool bWasStopping, bool bWasReady, bigtime_t nNow )
{
	ExitDecision sDecision;
	sDecision.m_bRestart = false;
	sDecision.m_nDelay = 0;

	if( bWasStopping )
	{
		pcService->m_nNextStart = 0;
		sDecision.m_nState = pcService->m_bWanted ? INIT_STATE_WAITING : INIT_STATE_STOPPED;
		return sDecision;
	}
	if( pcService->m_cType == "oneshot" && nExit == 0 )
	{
		sDecision.m_nState = INIT_STATE_DONE;
		return sDecision;
	}

	bool bRestart = pcService->m_cRestart == "always" || ( pcService->m_cRestart == "on-failure" && nExit != 0 );
	if( !bRestart || !pcService->m_bWanted )
	{
		pcService->m_bWanted = false;
		char zWhy[64];
		snprintf( zWhy, sizeof( zWhy ), nExit >= 0 ? "exit %d" : "signal %d", nExit >= 0 ? nExit : -nExit );
		sDecision.m_nState = nExit == 0 ? INIT_STATE_STOPPED : INIT_STATE_FAILED;
		if( nExit != 0 )
			sDecision.m_cReason = zWhy;
		return sDecision;
	}

	/* Restart limit */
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
		snprintf( zWhy, sizeof( zWhy ), "restarted %d times in %d s", pcService->m_nRestartLimit, pcService->m_nRestartWindow );
		sDecision.m_nState = INIT_STATE_FAILED;
		sDecision.m_cReason = zWhy;
		return sDecision;
	}

	/* Backoff: the first delay, doubling, up to the cap.  An unexpected
	   signal on a service that was up, or INIT_EXIT_RESTART, restarts at once. */
	bigtime_t nDelay;
	if( nExit == INIT_EXIT_RESTART || ( bWasReady && nExit < 0 && pcService->m_nCurrentDelay == 0 ) )
		nDelay = 0;
	else
	{
		if( pcService->m_nCurrentDelay == 0 )
			pcService->m_nCurrentDelay = (bigtime_t)pcService->m_nRestartDelay * 1000000;
		else
			pcService->m_nCurrentDelay *= 2;
		if( pcService->m_nCurrentDelay > INIT_MAX_RESTART_DELAY )
			pcService->m_nCurrentDelay = INIT_MAX_RESTART_DELAY;
		nDelay = pcService->m_nCurrentDelay;
	}
	pcService->m_nRestarts++;
	pcService->m_nNextStart = nNow + nDelay;
	sDecision.m_nState = INIT_STATE_WAITING;
	sDecision.m_cReason = "restart delay";
	sDecision.m_bRestart = true;
	sDecision.m_nDelay = nDelay;
	return sDecision;
}

bool init_reset_backoff( Service *pcService, bigtime_t nNow )
{
	if( pcService->m_nState == INIT_STATE_READY && pcService->m_nCurrentDelay != 0 &&
		nNow - pcService->m_nStartedAt > 60000000 )
	{
		pcService->m_nCurrentDelay = 0;
		return true;
	}
	return false;
}

/* ---------------------------------------------------------------------- */
/* Requests                                                                */

int init_check_start( const Service *pcService, std::string *pcReason )
{
	if( pcService->m_nPid >= 0 && pcService->m_nState != INIT_STATE_STOPPING )
	{
		*pcReason = pcService->m_cName + " is already running";
		return -EALREADY;
	}
	return 0;
}

void init_reset_for_start( Service *pcService )
{
	pcService->m_bWanted = true;
	pcService->m_bRan = false;		/* asked for: a oneshot may run again */
	pcService->m_cRestartTimes.clear();
	pcService->m_nCurrentDelay = 0;
	pcService->m_nNextStart = 0;
}

int init_check_stop( const ServiceMap &cServices, const Service *pcService, bool bWithDependents,
					 std::vector<std::string> *pcDependents, std::string *pcReason )
{
	const std::string &cName = pcService->m_cName;
	if( pcService->m_cControl == "system" )
	{
		*pcReason = cName + " is a system service (control = system): it can be restarted, not stopped";
		return -EPERM;
	}
	std::vector<Service *> cDeps = init_running_dependents( cServices, cName );
	if( !cDeps.empty() && !bWithDependents )
	{
		pcDependents->clear();
		for( size_t i = 0; i < cDeps.size(); i++ )
			pcDependents->push_back( cDeps[i]->m_cName );
		*pcReason = "these require " + cName + " and would stop too: " + init_join( *pcDependents );
		return -EBUSY;
	}
	return 0;
}

int init_check_option( const Service *pcService, bool bHaveEnabled, bool bHaveRestart,
					   const std::string &cRestart, std::string *pcReason )
{
	const std::string &cName = pcService->m_cName;
	if( pcService->m_cControl == "system" )
	{
		*pcReason = cName + " is a system service (control = system): its options can't be changed here";
		return -EPERM;
	}
	if( !bHaveEnabled && !bHaveRestart )
	{
		*pcReason = "no \"enabled\" or \"restart\"";
		return -EINVAL;
	}
	if( bHaveRestart && cRestart != "always" && cRestart != "on-failure" && cRestart != "never" )
	{
		*pcReason = "restart must be always, on-failure or never, not \"" + cRestart + "\"";
		return -EINVAL;
	}
	return 0;
}

int init_write_override( const std::string &cPath, bool bHaveEnabled, bool bEnabled, bool bHaveRestart,
						 const std::string &cRestart, std::string *pcReason )
{
	/* The override file holds only what was changed: the shipped file is
	   read first and this on top of it (init_load_service()) */
	ServerConfig cConfig;
	pcReason->clear();
	if( access( cPath.c_str(), R_OK ) == 0 && cConfig.Load( cPath ) < 0 )
	{
		char zLine[32];
		snprintf( zLine, sizeof( zLine ), " line %d: ", cConfig.GetErrorLine() );
		*pcReason = cPath + zLine + cConfig.GetError() + " (kept the lines that parsed)";
	}
	if( bHaveEnabled )
		cConfig.Set( "enabled", bEnabled ? "true" : "false" );
	if( bHaveRestart )
		cConfig.Set( "restart", cRestart );
	if( cConfig.Save( cPath ) < 0 )
	{
		int nError = errno;
		*pcReason = "can't write " + cPath + ": " + strerror( nError );
		return -nError;
	}
	return 0;
}
