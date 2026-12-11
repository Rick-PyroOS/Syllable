/*  libsyllable.so - the highlevel API library for Syllable
 *
 *  os::ServiceInfo (see <util/serviceinfo.h>).  Only os::Message here: init's
 *  unit tests build it on the host with a stand-in os::Message.
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */
#include <util/serviceinfo.h>
#include <servers/libserver/protocol.h>

using namespace os;

/* The states are init's */
typedef char service_state_ready_matches[ (int)ServiceInfo::READY == (int)INIT_STATE_READY ? 1 : -1 ];
typedef char service_state_failed_matches[ (int)ServiceInfo::FAILED == (int)INIT_STATE_FAILED ? 1 : -1 ];
typedef char service_state_stopped_matches[ (int)ServiceInfo::STOPPED == (int)INIT_STATE_STOPPED ? 1 : -1 ];

static std::vector<std::string> split( const std::string &cText )
{
	std::vector<std::string> cList;
	std::string cItem;
	for( size_t i = 0; i <= cText.size(); i++ )
	{
		if( i == cText.size() || cText[i] == ' ' || cText[i] == ',' )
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

ServiceInfo::ServiceInfo()
	: m_nState( STOPPED ), m_nPid( -1 ), m_nRestarts( 0 ), m_nLastExit( 0 ), m_bEnabled( true ),
	  m_bWanted( false ), m_bOverride( false ), m_nPort( -1 )
{
}

const char *ServiceInfo::StateName( int nState )
{
	switch( nState )
	{
		case STOPPED:	return "stopped";
		case WAITING:	return "waiting";
		case STARTING:	return "starting";
		case READY:		return "ready";
		case STOPPING:	return "stopping";
		case DONE:		return "done";
		case FAILED:	return "failed";
	}
	return "unknown";
}

std::vector<std::string> ServiceInfo::GetRequires() const
{
	return split( m_cRequires );
}

std::vector<std::string> ServiceInfo::GetWants() const
{
	return split( m_cWants );
}

bool ServiceInfo::FromMessage( const Message &cMessage, int i )
{
	std::string cName;
	if( cMessage.FindString( "name", &cName, i ) != 0 )
		return false;
	m_cName = cName;
	cMessage.FindString( "description", &m_cDescription, i );
	cMessage.FindString( "type", &m_cType, i );
	cMessage.FindString( "control", &m_cControl, i );
	cMessage.FindString( "restart", &m_cRestart, i );
	cMessage.FindString( "log", &m_cLog, i );
	cMessage.FindString( "requires", &m_cRequires, i );
	cMessage.FindString( "wants", &m_cWants, i );
	cMessage.FindString( "reason", &m_cReason, i );
	int32 nValue;
	if( cMessage.FindInt32( "state", &nValue, i ) == 0 )
		m_nState = nValue;
	if( cMessage.FindInt32( "pid", &nValue, i ) == 0 )
		m_nPid = nValue;
	if( cMessage.FindInt32( "restarts", &nValue, i ) == 0 )
		m_nRestarts = nValue;
	if( cMessage.FindInt32( "last_exit", &nValue, i ) == 0 )
		m_nLastExit = nValue;
	cMessage.FindBool( "enabled", &m_bEnabled, i );
	cMessage.FindBool( "wanted", &m_bWanted, i );
	cMessage.FindBool( "override", &m_bOverride, i );
	/* GetService()'s; one service per reply, so always index i */
	if( cMessage.FindInt32( "port", &nValue, i ) == 0 )
		m_nPort = nValue;
	cMessage.FindString( "exec", &m_cExec, i );
	cMessage.FindString( "file", &m_cFile, i );
	cMessage.FindString( "override_file", &m_cOverrideFile, i );
	return true;
}

void ServiceInfo::ToMessage( Message *pcMsg, bool bFull ) const
{
	/* the order init's AddFields() uses */
	pcMsg->AddString( "name", m_cName );
	pcMsg->AddInt32( "state", m_nState );
	pcMsg->AddString( "reason", m_cReason );
	pcMsg->AddInt32( "pid", m_nPid );
	pcMsg->AddInt32( "restarts", m_nRestarts );
	pcMsg->AddInt32( "last_exit", m_nLastExit );
	pcMsg->AddString( "description", m_cDescription );
	pcMsg->AddString( "type", m_cType );
	pcMsg->AddString( "control", m_cControl );
	pcMsg->AddString( "restart", m_cRestart );
	pcMsg->AddString( "log", m_cLog );
	pcMsg->AddString( "requires", m_cRequires );
	pcMsg->AddString( "wants", m_cWants );
	pcMsg->AddBool( "enabled", m_bEnabled );
	pcMsg->AddBool( "wanted", m_bWanted );
	pcMsg->AddBool( "override", m_bOverride );
	if( bFull )
	{
		pcMsg->AddInt32( "port", m_nPort );
		pcMsg->AddString( "exec", m_cExec );
		pcMsg->AddString( "file", m_cFile );
		pcMsg->AddString( "override_file", m_cOverrideFile );
	}
}

std::vector<ServiceInfo> ServiceInfo::ListFromMessage( const Message &cMessage )
{
	std::vector<ServiceInfo> cList;
	for( int i = 0;; i++ )
	{
		ServiceInfo cInfo;
		if( !cInfo.FromMessage( cMessage, i ) )
			break;
		cList.push_back( cInfo );
	}
	return cList;
}
