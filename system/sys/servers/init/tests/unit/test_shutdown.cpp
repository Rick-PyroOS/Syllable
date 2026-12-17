/*
 *  init's shutdown logic (shutdown.cpp): which requests it takes, how a
 *  stop escalates, and the order the shutdown stops services in
 */
#include <errno.h>
#include <servers/libserver/protocol.h>
#include <servers/libserver/config.h>
#include <servers/libserver/servicegraph.h>
#include <servers/libserver/serviceshutdown.h>
#include "test.h"

using namespace os;

static const bigtime_t SEC = 1000000;

/* Running services for one test; Stop() and Exit() play init's part */
struct System
{
	ServiceMap m_cMap;
	std::vector<std::string> m_cOrder;

	~System()
	{
		for( ServiceMap::iterator i = m_cMap.begin(); i != m_cMap.end(); ++i )
			delete i->second;
	}
	Service *Add( const std::string &cName, const std::string &cRequires = "", const std::string &cWants = "",
				  const std::string &cType = "simple", bool bRunning = true )
	{
		Service *pcService = new Service();
		pcService->m_cName = cName;
		pcService->m_cRequires = ServerConfig::SplitList( cRequires );
		pcService->m_cWants = ServerConfig::SplitList( cWants );
		pcService->m_cType = cType;
		if( bRunning )
		{
			pcService->m_nPid = 100 + (int)m_cMap.size();
			pcService->m_nState = INIT_STATE_READY;
		}
		else
			pcService->m_nState = cType == "oneshot" ? INIT_STATE_DONE : INIT_STATE_STOPPED;
		m_cMap[cName] = pcService;
		std::vector<std::vector<std::string> > cCycles;
		init_compute_order( m_cMap, &m_cOrder, &cCycles );
		return pcService;
	}
	/* The names init_shutdown_next() gives now */
	std::string Next()
	{
		std::vector<Service *> cList = init_shutdown_next( m_cMap, m_cOrder );
		std::vector<std::string> cNames;
		for( size_t i = 0; i < cList.size(); i++ )
			cNames.push_back( cList[i]->m_cName );
		return init_join( cNames );
	}
	void Stopping( const std::string &cName )
	{
		m_cMap[cName]->m_nState = INIT_STATE_STOPPING;
	}
	void Exit( const std::string &cName )
	{
		m_cMap[cName]->m_nPid = -1;
		m_cMap[cName]->m_nState = INIT_STATE_STOPPED;
	}
	/* The whole shutdown, every service exiting as soon as it is asked:
	   the order they were stopped in, in rounds ("a b | c") */
	std::string Run()
	{
		std::string cResult;
		for( int nRound = 0; nRound < 50; nRound++ )
		{
			std::vector<Service *> cList = init_shutdown_next( m_cMap, m_cOrder );
			if( cList.empty() )
				break;
			std::vector<std::string> cNames;
			for( size_t i = 0; i < cList.size(); i++ )
				cNames.push_back( cList[i]->m_cName );
			cResult += ( cResult.empty() ? "" : " | " ) + init_join( cNames );
			for( size_t i = 0; i < cList.size(); i++ )
				Exit( cList[i]->m_cName );
		}
		return cResult;
	}
};

TEST( shutdown_check_actions )
{
	std::string cWhy;
	CHECK_EQ( init_check_shutdown( INIT_SHUTDOWN_LOGOUT, -1, &cWhy ), 0 );
	CHECK_EQ( init_check_shutdown( INIT_SHUTDOWN_POWEROFF, -1, &cWhy ), 0 );
	CHECK_EQ( init_check_shutdown( INIT_SHUTDOWN_REBOOT, -1, &cWhy ), 0 );
	CHECK_EQ( init_check_shutdown( 3, -1, &cWhy ), -EINVAL );
	CHECK_EQ( init_check_shutdown( -1, -1, &cWhy ), -EINVAL );
}

TEST( shutdown_second_request_ealready )
{
	std::string cWhy;
	CHECK_EQ( init_check_shutdown( INIT_SHUTDOWN_POWEROFF, INIT_SHUTDOWN_REBOOT, &cWhy ), -EALREADY );
	CHECK_EQ( cWhy, "a reboot is already under way" );
	/* not even a power off during a logout */
	CHECK_EQ( init_check_shutdown( INIT_SHUTDOWN_POWEROFF, INIT_SHUTDOWN_LOGOUT, &cWhy ), -EALREADY );
	CHECK_EQ( cWhy, "a logout is already under way" );
	CHECK_EQ( init_check_shutdown( INIT_SHUTDOWN_LOGOUT, INIT_SHUTDOWN_LOGOUT, &cWhy ), -EALREADY );
	/* a bad action is EINVAL whatever is running */
	CHECK_EQ( init_check_shutdown( 7, INIT_SHUTDOWN_LOGOUT, &cWhy ), -EINVAL );
}

TEST( shutdown_names_and_close_timeout )
{
	CHECK_EQ( std::string( init_shutdown_name( INIT_SHUTDOWN_LOGOUT ) ), "logout" );
	CHECK_EQ( std::string( init_shutdown_name( INIT_SHUTDOWN_POWEROFF ) ), "power off" );
	CHECK_EQ( std::string( init_shutdown_name( INIT_SHUTDOWN_REBOOT ) ), "reboot" );
	CHECK_EQ( init_close_timeout( 0 ), (int)INIT_CLOSE_TIMEOUT );
	CHECK_EQ( init_close_timeout( -4 ), (int)INIT_CLOSE_TIMEOUT );
	CHECK_EQ( init_close_timeout( 5 ), 5 );
	CHECK_EQ( init_close_timeout( 1000 ), 300 );
}

TEST( stop_escalates_quit_term_kill )
{
	Service s;
	s.m_nStopTimeout = 5;
	init_stop_begin( &s, true, 10 * SEC );
	CHECK_EQ( s.m_nStopStage, (int)INIT_STOP_QUIT );
	CHECK_EQ( s.m_nDeadline, 15 * SEC );
	CHECK_EQ( init_stop_escalate( &s, 16 * SEC ), (int)INIT_STOP_TERM );
	CHECK_EQ( s.m_nStopStage, (int)INIT_STOP_TERM );
	CHECK_EQ( s.m_nDeadline, 16 * SEC + INIT_TERM_GRACE );
	CHECK_EQ( init_stop_escalate( &s, 19 * SEC ), (int)INIT_STOP_KILL );
	CHECK_EQ( s.m_nStopStage, (int)INIT_STOP_KILL );
	CHECK_EQ( s.m_nDeadline, 19 * SEC + INIT_KILL_AGAIN );
	/* still there: SIGKILL again, later */
	CHECK_EQ( init_stop_escalate( &s, 25 * SEC ), (int)INIT_STOP_KILL );
	CHECK_EQ( s.m_nDeadline, 25 * SEC + INIT_KILL_AGAIN );
}

TEST( stop_by_signal_goes_straight_to_kill )
{
	Service s;
	s.m_nStopTimeout = 2;
	init_stop_begin( &s, false, 0 );		/* SIGTERM already sent */
	CHECK_EQ( s.m_nStopStage, (int)INIT_STOP_TERM );
	CHECK_EQ( s.m_nDeadline, 2 * SEC );
	CHECK_EQ( init_stop_escalate( &s, 3 * SEC ), (int)INIT_STOP_KILL );
}

TEST( shutdown_reverse_order )
{
	System cSys;
	cSys.Add( "appserver" );
	cSys.Add( "inputserver", "appserver" );
	cSys.Add( "mediaserver", "appserver" );
	cSys.Add( "dlogin", "appserver", "inputserver mediaserver" );
	CHECK_EQ( cSys.Next(), "dlogin" );
	CHECK_EQ( cSys.Run(), "dlogin | mediaserver inputserver | appserver" );
}

TEST( shutdown_waits_for_dependents_to_exit )
{
	System cSys;
	cSys.Add( "appserver" );
	cSys.Add( "mediaserver", "appserver" );
	cSys.Add( "test-stuck", "mediaserver" );
	CHECK_EQ( cSys.Next(), "test-stuck" );
	cSys.Stopping( "test-stuck" );
	/* asked, not gone: nothing else may stop, and it isn't asked again */
	CHECK_EQ( cSys.Next(), "" );
	cSys.Exit( "test-stuck" );
	CHECK_EQ( cSys.Next(), "mediaserver" );
	cSys.Stopping( "mediaserver" );
	CHECK_EQ( cSys.Next(), "" );
	cSys.Exit( "mediaserver" );
	CHECK_EQ( cSys.Next(), "appserver" );
	cSys.Exit( "appserver" );
	CHECK_EQ( cSys.Next(), "" );
	CHECK( init_still_running( cSys.m_cMap, cSys.m_cOrder ).empty() );
}

TEST( shutdown_wants_count_like_requires )
{
	System cSys;
	cSys.Add( "registrar" );
	cSys.Add( "dlogin", "", "registrar" );
	CHECK_EQ( cSys.Run(), "dlogin | registrar" );
}

TEST( shutdown_skips_finished_oneshots )
{
	System cSys;
	cSys.Add( "appserver" );
	cSys.Add( "startup", "appserver", "", "oneshot", false );		/* done */
	cSys.Add( "mediaserver", "appserver" );
	CHECK_EQ( cSys.Run(), "mediaserver | appserver" );
	CHECK( cSys.m_cMap["startup"]->m_nState == INIT_STATE_DONE );
}

TEST( shutdown_stops_a_running_oneshot_first )
{
	System cSys;
	cSys.Add( "appserver" );
	cSys.Add( "mediaserver", "appserver" );
	cSys.Add( "init-test", "appserver", "mediaserver", "oneshot" );		/* still running */
	CHECK_EQ( cSys.Run(), "init-test | mediaserver | appserver" );
}

TEST( shutdown_skips_stopped_and_missing )
{
	System cSys;
	cSys.Add( "appserver" );
	cSys.Add( "off", "appserver", "", "simple", false );
	cSys.Add( "dlogin", "appserver", "nothere" );
	CHECK_EQ( cSys.Run(), "dlogin | appserver" );
}

TEST( shutdown_loop_does_not_hang )
{
	System cSys;
	cSys.Add( "a", "b" );
	cSys.Add( "b", "a" );
	/* each needs the other: both at once rather than never */
	std::string cNext = cSys.Next();
	CHECK( cNext == "a b" || cNext == "b a" );
	cSys.Stopping( "a" );
	/* while one is stopping, wait for it */
	CHECK_EQ( cSys.Next(), "" );
}

TEST( shutdown_shipped_graph_appserver_last )
{
	/* The shipped services and the test ones, as the init test boots them */
	System cSys;
	cSys.Add( "appserver" );
	cSys.Add( "inputserver", "appserver" );
	cSys.Add( "registrar", "appserver" );
	cSys.Add( "mediaserver", "appserver" );
	cSys.Add( "dlogin", "appserver", "inputserver registrar mediaserver" );
	cSys.Add( "startup", "appserver", "mediaserver registrar", "oneshot", false );
	cSys.Add( "init-test", "appserver", "dlogin inputserver registrar mediaserver startup", "oneshot" );
	cSys.Add( "test-stuck", "mediaserver" );
	std::string cRun = cSys.Run();
	CHECK_EQ( cRun, "test-stuck init-test | dlogin | mediaserver registrar inputserver | appserver" );
}
