/*
 *  libsyllable's os::ServiceInfo: reading and writing init's service
 *  fields (the messages os::ServiceManager gets and forwards).  Built
 *  against the stand-in os::Message (stubs/util/message.h).
 */
#include <string>
#include <vector>
#include <util/serviceinfo.h>
#include <servers/libserver/protocol.h>
#include "test.h"

using namespace os;

/* A service as init's AddFields() puts it in a message */
static void add_service( Message *pcMsg, const char *pzName, int nState, int nPid )
{
	pcMsg->AddString( "name", pzName );
	pcMsg->AddInt32( "state", nState );
	pcMsg->AddString( "reason", nState == INIT_STATE_FAILED ? "restarted 2 times in 60 s" : "" );
	pcMsg->AddInt32( "pid", nPid );
	pcMsg->AddInt32( "restarts", 2 );
	pcMsg->AddInt32( "last_exit", -9 );
	pcMsg->AddString( "description", std::string( "the " ) + pzName );
	pcMsg->AddString( "type", "simple" );
	pcMsg->AddString( "control", "admin" );
	pcMsg->AddString( "restart", "on-failure" );
	pcMsg->AddString( "log", "file:/var/log/x" );
	pcMsg->AddString( "requires", "appserver registrar" );
	pcMsg->AddString( "wants", "" );
	pcMsg->AddBool( "enabled", false );
	pcMsg->AddBool( "wanted", true );
	pcMsg->AddBool( "override", true );
}

TEST( serviceinfo_reads_every_field )
{
	Message cMsg( INIT_LIST_SERVICES );
	add_service( &cMsg, "appserver", INIT_STATE_READY, 12 );
	add_service( &cMsg, "mediaserver", INIT_STATE_FAILED, -1 );
	ServiceInfo s;
	CHECK( s.FromMessage( cMsg, 1 ) );
	CHECK_EQ( s.m_cName, "mediaserver" );
	CHECK_EQ( s.m_nState, (int)ServiceInfo::FAILED );
	CHECK_EQ( std::string( s.GetStateName() ), "failed" );
	CHECK_EQ( s.m_cReason, "restarted 2 times in 60 s" );
	CHECK_EQ( s.m_nPid, -1 );
	CHECK( !s.IsRunning() );
	CHECK_EQ( s.m_nRestarts, 2 );
	CHECK_EQ( s.m_nLastExit, -9 );
	CHECK_EQ( s.m_cDescription, "the mediaserver" );
	CHECK_EQ( s.m_cType, "simple" );
	CHECK_EQ( s.m_cControl, "admin" );
	CHECK_EQ( s.m_cRestart, "on-failure" );
	CHECK_EQ( s.m_cLog, "file:/var/log/x" );
	CHECK_EQ( s.m_cRequires, "appserver registrar" );
	CHECK_EQ( (int)s.GetRequires().size(), 2 );
	CHECK_EQ( (int)s.GetWants().size(), 0 );
	CHECK( !s.m_bEnabled );
	CHECK( s.m_bWanted );
	CHECK( s.m_bOverride );
	CHECK_EQ( s.m_nPort, -1 );				/* only INIT_GET_SERVICE has it */
	CHECK( !s.FromMessage( cMsg, 2 ) );		/* there is no third */
}

TEST( serviceinfo_list )
{
	Message cMsg( INIT_SERVICE_CHANGED );
	add_service( &cMsg, "a", INIT_STATE_READY, 1 );
	add_service( &cMsg, "b", INIT_STATE_STOPPED, -1 );
	add_service( &cMsg, "c", INIT_STATE_DONE, -1 );
	std::vector<ServiceInfo> cList = ServiceInfo::ListFromMessage( cMsg );
	CHECK_EQ( (int)cList.size(), 3 );
	if( cList.size() == 3 )
	{
		CHECK_EQ( cList[0].m_cName, "a" );
		CHECK_EQ( cList[2].m_nState, (int)ServiceInfo::DONE );
	}
	CHECK_EQ( (int)ServiceInfo::ListFromMessage( Message() ).size(), 0 );
}

TEST( serviceinfo_get_service_fields )
{
	Message cMsg( INIT_GET_SERVICE );
	add_service( &cMsg, "registrar", INIT_STATE_READY, 40 );
	cMsg.AddInt32( "port", 77 );
	cMsg.AddString( "exec", "/system/servers/registrar" );
	cMsg.AddString( "file", "/system/config/services/registrar" );
	cMsg.AddString( "override_file", "/system/config/services/local/registrar" );
	ServiceInfo s;
	CHECK( s.FromMessage( cMsg ) );
	CHECK_EQ( s.m_nPort, 77 );
	CHECK_EQ( s.m_cExec, "/system/servers/registrar" );
	CHECK_EQ( s.m_cFile, "/system/config/services/registrar" );
	CHECK_EQ( s.m_cOverrideFile, "/system/config/services/local/registrar" );
}

TEST( serviceinfo_partial_update_keeps_the_rest )
{
	ServiceInfo s;
	Message cFull;
	add_service( &cFull, "x", INIT_STATE_READY, 5 );
	s.FromMessage( cFull );
	Message cPart;
	cPart.AddString( "name", "x" );
	cPart.AddInt32( "state", INIT_STATE_STOPPING );
	CHECK( s.FromMessage( cPart ) );
	CHECK_EQ( s.m_nState, (int)ServiceInfo::STOPPING );
	CHECK_EQ( s.m_nPid, 5 );
	CHECK_EQ( s.m_cDescription, "the x" );
}

TEST( serviceinfo_round_trip )
{
	ServiceInfo a;
	a.m_cName = "example";
	a.m_cDescription = "Example server";
	a.m_cType = "simple";
	a.m_cControl = "user";
	a.m_cRestart = "always";
	a.m_cLog = "inherit";
	a.m_cRequires = "appserver";
	a.m_cWants = "registrar mediaserver";
	a.m_cReason = "waiting for appserver";
	a.m_nState = ServiceInfo::WAITING;
	a.m_nPid = 99;
	a.m_nRestarts = 4;
	a.m_nLastExit = 75;
	a.m_bEnabled = false;
	a.m_bWanted = true;
	a.m_bOverride = true;
	a.m_nPort = 12;
	a.m_cExec = "/system/servers/example_server";
	a.m_cFile = "/system/config/services/example";
	a.m_cOverrideFile = "/system/config/services/local/example";
	Message cMsg;
	a.ToMessage( &cMsg, true );
	ServiceInfo b;
	CHECK( b.FromMessage( cMsg ) );
	CHECK_EQ( b.m_cName, a.m_cName );
	CHECK_EQ( b.m_cDescription, a.m_cDescription );
	CHECK_EQ( b.m_cType, a.m_cType );
	CHECK_EQ( b.m_cControl, a.m_cControl );
	CHECK_EQ( b.m_cRestart, a.m_cRestart );
	CHECK_EQ( b.m_cLog, a.m_cLog );
	CHECK_EQ( b.m_cRequires, a.m_cRequires );
	CHECK_EQ( b.m_cWants, a.m_cWants );
	CHECK_EQ( b.m_cReason, a.m_cReason );
	CHECK_EQ( b.m_nState, a.m_nState );
	CHECK_EQ( b.m_nPid, a.m_nPid );
	CHECK_EQ( b.m_nRestarts, a.m_nRestarts );
	CHECK_EQ( b.m_nLastExit, a.m_nLastExit );
	CHECK_EQ( b.m_bEnabled, a.m_bEnabled );
	CHECK_EQ( b.m_bWanted, a.m_bWanted );
	CHECK_EQ( b.m_bOverride, a.m_bOverride );
	CHECK_EQ( b.m_nPort, a.m_nPort );
	CHECK_EQ( b.m_cExec, a.m_cExec );
	CHECK_EQ( b.m_cFile, a.m_cFile );
	CHECK_EQ( b.m_cOverrideFile, a.m_cOverrideFile );

	/* without bFull: none of GetService()'s own fields */
	Message cShort;
	a.ToMessage( &cShort );
	ServiceInfo c;
	c.FromMessage( cShort );
	CHECK_EQ( c.m_nPort, -1 );
	CHECK_EQ( c.m_cExec, "" );
}

TEST( serviceinfo_state_names_match_init )
{
	for( int i = -1; i <= 8; i++ )
		CHECK_EQ( std::string( ServiceInfo::StateName( i ) ), std::string( init_state_name( i ) ) );
	CHECK_EQ( (int)ServiceInfo::READY, (int)INIT_STATE_READY );
	CHECK_EQ( (int)ServiceInfo::FAILED, (int)INIT_STATE_FAILED );
}
