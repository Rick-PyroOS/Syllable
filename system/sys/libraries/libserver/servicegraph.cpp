/*
 *  libserver: the dependency graph of supervised services (see <servers/libserver/servicegraph.h>)
 */
#include <servers/libserver/protocol.h>
#include <servers/libserver/servicegraph.h>

bool init_contains( const std::vector<std::string> &cList, const std::string &cItem )
{
	for( size_t i = 0; i < cList.size(); i++ )
		if( cList[i] == cItem )
			return true;
	return false;
}

std::string init_join( const std::vector<std::string> &cList )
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

/* Depth-first, 0 new, 1 visiting (on cPath), 2 done.  A dependency that
   is being visited closes a cycle: it is recorded and otherwise skipped, so
   the services before it on the path (those that only lead into the cycle)
   are still ordered after all of their dependencies. */
static void visit( const ServiceMap &cServices, std::map<std::string, int> &cMark, std::vector<std::string> &cOrder,
				   const std::string &cName, std::vector<std::string> &cPath,
				   std::vector<std::vector<std::string> > *pcCycles )
{
	ServiceMap::const_iterator i = cServices.find( cName );
	if( i == cServices.end() )
		return;		/* missing: handled when it's needed */
	int &nMark = cMark[cName];
	if( nMark == 2 )
		return;
	if( nMark == 1 )
	{
		if( pcCycles != NULL )
		{
			std::vector<std::string>::iterator iStart = cPath.begin();
			while( *iStart != cName )
				++iStart;
			std::vector<std::string> cCycle( iStart, cPath.end() );
			cCycle.push_back( cName );
			pcCycles->push_back( cCycle );
		}
		return;
	}
	nMark = 1;
	cPath.push_back( cName );
	std::vector<std::string> cDeps = i->second->m_cRequires;
	cDeps.insert( cDeps.end(), i->second->m_cWants.begin(), i->second->m_cWants.end() );
	for( size_t j = 0; j < cDeps.size(); j++ )
		visit( cServices, cMark, cOrder, cDeps[j], cPath, pcCycles );
	cPath.pop_back();
	nMark = 2;		/* (std::map references stay valid as it grows) */
	cOrder.push_back( cName );
}

void init_compute_order( const ServiceMap &cServices, std::vector<std::string> *pcOrder,
						 std::vector<std::vector<std::string> > *pcCycles )
{
	pcOrder->clear();
	std::map<std::string, int> cMark;
	for( ServiceMap::const_iterator i = cServices.begin(); i != cServices.end(); ++i )
	{
		std::vector<std::string> cPath;
		visit( cServices, cMark, *pcOrder, i->first, cPath, pcCycles );
	}
}

bool init_dependency_ready( const ServiceMap &cServices, const std::string &cName, std::string *pcWhy, bool bRequired )
{
	ServiceMap::const_iterator i = cServices.find( cName );
	if( i == cServices.end() )
	{
		if( bRequired )
			*pcWhy = "requires " + cName + ", which has no service file";
		return !bRequired;
	}
	const Service *pcDep = i->second;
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

bool init_dependencies_ready( const ServiceMap &cServices, const Service *pcService, std::string *pcWhy )
{
	for( size_t j = 0; j < pcService->m_cRequires.size(); j++ )
		if( !init_dependency_ready( cServices, pcService->m_cRequires[j], pcWhy, true ) )
			return false;
	for( size_t j = 0; j < pcService->m_cWants.size(); j++ )
		if( !init_dependency_ready( cServices, pcService->m_cWants[j], pcWhy, false ) )
			return false;
	return true;
}

std::vector<Service *> init_running_dependents( const ServiceMap &cServices, const std::string &cName )
{
	std::vector<Service *> cList;
	for( ServiceMap::const_iterator i = cServices.begin(); i != cServices.end(); ++i )
	{
		Service *pcDep = i->second;
		if( pcDep->m_nPid >= 0 && init_contains( pcDep->m_cRequires, cName ) )
			cList.push_back( pcDep );
	}
	return cList;
}

std::vector<Service *> init_dependents_to_stop( const ServiceMap &cServices, const std::string &cName )
{
	std::vector<Service *> cRunning = init_running_dependents( cServices, cName ), cList;
	for( size_t i = 0; i < cRunning.size(); i++ )
		if( cRunning[i]->m_cType != "oneshot" )
			cList.push_back( cRunning[i] );
	return cList;
}
