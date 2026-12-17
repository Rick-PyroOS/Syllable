/*
 *  libserver's os::Supervisor (supervisor.cpp), the supervision code init
 *  and loginserver share, run on the host with real child processes
 *  (/bin/sh): starting in dependency order, the child's environment,
 *  restarts and the restart limit, stopping with SIGTERM and then SIGKILL,
 *  dependents, ready = port:NAME and the shutdown order.
 */
#include <errno.h>
#include <stdlib.h>
#include <signal.h>
#include <unistd.h>
#include <sys/time.h>
#include <servers/libserver/protocol.h>
#include <servers/libserver/config.h>
#include <servers/libserver/supervisor.h>
#include <servers/libserver/servicepolicy.h>
#include <servers/libserver/servicegraph.h>
#include <servers/libserver/serviceshutdown.h>
#include "test.h"

using namespace os;

/* "ready = port:NAME": the names the test has made "public" */
static std::string g_cPublicPort;
port_id find_port( const char *pzName )
{
	return g_cPublicPort == pzName ? 42 : -ENOENT;
}

class TestSupervisor : public Supervisor
{
public:
	TestSupervisor() : Supervisor( "l:test_supervisor" ), m_nQuits( 0 ), m_nChildHooks( 0 ) {}
	~TestSupervisor()
	{
		/* Nothing left behind */
		for( ServiceMap::iterator i = m_cServices.begin(); i != m_cServices.end(); ++i )
			if( i->second->m_nPid > 0 )
				kill( -i->second->m_nPid, SIGKILL );
		Reap();
	}

	/* A service as its file would say it ("key = value" lines) */
	Service *Add( const std::string &cName, const std::string &cFile )
	{
		std::string cDir = test::scratch_dir( "supervisor" );
		test::write_file( cDir + "/" + cName, cFile );
		std::vector<std::string> cErrors;
		Service *pcService = init_load_service( cName, cDir + "/" + cName, cDir + "/none", "normal", "", &cErrors );
		CHECK( pcService != NULL );
		CHECK( cErrors.empty() );
		pcService->m_bWanted = pcService->m_bEnabled;
		if( pcService->m_bEnabled )
			SetState( pcService, INIT_STATE_WAITING );
		AddService( pcService );
		return pcService;
	}

	/* Ticks every 10 ms until pcService is in nState (or the time is up) */
	bool WaitFor( Service *pcService, int nState, int nMs = 5000 )
	{
		for( int i = 0; i < nMs / 10; i++ )
		{
			Tick();
			if( pcService->m_nState == nState )
				return true;
			usleep( 10000 );
		}
		printf( "  %s: state %s, waited for %s\n", pcService->m_cName.c_str(), init_state_name( pcService->m_nState ),
				init_state_name( nState ) );
		return false;
	}
	bool WaitGone( int nMs = 5000 )
	{
		for( int i = 0; i < nMs / 10; i++ )
		{
			Tick();
			if( GetRunning().empty() )
				return true;
			usleep( 10000 );
		}
		return false;
	}

	std::vector<std::string> m_cLines;
	int m_nQuits;
	int m_nChildHooks;

protected:
	virtual bigtime_t Now()
	{
		struct timeval sNow;
		gettimeofday( &sNow, NULL );
		return (bigtime_t)sNow.tv_sec * 1000000 + sNow.tv_usec;
	}
	virtual bool SendQuit( Service * )
	{
		m_nQuits++;
		return false;		/* no ports on the host: SIGTERM goes instead */
	}
	virtual void LogLine( int nKind, const std::string &cLine )
	{
		m_cLines.push_back( ( nKind == LOG_MARK ? "* " : "" ) + cLine );
	}
	virtual void InChild( Service *pcService )
	{
		/* Runs in the child: what loginserver does to become the user */
		if( pcService->m_cName == "child-hook" )
			setenv( "TEST_IN_CHILD", "yes", 1 );
	}
};

TEST( supervisor_split_command )
{
	std::vector<std::string> cArgs = supervisor_split_command( "/bin/sh -c \"echo hi  there\"  x" );
	CHECK_EQ( cArgs.size(), 4u );
	if( cArgs.size() == 4 )
	{
		CHECK_EQ( cArgs[0], "/bin/sh" );
		CHECK_EQ( cArgs[2], "echo hi  there" );
		CHECK_EQ( cArgs[3], "x" );
	}
}

TEST( supervisor_start_and_stop )
{
	TestSupervisor cSup;
	Service *pcSleep = cSup.Add( "sleeper", "exec = /bin/sleep 30\nready = started\n" );
	cSup.ComputeOrder();
	CHECK( cSup.WaitFor( pcSleep, INIT_STATE_READY ) );
	CHECK( pcSleep->m_nPid > 0 );
	/* stop = message, but it has no port: SIGTERM, no quit message */
	cSup.Stop( pcSleep, "test" );
	CHECK_EQ( pcSleep->m_nState, (int)INIT_STATE_STOPPING );
	CHECK_EQ( pcSleep->m_nStopStage, (int)INIT_STOP_TERM );
	pcSleep->m_bWanted = false;
	CHECK( cSup.WaitFor( pcSleep, INIT_STATE_STOPPED ) );
	CHECK_EQ( pcSleep->m_nPid, -1 );
	CHECK_EQ( pcSleep->m_nLastExit, -SIGTERM );
	CHECK_EQ( cSup.m_nQuits, 0 );
}

TEST( supervisor_child_environment )
{
	TestSupervisor cSup;
	/* exit 0 only with the environment a service should get */
	std::string cScript = test::scratch_dir( "supervisor-env" ) + "/check.sh";
	test::write_file( cScript, "test \"$INIT_SERVICE\" = child-hook || exit 2\n"
					  "test \"$INIT_SERVICE_PID\" = $$ || exit 3\n"
					  "test \"$INIT_SUPERVISOR\" = l:test_supervisor || exit 4\n"
					  "test \"$TEST_IN_CHILD\" = yes || exit 5\n"
					  "test \"$(pwd)\" = / || exit 6\n"
					  "exit 0\n" );
	Service *pcEnv = cSup.Add( "child-hook", "exec = /bin/sh " + cScript + "\ntype = oneshot\nready = started\nrestart = never\n" );
	cSup.ComputeOrder();
	CHECK( cSup.WaitFor( pcEnv, INIT_STATE_DONE ) );
	CHECK_EQ( pcEnv->m_nLastExit, 0 );
}

TEST( supervisor_dependency_order )
{
	TestSupervisor cSup;
	Service *pcB = cSup.Add( "b", "exec = /bin/sleep 30\nrequires = a\nready = started\n" );
	Service *pcA = cSup.Add( "a", "exec = /bin/sleep 30\nready = port:test_a\nready_timeout = 5\n" );
	cSup.ComputeOrder();
	CHECK_EQ( init_join( cSup.GetOrder() ), "a b" );
	cSup.Tick();
	CHECK_EQ( pcA->m_nState, (int)INIT_STATE_STARTING );
	CHECK_EQ( pcB->m_nState, (int)INIT_STATE_WAITING );
	CHECK_EQ( pcB->m_cReason, "waiting for a" );
	/* a's port appears: a is ready, then b starts */
	g_cPublicPort = "test_a";
	CHECK( cSup.WaitFor( pcB, INIT_STATE_READY ) );
	CHECK_EQ( pcA->m_nState, (int)INIT_STATE_READY );
	CHECK_EQ( pcA->m_hPort, 42 );
	g_cPublicPort = "";

	/* the shutdown order: b (nothing needs it) first, a once b has gone */
	cSup.StopWanting( "shutdown" );
	std::vector<Service *> cLeft = cSup.StopNext( "shutdown" );
	CHECK_EQ( pcB->m_nState, (int)INIT_STATE_STOPPING );
	CHECK_EQ( pcA->m_nState, (int)INIT_STATE_READY );
	CHECK_EQ( cLeft.size(), 2u );
	for( int i = 0; i < 500 && !cLeft.empty(); i++ )
	{
		cSup.Tick();
		cLeft = cSup.StopNext( "shutdown" );
		usleep( 10000 );
	}
	CHECK( cLeft.empty() );
	CHECK_EQ( pcA->m_nState, (int)INIT_STATE_STOPPED );
	CHECK_EQ( pcB->m_nState, (int)INIT_STATE_STOPPED );
}

TEST( supervisor_dependents_stop_and_come_back )
{
	TestSupervisor cSup;
	Service *pcA = cSup.Add( "a", "exec = /bin/sleep 30\nready = started\nrestart = always\nrestart_delay = 0\n" );
	Service *pcB = cSup.Add( "b", "exec = /bin/sleep 30\nrequires = a\nready = started\n" );
	cSup.ComputeOrder();
	CHECK( cSup.WaitFor( pcB, INIT_STATE_READY ) );
	pid_t nOldB = pcB->m_nPid;
	/* a crashes: b is stopped with it, and both come back */
	kill( pcA->m_nPid, SIGKILL );
	for( int i = 0; i < 300; i++ )
	{
		cSup.Tick();
		if( pcB->m_nState == INIT_STATE_READY && pcB->m_nPid != nOldB )
			break;
		usleep( 10000 );
	}
	CHECK_EQ( pcA->m_nState, (int)INIT_STATE_READY );
	CHECK_EQ( pcB->m_nState, (int)INIT_STATE_READY );
	CHECK( pcB->m_nPid != nOldB );
	CHECK_EQ( pcA->m_nRestarts, 1 );
}

TEST( supervisor_restart_limit )
{
	TestSupervisor cSup;
	Service *pcCrash = cSup.Add( "crasher", "exec = /bin/sh -c \"exit 3\"\nready = started\nrestart = on-failure\n"
								 "restart_delay = 0\nrestart_limit = 3/60\n" );
	cSup.ComputeOrder();
	CHECK( cSup.WaitFor( pcCrash, INIT_STATE_FAILED ) );
	CHECK_EQ( pcCrash->m_nRestarts, 3 );
	CHECK_EQ( pcCrash->m_nLastExit, 3 );
	CHECK_EQ( pcCrash->m_cReason, "restarted 3 times in 60 s" );
	CHECK( !pcCrash->m_bWanted );
}

TEST( supervisor_exit_zero_not_restarted )
{
	TestSupervisor cSup;
	Service *pcQuit = cSup.Add( "quitter", "exec = /bin/sh -c \"exit 0\"\nready = started\nrestart = on-failure\n" );
	cSup.ComputeOrder();
	CHECK( cSup.WaitFor( pcQuit, INIT_STATE_STOPPED ) );
	CHECK_EQ( pcQuit->m_nRestarts, 0 );
	CHECK( !pcQuit->m_bWanted );
}

TEST( supervisor_stop_escalates_to_sigkill )
{
	TestSupervisor cSup;
	/* ignores SIGTERM: killed (its whole group) after stop_timeout */
	Service *pcStubborn = cSup.Add( "stubborn", "exec = /bin/sh -c \"trap '' TERM; while true; do sleep 1; done\"\n"
									"ready = started\nstop_timeout = 1\n" );
	cSup.ComputeOrder();
	CHECK( cSup.WaitFor( pcStubborn, INIT_STATE_READY ) );
	usleep( 100000 );		/* let sh set its trap */
	pcStubborn->m_bWanted = false;
	cSup.Stop( pcStubborn, "test" );
	CHECK( cSup.WaitFor( pcStubborn, INIT_STATE_STOPPED, 5000 ) );
	CHECK_EQ( pcStubborn->m_nLastExit, -SIGKILL );
	CHECK( pcStubborn->m_bKilled );
	bool bMarked = false;
	for( size_t i = 0; i < cSup.m_cLines.size(); i++ )
		if( cSup.m_cLines[i] == "* stubborn sigkill (still running after SIGTERM)" )
			bMarked = true;
	CHECK( bMarked );
}

TEST( supervisor_ready_timeout )
{
	TestSupervisor cSup;
	/* ready = message never comes: killed after ready_timeout, then restart = never: failed */
	Service *pcSlow = cSup.Add( "slow", "exec = /bin/sleep 30\nready_timeout = 1\nrestart = never\n" );
	cSup.ComputeOrder();
	CHECK( cSup.WaitFor( pcSlow, INIT_STATE_FAILED, 4000 ) );
	CHECK_EQ( pcSlow->m_nLastExit, -SIGKILL );
}

TEST( supervisor_handle_ready )
{
	TestSupervisor cSup;
	Service *pcSrv = cSup.Add( "srv", "exec = /bin/sleep 30\n" );
	cSup.ComputeOrder();
	cSup.Tick();
	CHECK_EQ( pcSrv->m_nState, (int)INIT_STATE_STARTING );
	/* someone else's ready: ignored */
	CHECK( !cSup.HandleReady( "srv", 7, pcSrv->m_nPid + 1, true ) );
	CHECK( !cSup.HandleReady( "other", 7, pcSrv->m_nPid, true ) );
	CHECK_EQ( pcSrv->m_nState, (int)INIT_STATE_STARTING );
	CHECK( cSup.HandleReady( "srv", 7, pcSrv->m_nPid, true ) );
	CHECK_EQ( pcSrv->m_nState, (int)INIT_STATE_READY );
	CHECK_EQ( pcSrv->m_hPort, 7 );
	CHECK( pcSrv->m_bServerCore );
}

TEST( supervisor_requests )
{
	TestSupervisor cSup;
	Service *pcA = cSup.Add( "a", "exec = /bin/sleep 30\nready = started\n" );
	Service *pcB = cSup.Add( "b", "exec = /bin/sleep 30\nrequires = a\nready = started\n" );
	cSup.ComputeOrder();
	CHECK( cSup.WaitFor( pcB, INIT_STATE_READY ) );
	std::string cWhy;
	CHECK_EQ( cSup.RequestStart( pcA, &cWhy ), -EALREADY );
	std::vector<std::string> cDeps;
	CHECK_EQ( cSup.RequestStop( pcA, false, &cDeps, &cWhy ), -EBUSY );
	CHECK_EQ( init_join( cDeps ), "b" );
	CHECK_EQ( cSup.RequestStop( pcA, true, &cDeps, &cWhy ), 0 );
	CHECK( cSup.WaitFor( pcA, INIT_STATE_STOPPED ) );
	/* b stays wanted: waiting for a */
	CHECK( cSup.WaitFor( pcB, INIT_STATE_WAITING ) );
	CHECK_EQ( cSup.RequestStart( pcA, &cWhy ), 0 );
	CHECK( cSup.WaitFor( pcB, INIT_STATE_READY ) );
	CHECK_EQ( cSup.DeleteStoppedServices(), 2 );
}
