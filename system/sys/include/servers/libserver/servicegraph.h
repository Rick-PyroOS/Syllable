/*
 *  libserver: the dependency graph of a supervisor's services (requires and
 *  wants).  Plain functions over a ServiceMap, no system calls, so init's
 *  unit tests (servers/init/tests/unit) run them on the host.
 */
#ifndef __F_SERVERS_LIBSERVER_SERVICEGRAPH_H__
#define __F_SERVERS_LIBSERVER_SERVICEGRAPH_H__

#include <string>
#include <vector>
#include <servers/libserver/service.h>

bool init_contains( const std::vector<std::string> &cList, const std::string &cItem );
/* The items with a space between them */
std::string init_join( const std::vector<std::string> &cList );

/* The start order: a depth-first topological sort over requires and wants,
   in name order, so every service comes after what it requires or wants.
   Dependencies with no service are left out (Evaluate() deals with them).
   A cycle doesn't stop the rest: each one found goes into pcCycles (its
   services from the first one round to it again, e.g. "a b a"), for init to
   mark those services failed; the edge that closes it is left out of the
   order.  Services that only lead into a cycle aren't part of it. */
void init_compute_order( const ServiceMap &cServices, std::vector<std::string> *pcOrder,
						 std::vector<std::vector<std::string> > *pcCycles );

/* Can a service that requires (bRequired) or wants cName start, as far as
   cName goes?  A required one must be ready or done; a wanted one only must
   not be on its way (failed, stopped and missing don't hold it up).  *pcWhy
   says why not, or why a wanted one was skipped. */
bool init_dependency_ready( const ServiceMap &cServices, const std::string &cName, std::string *pcWhy, bool bRequired );

/* All of pcService's requires, then its wants (stops at the first that
   isn't ready, with *pcWhy) */
bool init_dependencies_ready( const ServiceMap &cServices, const Service *pcService, std::string *pcWhy );

/* The running services (a pid) that require cName */
std::vector<Service *> init_running_dependents( const ServiceMap &cServices, const std::string &cName );

/* What stopping cName stops with it: its running dependents, less oneshots
   (their requires only order their start; stopping one would run it again) */
std::vector<Service *> init_dependents_to_stop( const ServiceMap &cServices, const std::string &cName );

#endif /* __F_SERVERS_LIBSERVER_SERVICEGRAPH_H__ */
