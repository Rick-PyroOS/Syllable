/*
 *  libserver: stopping services and shutting down (see <servers/libserver/serviceshutdown.h>)
 */
#include <errno.h>
#include <servers/libserver/protocol.h>
#include <servers/libserver/servicegraph.h>
#include <servers/libserver/serviceshutdown.h>

void init_stop_begin( Service *pcService, bool bQuitSent, bigtime_t nNow )
{
	pcService->m_nStopStage = bQuitSent ? INIT_STOP_QUIT : INIT_STOP_TERM;
	pcService->m_nDeadline = nNow + (bigtime_t)pcService->m_nStopTimeout * 1000000;
}

int init_stop_escalate( Service *pcService, bigtime_t nNow )
{
	if( pcService->m_nStopStage == INIT_STOP_QUIT )
	{
		pcService->m_nStopStage = INIT_STOP_TERM;
		pcService->m_nDeadline = nNow + INIT_TERM_GRACE;
		return INIT_STOP_TERM;
	}
	pcService->m_nStopStage = INIT_STOP_KILL;
	pcService->m_nDeadline = nNow + INIT_KILL_AGAIN;
	return INIT_STOP_KILL;
}

int init_check_shutdown( int nAction, int nRunning, std::string *pcReason )
{
	if( nAction != INIT_SHUTDOWN_LOGOUT && nAction != INIT_SHUTDOWN_POWEROFF && nAction != INIT_SHUTDOWN_REBOOT )
	{
		*pcReason = "no such action (0 logout, 1 power off, 2 reboot)";
		return -EINVAL;
	}
	if( nRunning >= 0 )
	{
		*pcReason = std::string( "a " ) + init_shutdown_name( nRunning ) + " is already under way";
		return -EALREADY;
	}
	return 0;
}

const char *init_shutdown_name( int nAction )
{
	switch( nAction )
	{
		case INIT_SHUTDOWN_LOGOUT:
			return "logout";
		case INIT_SHUTDOWN_POWEROFF:
			return "power off";
		case INIT_SHUTDOWN_REBOOT:
			return "reboot";
	}
	return "shutdown";
}

int init_close_timeout( int nAsked )
{
	if( nAsked <= 0 )
		return INIT_CLOSE_TIMEOUT;
	return nAsked > 300 ? 300 : nAsked;
}

/* Does a running service require or want cName? */
static bool needed_by_running( const ServiceMap &cServices, const std::string &cName )
{
	for( ServiceMap::const_iterator i = cServices.begin(); i != cServices.end(); ++i )
	{
		const Service *pcOther = i->second;
		if( pcOther->m_nPid < 0 || pcOther->m_cName == cName )
			continue;
		if( init_contains( pcOther->m_cRequires, cName ) || init_contains( pcOther->m_cWants, cName ) )
			return true;
	}
	return false;
}

std::vector<Service *> init_still_running( const ServiceMap &cServices, const std::vector<std::string> &cOrder )
{
	std::vector<Service *> cList;
	std::vector<std::string> cNames = cOrder;
	/* services not in the order (none should be) go first */
	for( ServiceMap::const_iterator i = cServices.begin(); i != cServices.end(); ++i )
		if( !init_contains( cNames, i->first ) )
			cNames.push_back( i->first );
	for( size_t n = cNames.size(); n > 0; n-- )
	{
		ServiceMap::const_iterator i = cServices.find( cNames[n - 1] );
		if( i != cServices.end() && i->second->m_nPid >= 0 )
			cList.push_back( i->second );
	}
	return cList;
}

std::vector<Service *> init_shutdown_next( const ServiceMap &cServices, const std::vector<std::string> &cOrder )
{
	std::vector<Service *> cRunning = init_still_running( cServices, cOrder ), cList;
	bool bStopping = false;
	for( size_t i = 0; i < cRunning.size(); i++ )
	{
		Service *pcService = cRunning[i];
		if( pcService->m_nState == INIT_STATE_STOPPING )
		{
			bStopping = true;
			continue;
		}
		if( !needed_by_running( cServices, pcService->m_cName ) )
			cList.push_back( pcService );
	}
	if( cList.empty() && !bStopping )
		return cRunning;		/* a loop: stop them all rather than wait for ever */
	return cList;
}
