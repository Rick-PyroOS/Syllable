/*
 *  init's dependency graph (graph.cpp): start order, cycles, readiness of
 *  dependencies, dependents
 */
#include <servers/libserver/protocol.h>
#include <servers/libserver/config.h>
#include <servers/libserver/servicegraph.h>
#include "test.h"

using namespace os;

/* A set of services for one test */
struct Graph
{
	ServiceMap m_cMap;

	~Graph()
	{
		for( ServiceMap::iterator i = m_cMap.begin(); i != m_cMap.end(); ++i )
			delete i->second;
	}
	Service *Add( const std::string &cName, const std::string &cRequires = "", const std::string &cWants = "",
				  const std::string &cType = "simple" )
	{
		Service *pcService = new Service();
		pcService->m_cName = cName;
		pcService->m_cRequires = ServerConfig::SplitList( cRequires );
		pcService->m_cWants = ServerConfig::SplitList( cWants );
		pcService->m_cType = cType;
		m_cMap[cName] = pcService;
		return pcService;
	}
	std::string Order( std::string *pcCycles = NULL )
	{
		std::vector<std::string> cOrder;
		std::vector<std::vector<std::string> > cCycles;
		init_compute_order( m_cMap, &cOrder, &cCycles );
		if( pcCycles != NULL )
		{
			pcCycles->clear();
			for( size_t i = 0; i < cCycles.size(); i++ )
				*pcCycles += ( i > 0 ? "; " : "" ) + init_join( cCycles[i] );
		}
		return init_join( cOrder );
	}
	/* Every service after everything it requires or wants (that exists) */
	bool Consistent( const std::string &cOrder )
	{
		std::vector<std::string> cList = ServerConfig::SplitList( cOrder );
		for( size_t i = 0; i < cList.size(); i++ )
		{
			Service *pcService = m_cMap[cList[i]];
			std::vector<std::string> cDeps = pcService->m_cRequires;
			cDeps.insert( cDeps.end(), pcService->m_cWants.begin(), pcService->m_cWants.end() );
			for( size_t j = 0; j < cDeps.size(); j++ )
			{
				if( m_cMap.find( cDeps[j] ) == m_cMap.end() )
					continue;
				std::vector<std::string> cBefore( cList.begin(), cList.begin() + i );
				if( !init_contains( cBefore, cDeps[j] ) )
					return false;
			}
		}
		return true;
	}
};

static std::string names( const std::vector<Service *> &cList )
{
	std::vector<std::string> cNames;
	for( size_t i = 0; i < cList.size(); i++ )
		cNames.push_back( cList[i]->m_cName );
	return init_join( cNames );
}

TEST( order_requires_before_dependents )
{
	Graph g;
	g.Add( "c", "b" );
	g.Add( "b", "a" );
	g.Add( "a" );
	std::string cCycles;
	CHECK_EQ( g.Order( &cCycles ), "a b c" );
	CHECK_EQ( cCycles, "" );
}

TEST( order_wants_also_order )
{
	Graph g;
	g.Add( "a", "", "z" );
	g.Add( "z" );
	CHECK_EQ( g.Order(), "z a" );
}

TEST( order_of_the_shipped_services )
{
	/* system/sys/servers/init/services, as shipped */
	Graph g;
	g.Add( "appserver" );
	g.Add( "dlogin", "appserver", "inputserver registrar mediaserver" );
	g.Add( "inputserver", "appserver" );
	g.Add( "mediaserver", "appserver" );
	g.Add( "registrar", "appserver" );
	g.Add( "startup", "appserver", "mediaserver registrar", "oneshot" );
	std::string cOrder = g.Order();
	CHECK_EQ( cOrder, "appserver inputserver registrar mediaserver dlogin startup" );
	CHECK( g.Consistent( cOrder ) );
}

TEST( order_missing_dependency_left_out )
{
	Graph g;
	g.Add( "b", "ghost", "phantom" );
	g.Add( "a", "b" );
	std::string cCycles;
	CHECK_EQ( g.Order( &cCycles ), "b a" );
	CHECK_EQ( cCycles, "" );
}

TEST( order_cycle_detected_rest_still_ordered )
{
	Graph g;
	g.Add( "a", "b" );
	g.Add( "b", "a" );
	g.Add( "c" );
	g.Add( "d", "c" );
	std::string cCycles;
	std::string cOrder = g.Order( &cCycles );
	CHECK_EQ( cCycles, "a b a" );
	CHECK_EQ( cOrder, "b a c d" );	/* every service once */
}

TEST( order_cycle_through_wants_and_self )
{
	Graph g;
	g.Add( "x", "", "y" );
	g.Add( "y", "z" );
	g.Add( "z", "", "x" );
	g.Add( "self", "self" );
	std::string cCycles;
	std::string cOrder = g.Order( &cCycles );
	CHECK_EQ( cCycles, "self self; x y z x" );
	CHECK_EQ( cOrder, "self z y x" );
}

TEST( order_service_leading_into_cycle_is_not_in_it )
{
	/* "aa" only wants a service of the b-c cycle.  It isn't part of the
	   cycle and must not be reported (init marks what's reported failed),
	   whether its name sorts before the cycle's or after it ("zz"). */
	Graph g;
	g.Add( "aa", "", "b" );
	g.Add( "b", "c" );
	g.Add( "c", "b" );
	g.Add( "zz", "", "b" );
	std::string cCycles;
	std::string cOrder = g.Order( &cCycles );
	CHECK_EQ( cCycles, "b c b" );
	CHECK_EQ( cOrder, "c b aa zz" );
}

TEST( dependency_ready_states )
{
	Graph g;
	Service *pcDep = g.Add( "dep" );
	std::string cWhy;

	pcDep->m_nState = INIT_STATE_READY;
	CHECK( init_dependency_ready( g.m_cMap, "dep", &cWhy, true ) );
	pcDep->m_nState = INIT_STATE_DONE;			/* a oneshot that finished */
	CHECK( init_dependency_ready( g.m_cMap, "dep", &cWhy, true ) );

	pcDep->m_nState = INIT_STATE_STARTING;
	cWhy = "";
	CHECK( !init_dependency_ready( g.m_cMap, "dep", &cWhy, true ) );
	CHECK_EQ( cWhy, "waiting for dep" );
	CHECK( !init_dependency_ready( g.m_cMap, "dep", &cWhy, false ) );	/* wants wait too */

	pcDep->m_nState = INIT_STATE_WAITING;
	CHECK( !init_dependency_ready( g.m_cMap, "dep", &cWhy, false ) );
	pcDep->m_nState = INIT_STATE_STOPPING;
	CHECK( !init_dependency_ready( g.m_cMap, "dep", &cWhy, false ) );

	pcDep->m_nState = INIT_STATE_FAILED;
	cWhy = "";
	CHECK( !init_dependency_ready( g.m_cMap, "dep", &cWhy, true ) );
	CHECK_EQ( cWhy, "dep failed" );
	CHECK( init_dependency_ready( g.m_cMap, "dep", &cWhy, false ) );	/* wants: go anyway */

	pcDep->m_nState = INIT_STATE_STOPPED;
	pcDep->m_bWanted = false;
	CHECK( !init_dependency_ready( g.m_cMap, "dep", &cWhy, true ) );
	CHECK_EQ( cWhy, "dep is stopped" );
	CHECK( init_dependency_ready( g.m_cMap, "dep", &cWhy, false ) );
	pcDep->m_bWanted = true;		/* stopped but on its way */
	CHECK( !init_dependency_ready( g.m_cMap, "dep", &cWhy, false ) );
	CHECK_EQ( cWhy, "waiting for dep" );

	cWhy = "";
	CHECK( !init_dependency_ready( g.m_cMap, "ghost", &cWhy, true ) );
	CHECK_EQ( cWhy, "requires ghost, which has no service file" );
	CHECK( init_dependency_ready( g.m_cMap, "ghost", &cWhy, false ) );
}

TEST( dependencies_ready_requires_then_wants )
{
	Graph g;
	Service *pcA = g.Add( "a" );
	Service *pcB = g.Add( "b" );
	Service *pcS = g.Add( "s", "a", "b" );
	std::string cWhy;
	pcA->m_nState = INIT_STATE_STARTING;
	pcB->m_nState = INIT_STATE_STARTING;
	CHECK( !init_dependencies_ready( g.m_cMap, pcS, &cWhy ) );
	CHECK_EQ( cWhy, "waiting for a" );
	pcA->m_nState = INIT_STATE_READY;
	CHECK( !init_dependencies_ready( g.m_cMap, pcS, &cWhy ) );
	CHECK_EQ( cWhy, "waiting for b" );
	pcB->m_nState = INIT_STATE_FAILED;
	CHECK( init_dependencies_ready( g.m_cMap, pcS, &cWhy ) );
	pcA->m_nState = INIT_STATE_FAILED;
	CHECK( !init_dependencies_ready( g.m_cMap, pcS, &cWhy ) );
	CHECK_EQ( cWhy, "a failed" );
}

TEST( running_dependents_and_dependents_to_stop )
{
	Graph g;
	g.Add( "media" );
	Service *pcApp = g.Add( "app", "media" );
	Service *pcOne = g.Add( "once", "media", "", "oneshot" );
	Service *pcIdle = g.Add( "idle", "media" );
	Service *pcFan = g.Add( "fan", "", "media" );		/* only wants it */
	pcApp->m_nPid = 10;
	pcOne->m_nPid = 11;
	pcIdle->m_nPid = -1;			/* not running */
	pcFan->m_nPid = 12;
	CHECK_EQ( names( init_running_dependents( g.m_cMap, "media" ) ), "app once" );
	CHECK_EQ( names( init_dependents_to_stop( g.m_cMap, "media" ) ), "app" );
	CHECK_EQ( names( init_running_dependents( g.m_cMap, "app" ) ), "" );
}

TEST( contains_and_join )
{
	std::vector<std::string> cList = ServerConfig::SplitList( "a b c" );
	CHECK( init_contains( cList, "b" ) );
	CHECK( !init_contains( cList, "d" ) );
	CHECK_EQ( init_join( cList ), "a b c" );
	CHECK_EQ( init_join( std::vector<std::string>() ), "" );
}
