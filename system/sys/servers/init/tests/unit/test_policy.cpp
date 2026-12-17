/*
 *  init's decisions (policy.cpp): service files, local overrides, boot
 *  modes, what happens when a service exits, and the requests init refuses
 */
#include <errno.h>
#include <servers/libserver/protocol.h>
#include <servers/libserver/config.h>
#include <servers/libserver/servicegraph.h>
#include <servers/libserver/servicepolicy.h>
#include "test.h"

using namespace os;

static const bigtime_t SEC = 1000000;

static Service *service( const std::string &cRestart, const std::string &cType = "simple" )
{
	Service *pcService = new Service();
	pcService->m_cName = "svc";
	pcService->m_cType = cType;
	pcService->m_cRestart = pcService->m_cRestartSetting = cRestart;
	pcService->m_bWanted = true;
	return pcService;
}

/* ---------------------------------------------------------------------- */
/* Service files                                                           */

TEST( load_service_defaults )
{
	std::string cDir = test::scratch_dir( "load_defaults" );
	test::write_file( cDir + "/svc", "exec = /bin/true\n" );
	Service *s = init_load_service( "svc", cDir + "/svc", cDir + "/local/svc", "normal", "", NULL );
	CHECK( s != NULL );
	if( s == NULL )
		return;
	CHECK_EQ( s->m_cExec, "/bin/true" );
	CHECK_EQ( s->m_cType, "simple" );
	CHECK_EQ( s->m_cReady, "message" );
	CHECK_EQ( s->m_cRestart, "on-failure" );
	CHECK_EQ( s->m_cRestartSetting, "on-failure" );
	CHECK_EQ( s->m_cStop, "message" );
	CHECK_EQ( s->m_cControl, "admin" );
	CHECK_EQ( s->m_cLog, "syslog" );
	CHECK_EQ( s->m_nReadyTimeout, 15 );
	CHECK_EQ( s->m_nRestartDelay, 1 );
	CHECK_EQ( s->m_nRestartLimit, 5 );
	CHECK_EQ( s->m_nRestartWindow, 60 );
	CHECK_EQ( s->m_nStopTimeout, 5 );
	CHECK( s->m_bEnabled );
	CHECK( !s->m_bOverride );
	CHECK( !s->m_bDebugToKernel );		/* dbprintf() lines only in the service's log */
	CHECK( !s->m_bDebug );				/* no SERVER_DEBUG: CALLED() lines off */
	CHECK_EQ( s->m_cPath, cDir + "/svc" );
	/* a new service: not started, not wanted yet (LoadServices() decides) */
	CHECK_EQ( s->m_nState, (int)INIT_STATE_STOPPED );
	CHECK( !s->m_bWanted );
	CHECK_EQ( (int)s->m_nPid, -1 );
	delete s;
}

TEST( load_service_all_keys )
{
	std::string cDir = test::scratch_dir( "load_keys" );
	test::write_file( cDir + "/media",
		"description = Audio\nexec = /system/mediaserver -x\nrequires = appserver, registrar\nwants = dlogin\n"
		"type = oneshot\nready = port:l:media_server\nrestart = always\nstop = signal\ncontrol = system\n"
		"log = file:/var/log/m\nready_timeout = 60\nrestart_delay = 2\nrestart_limit = 3/10\nstop_timeout = 9\n"
		"enabled = no\nprofile = true\ndebug_to_kernel = true\ndebug = true\n" );
	Service *s = init_load_service( "media", cDir + "/media", cDir + "/local/media", "normal", "", NULL );
	CHECK( s != NULL );
	if( s == NULL )
		return;
	CHECK_EQ( s->m_cDescription, "Audio" );
	CHECK_EQ( s->m_cExec, "/system/mediaserver -x" );
	CHECK_EQ( init_join( s->m_cRequires ), "appserver registrar" );
	CHECK_EQ( init_join( s->m_cWants ), "dlogin" );
	CHECK_EQ( s->m_cType, "oneshot" );
	CHECK_EQ( s->m_cReady, "port:l:media_server" );
	CHECK_EQ( s->m_cRestart, "always" );
	CHECK_EQ( s->m_cStop, "signal" );
	CHECK_EQ( s->m_cControl, "system" );
	CHECK_EQ( s->m_cLog, "file:/var/log/m" );
	CHECK_EQ( s->m_nReadyTimeout, 60 );
	CHECK_EQ( s->m_nRestartDelay, 2 );
	CHECK_EQ( s->m_nRestartLimit, 3 );
	CHECK_EQ( s->m_nRestartWindow, 10 );
	CHECK_EQ( s->m_nStopTimeout, 9 );
	CHECK( !s->m_bEnabled );
	CHECK( s->m_bProfile );
	CHECK( s->m_bDebugToKernel );
	CHECK( s->m_bDebug );
	CHECK( !s->m_bDisplayServer );
	delete s;
}

TEST( load_service_bad_restart_limit_keeps_default )
{
	std::string cDir = test::scratch_dir( "load_limit" );
	test::write_file( cDir + "/svc", "exec = /x\nrestart_limit = lots\n" );
	Service *s = init_load_service( "svc", cDir + "/svc", cDir + "/none", "normal", "", NULL );
	CHECK( s != NULL && s->m_nRestartLimit == 5 && s->m_nRestartWindow == 60 );
	delete s;
}

TEST( load_service_display_server_takes_kernel_appserver )
{
	std::string cDir = test::scratch_dir( "load_display" );
	test::write_file( cDir + "/appserver", "exec = /system/appserver\ndisplay_server = true\n" );
	Service *s = init_load_service( "appserver", cDir + "/appserver", cDir + "/x", "normal", "/boot/other/appserver", NULL );
	CHECK( s != NULL && s->m_bDisplayServer );
	CHECK_EQ( s->m_cExec, "/boot/other/appserver" );
	delete s;
	s = init_load_service( "appserver", cDir + "/appserver", cDir + "/x", "normal", "", NULL );
	CHECK_EQ( s->m_cExec, "/system/appserver" );
	delete s;
}

TEST( load_service_boot_mode_filter )
{
	std::string cDir = test::scratch_dir( "load_boot" );
	test::write_file( cDir + "/plain", "exec = /x\n" );
	test::write_file( cDir + "/safe", "exec = /x\nboot = safe, normal\n" );
	test::write_file( cDir + "/only_safe", "exec = /x\nboot = safe\n" );
	std::vector<Service *> cNormal = init_load_services( cDir, cDir + "/local", "normal", "", NULL );
	std::vector<Service *> cSafe = init_load_services( cDir, cDir + "/local", "safe", "", NULL );
	std::vector<std::string> cNormalNames, cSafeNames;
	for( size_t i = 0; i < cNormal.size(); i++ )
	{
		cNormalNames.push_back( cNormal[i]->m_cName );
		delete cNormal[i];
	}
	for( size_t i = 0; i < cSafe.size(); i++ )
	{
		cSafeNames.push_back( cSafe[i]->m_cName );
		delete cSafe[i];
	}
	CHECK_EQ( (int)cNormalNames.size(), 2 );
	CHECK( init_contains( cNormalNames, "plain" ) && init_contains( cNormalNames, "safe" ) );
	CHECK_EQ( (int)cSafeNames.size(), 2 );
	CHECK( init_contains( cSafeNames, "safe" ) && init_contains( cSafeNames, "only_safe" ) );
}

TEST( load_services_local_override_merges )
{
	std::string cDir = test::scratch_dir( "load_override" );
	test::write_file( cDir + "/media", "exec = /system/mediaserver\nrestart = always\nrequires = appserver\n" );
	test::write_file( cDir + "/plain", "exec = /plain\n" );
	test::make_dir( cDir + "/local/subdir" );		/* not a file: ignored */
	test::write_file( cDir + "/local/media", "restart = on-failure\nenabled = false\n" );
	test::write_file( cDir + "/local/extra", "exec = /extra\n" );		/* only local: a service of its own */
	test::write_file( cDir + "/.hidden", "exec = /hidden\n" );
	std::vector<std::string> cErrors;
	std::vector<Service *> cList = init_load_services( cDir, cDir + "/local", "normal", "", &cErrors );
	ServiceMap cMap;
	for( size_t i = 0; i < cList.size(); i++ )
		cMap[cList[i]->m_cName] = cList[i];
	CHECK_EQ( (int)cMap.size(), 3 );
	CHECK_EQ( (int)cErrors.size(), 0 );
	Service *s = cMap["media"];
	CHECK( s != NULL );
	if( s != NULL )
	{
		CHECK_EQ( s->m_cExec, "/system/mediaserver" );		/* from the shipped file */
		CHECK_EQ( init_join( s->m_cRequires ), "appserver" );
		CHECK_EQ( s->m_cRestartSetting, "on-failure" );		/* from the override */
		CHECK( !s->m_bEnabled );
		CHECK( s->m_bOverride );
		CHECK_EQ( s->m_cPath, cDir + "/media" );
	}
	s = cMap["extra"];
	CHECK( s != NULL && s->m_cExec == "/extra" && s->m_bOverride && s->m_cPath == cDir + "/local/extra" );
	s = cMap["plain"];
	CHECK( s != NULL && !s->m_bOverride );
	for( size_t i = 0; i < cList.size(); i++ )
		delete cList[i];
}

TEST( load_services_reports_parse_errors_with_line )
{
	std::string cDir = test::scratch_dir( "load_errors" );
	test::write_file( cDir + "/svc", "exec = /x\nnot a setting\nrestart = never\n" );
	std::vector<std::string> cErrors;
	std::vector<Service *> cList = init_load_services( cDir, cDir + "/local", "normal", "", &cErrors );
	CHECK_EQ( (int)cErrors.size(), 1 );
	if( !cErrors.empty() )
		CHECK_EQ( cErrors[0], cDir + "/svc line 2: no '=' in \"not a setting\"" );
	CHECK_EQ( (int)cList.size(), 1 );
	if( !cList.empty() )
	{
		CHECK_EQ( cList[0]->m_cRestartSetting, "never" );		/* the rest still counts */
		delete cList[0];
	}
}

TEST( load_services_missing_dir )
{
	std::vector<Service *> cList = init_load_services( "/nonexistent/a", "/nonexistent/b", "normal", "", NULL );
	CHECK_EQ( (int)cList.size(), 0 );
}

/* ---------------------------------------------------------------------- */
/* Exits                                                                   */

TEST( exit_restart_always_on_failure_never )
{
	/* always: restarts after any exit */
	Service *s = service( "always" );
	ExitDecision d = init_decide_exit( s, 0, false, true, 100 * SEC );
	CHECK( d.m_bRestart );
	CHECK_EQ( d.m_nState, (int)INIT_STATE_WAITING );
	CHECK_EQ( d.m_cReason, "restart delay" );
	CHECK_EQ( s->m_nRestarts, 1 );
	delete s;

	/* on-failure: exit 0 stops it, for good */
	s = service( "on-failure" );
	d = init_decide_exit( s, 0, false, true, 100 * SEC );
	CHECK( !d.m_bRestart );
	CHECK_EQ( d.m_nState, (int)INIT_STATE_STOPPED );
	CHECK_EQ( d.m_cReason, "" );
	CHECK( !s->m_bWanted );
	CHECK_EQ( s->m_nRestarts, 0 );
	/* ... exit 1 or a signal restarts it */
	s->m_bWanted = true;
	d = init_decide_exit( s, 1, false, true, 100 * SEC );
	CHECK( d.m_bRestart );
	d = init_decide_exit( s, -11, false, true, 101 * SEC );
	CHECK( d.m_bRestart );
	CHECK_EQ( s->m_nRestarts, 2 );
	delete s;

	/* never: failed after a failure, stopped after exit 0 */
	s = service( "never" );
	d = init_decide_exit( s, 3, false, true, 100 * SEC );
	CHECK( !d.m_bRestart );
	CHECK_EQ( d.m_nState, (int)INIT_STATE_FAILED );
	CHECK_EQ( d.m_cReason, "exit 3" );
	CHECK( !s->m_bWanted );
	s->m_bWanted = true;
	d = init_decide_exit( s, -9, false, true, 100 * SEC );
	CHECK_EQ( d.m_nState, (int)INIT_STATE_FAILED );
	CHECK_EQ( d.m_cReason, "signal 9" );
	s->m_bWanted = true;
	d = init_decide_exit( s, 0, false, true, 100 * SEC );
	CHECK_EQ( d.m_nState, (int)INIT_STATE_STOPPED );
	delete s;
}

TEST( exit_not_wanted_is_not_restarted )
{
	Service *s = service( "always" );
	s->m_bWanted = false;
	ExitDecision d = init_decide_exit( s, 1, false, true, 100 * SEC );
	CHECK( !d.m_bRestart );
	CHECK_EQ( d.m_nState, (int)INIT_STATE_FAILED );
	delete s;
}

TEST( exit_while_stopping )
{
	/* a stop request (not wanted): stopped; a restart request (wanted): waiting, at once */
	Service *s = service( "always" );
	s->m_bWanted = false;
	s->m_nNextStart = 50 * SEC;
	ExitDecision d = init_decide_exit( s, -9, true, false, 100 * SEC );
	CHECK( !d.m_bRestart );
	CHECK_EQ( d.m_nState, (int)INIT_STATE_STOPPED );
	CHECK_EQ( (long long)s->m_nNextStart, 0LL );
	s->m_bWanted = true;
	d = init_decide_exit( s, 0, true, false, 100 * SEC );
	CHECK_EQ( d.m_nState, (int)INIT_STATE_WAITING );
	CHECK_EQ( s->m_nRestarts, 0 );		/* not counted as a restart */
	CHECK_EQ( (int)s->m_cRestartTimes.size(), 0 );
	delete s;
}

TEST( exit_server_exit_restart_is_immediate )
{
	Service *s = service( "on-failure" );
	ExitDecision d = init_decide_exit( s, INIT_EXIT_RESTART, false, true, 100 * SEC );
	CHECK( d.m_bRestart );
	CHECK_EQ( (long long)d.m_nDelay, 0LL );
	CHECK_EQ( (long long)s->m_nNextStart, 100 * SEC );
	CHECK_EQ( (long long)s->m_nCurrentDelay, 0LL );		/* no backoff started */
	/* and again: still at once */
	d = init_decide_exit( s, 75, false, true, 101 * SEC );
	CHECK_EQ( (long long)d.m_nDelay, 0LL );
	delete s;
}

TEST( exit_signal_on_ready_service_is_immediate_once )
{
	/* kill -9 on a service that was up: back at once; if it dies again
	   before the backoff is reset, the backoff applies */
	Service *s = service( "always" );
	s->m_nRestartDelay = 1;
	ExitDecision d = init_decide_exit( s, -9, false, true, 100 * SEC );
	CHECK_EQ( (long long)d.m_nDelay, 0LL );
	/* it crashed while starting (not ready): the delay */
	d = init_decide_exit( s, -11, false, false, 101 * SEC );
	CHECK_EQ( (long long)d.m_nDelay, 1 * SEC );
	/* ready again, crashes again: the backoff is running, so it doubles */
	d = init_decide_exit( s, -11, false, true, 102 * SEC );
	CHECK_EQ( (long long)d.m_nDelay, 2 * SEC );
	delete s;
}

TEST( exit_backoff_doubles_to_30s_cap )
{
	Service *s = service( "always" );
	s->m_nRestartDelay = 1;
	s->m_nRestartLimit = 1000;
	long long anWant[] = { 1, 2, 4, 8, 16, 30, 30, 30 };
	for( size_t i = 0; i < sizeof( anWant ) / sizeof( anWant[0] ); i++ )
	{
		bigtime_t nNow = ( 100 + (bigtime_t)i ) * SEC;
		ExitDecision d = init_decide_exit( s, 1, false, false, nNow );
		CHECK( d.m_bRestart );
		CHECK_EQ( (long long)d.m_nDelay, anWant[i] * SEC );
		CHECK_EQ( (long long)s->m_nNextStart, (long long)( nNow + anWant[i] * SEC ) );
	}
	CHECK_EQ( (long long)INIT_MAX_RESTART_DELAY, 30 * SEC );
	delete s;

	/* restart_delay = 20: 20, then capped at 30 */
	s = service( "always" );
	s->m_nRestartDelay = 20;
	CHECK_EQ( (long long)init_decide_exit( s, 1, false, false, 100 * SEC ).m_nDelay, 20 * SEC );
	CHECK_EQ( (long long)init_decide_exit( s, 1, false, false, 101 * SEC ).m_nDelay, 30 * SEC );
	delete s;
}

TEST( exit_backoff_resets_after_a_minute_up )
{
	Service *s = service( "always" );
	init_decide_exit( s, 1, false, false, 100 * SEC );
	init_decide_exit( s, 1, false, false, 101 * SEC );
	CHECK_EQ( (long long)s->m_nCurrentDelay, 2 * SEC );
	s->m_nState = INIT_STATE_READY;
	s->m_nStartedAt = 110 * SEC;
	CHECK( !init_reset_backoff( s, 160 * SEC ) );		/* up 50 s */
	CHECK_EQ( (long long)s->m_nCurrentDelay, 2 * SEC );
	CHECK( init_reset_backoff( s, 171 * SEC ) );		/* up 61 s */
	CHECK_EQ( (long long)s->m_nCurrentDelay, 0LL );
	CHECK( !init_reset_backoff( s, 200 * SEC ) );		/* nothing to reset */
	s->m_nCurrentDelay = 4 * SEC;
	s->m_nState = INIT_STATE_STARTING;
	CHECK( !init_reset_backoff( s, 300 * SEC ) );		/* only once ready */
	/* the next failure starts at the first delay again */
	s->m_nCurrentDelay = 0;
	CHECK_EQ( (long long)init_decide_exit( s, 1, false, false, 400 * SEC ).m_nDelay, 1 * SEC );
	delete s;
}

TEST( exit_restart_limit_in_window )
{
	/* restart_limit = 3/10: the 4th exit within 10 s fails it */
	Service *s = service( "always" );
	s->m_nRestartLimit = 3;
	s->m_nRestartWindow = 10;
	CHECK( init_decide_exit( s, 1, false, false, 100 * SEC ).m_bRestart );
	CHECK( init_decide_exit( s, 1, false, false, 102 * SEC ).m_bRestart );
	CHECK( init_decide_exit( s, 1, false, false, 104 * SEC ).m_bRestart );
	ExitDecision d = init_decide_exit( s, 1, false, false, 106 * SEC );
	CHECK( !d.m_bRestart );
	CHECK_EQ( d.m_nState, (int)INIT_STATE_FAILED );
	CHECK_EQ( d.m_cReason, "restarted 3 times in 10 s" );
	CHECK( !s->m_bWanted );
	CHECK_EQ( s->m_nRestarts, 3 );
	delete s;

	/* spread out, the old ones fall out of the window */
	s = service( "always" );
	s->m_nRestartLimit = 2;
	s->m_nRestartWindow = 10;
	s->m_nRestartDelay = 1;
	CHECK( init_decide_exit( s, 1, false, false, 100 * SEC ).m_bRestart );
	CHECK( init_decide_exit( s, 1, false, false, 105 * SEC ).m_bRestart );
	CHECK( init_decide_exit( s, 1, false, false, 111 * SEC ).m_bRestart );	/* 100 has left the window */
	CHECK_EQ( (int)s->m_cRestartTimes.size(), 2 );
	CHECK( !init_decide_exit( s, 1, false, false, 112 * SEC ).m_bRestart );
	delete s;

	/* restart_limit = 0: never restarted */
	s = service( "always" );
	s->m_nRestartLimit = 0;
	CHECK( !init_decide_exit( s, 1, false, false, 100 * SEC ).m_bRestart );
	delete s;
}

TEST( exit_oneshot_done_once_failure_follows_policy )
{
	Service *s = service( "never", "oneshot" );
	ExitDecision d = init_decide_exit( s, 0, false, true, 100 * SEC );
	CHECK( !d.m_bRestart );
	CHECK_EQ( d.m_nState, (int)INIT_STATE_DONE );
	CHECK( s->m_bWanted );			/* still wanted: m_bRan keeps it from running again */
	d = init_decide_exit( s, 2, false, true, 100 * SEC );
	CHECK_EQ( d.m_nState, (int)INIT_STATE_FAILED );
	CHECK_EQ( d.m_cReason, "exit 2" );
	delete s;
	/* a oneshot with restart = on-failure is run again after a failure */
	s = service( "on-failure", "oneshot" );
	CHECK( init_decide_exit( s, 2, false, true, 100 * SEC ).m_bRestart );
	CHECK_EQ( init_decide_exit( s, 0, false, true, 101 * SEC ).m_nState, (int)INIT_STATE_DONE );
	delete s;
}

/* ---------------------------------------------------------------------- */
/* Requests                                                                */

TEST( start_request_checks_and_reset )
{
	Service *s = service( "always", "oneshot" );
	std::string cWhy;
	s->m_nPid = 5;
	s->m_nState = INIT_STATE_READY;
	CHECK_EQ( init_check_start( s, &cWhy ), -EALREADY );
	CHECK_EQ( cWhy, "svc is already running" );
	s->m_nState = INIT_STATE_STOPPING;		/* on its way down: start it again after */
	CHECK_EQ( init_check_start( s, &cWhy ), 0 );
	s->m_nPid = -1;
	s->m_nState = INIT_STATE_DONE;
	CHECK_EQ( init_check_start( s, &cWhy ), 0 );

	s->m_bWanted = false;
	s->m_bRan = true;
	s->m_cRestartTimes.push_back( 1 );
	s->m_nCurrentDelay = 8 * SEC;
	s->m_nNextStart = 999 * SEC;
	init_reset_for_start( s );
	CHECK( s->m_bWanted );
	CHECK( !s->m_bRan );		/* a oneshot runs again only when asked to */
	CHECK_EQ( (int)s->m_cRestartTimes.size(), 0 );
	CHECK_EQ( (long long)s->m_nCurrentDelay, 0LL );
	CHECK_EQ( (long long)s->m_nNextStart, 0LL );
	delete s;
}

TEST( stop_request_refused_for_system_and_busy_with_dependents )
{
	ServiceMap cMap;
	Service *pcApp = service( "always" );
	pcApp->m_cName = "appserver";
	pcApp->m_cControl = "system";
	Service *pcMedia = service( "always" );
	pcMedia->m_cName = "mediaserver";
	Service *pcUser = service( "always" );
	pcUser->m_cName = "player";
	pcUser->m_cRequires.push_back( "mediaserver" );
	Service *pcOne = service( "never", "oneshot" );
	pcOne->m_cName = "setup";
	pcOne->m_cRequires.push_back( "mediaserver" );
	cMap["appserver"] = pcApp;
	cMap["mediaserver"] = pcMedia;
	cMap["player"] = pcUser;
	cMap["setup"] = pcOne;

	std::vector<std::string> cDeps;
	std::string cWhy;
	CHECK_EQ( init_check_stop( cMap, pcApp, false, &cDeps, &cWhy ), -EPERM );
	CHECK_EQ( cWhy, "appserver is a system service (control = system): it can be restarted, not stopped" );
	CHECK_EQ( init_check_stop( cMap, pcApp, true, &cDeps, &cWhy ), -EPERM );	/* even with dependents */

	/* nothing running requires it */
	CHECK_EQ( init_check_stop( cMap, pcMedia, false, &cDeps, &cWhy ), 0 );
	pcUser->m_nPid = 20;
	pcOne->m_nPid = 21;
	CHECK_EQ( init_check_stop( cMap, pcMedia, false, &cDeps, &cWhy ), -EBUSY );
	CHECK_EQ( init_join( cDeps ), "player setup" );
	CHECK_EQ( cWhy, "these require mediaserver and would stop too: player setup" );
	CHECK_EQ( init_check_stop( cMap, pcMedia, true, &cDeps, &cWhy ), 0 );
	/* ...and stopping it then stops the player but not the oneshot */
	std::vector<Service *> cStop = init_dependents_to_stop( cMap, "mediaserver" );
	CHECK( cStop.size() == 1 && cStop[0] == pcUser );

	for( ServiceMap::iterator i = cMap.begin(); i != cMap.end(); ++i )
		delete i->second;
}

TEST( option_request_checks )
{
	Service *s = service( "always" );
	std::string cWhy;
	CHECK_EQ( init_check_option( s, true, false, "", &cWhy ), 0 );
	CHECK_EQ( init_check_option( s, false, true, "never", &cWhy ), 0 );
	CHECK_EQ( init_check_option( s, true, true, "on-failure", &cWhy ), 0 );
	CHECK_EQ( init_check_option( s, false, false, "", &cWhy ), -EINVAL );
	CHECK_EQ( cWhy, "no \"enabled\" or \"restart\"" );
	CHECK_EQ( init_check_option( s, false, true, "sometimes", &cWhy ), -EINVAL );
	CHECK_EQ( cWhy, "restart must be always, on-failure or never, not \"sometimes\"" );
	s->m_cControl = "system";
	CHECK_EQ( init_check_option( s, true, false, "", &cWhy ), -EPERM );	/* disable appserver */
	CHECK_EQ( cWhy, "svc is a system service (control = system): its options can't be changed here" );
	delete s;
}

TEST( write_override_keeps_other_lines_and_merges_on_load )
{
	std::string cDir = test::scratch_dir( "override" );
	test::make_dir( cDir + "/local" );
	test::write_file( cDir + "/media", "exec = /system/mediaserver\nrestart = always\n" );
	std::string cWhy;
	CHECK_EQ( init_write_override( cDir + "/local/media", false, false, true, "on-failure", &cWhy ), 0 );
	CHECK_EQ( cWhy, "" );
	CHECK_EQ( test::read_file( cDir + "/local/media" ), "restart = on-failure\n" );
	CHECK_EQ( init_write_override( cDir + "/local/media", true, false, false, "", &cWhy ), 0 );
	CHECK_EQ( test::read_file( cDir + "/local/media" ), "enabled = false\nrestart = on-failure\n" );

	Service *s = init_load_service( "media", cDir + "/media", cDir + "/local/media", "normal", "", NULL );
	CHECK( s != NULL && s->m_cRestartSetting == "on-failure" && !s->m_bEnabled && s->m_bOverride );
	delete s;

	/* a broken override: written anyway, keeping what parsed, with a warning */
	test::write_file( cDir + "/local/media", "junk\nrestart = never\n" );
	CHECK_EQ( init_write_override( cDir + "/local/media", true, true, false, "", &cWhy ), 0 );
	CHECK_EQ( cWhy, cDir + "/local/media line 1: no '=' in \"junk\" (kept the lines that parsed)" );
	CHECK_EQ( test::read_file( cDir + "/local/media" ), "enabled = true\nrestart = never\n" );

	/* can't write */
	CHECK( init_write_override( "/nonexistent/dir/media", true, true, false, "", &cWhy ) < 0 );
	CHECK( cWhy.find( "can't write /nonexistent/dir/media" ) == 0 );
}
