/*
 *  libserver: the decisions behind stopping services and shutting down
 *  (M_SYSTEM_SHUTDOWN): what a request may do, how a stop escalates from
 *  asking to SIGKILL, and which services the shutdown stops next.  Plain
 *  functions with the time passed in and no system calls, so init's unit
 *  tests (servers/init/tests/unit) run them on the host.  os::Supervisor
 *  and init_server.cpp send the messages and signals.
 */
#ifndef __F_SERVERS_LIBSERVER_SERVICESHUTDOWN_H__
#define __F_SERVERS_LIBSERVER_SERVICESHUTDOWN_H__

#include <string>
#include <vector>
#include <servers/libserver/service.h>

/* What a stopping service was sent last (Service::m_nStopStage) */
enum
{
	INIT_STOP_NONE = 0,
	INIT_STOP_QUIT,				/* M_SERVER_QUIT (stop = message, and it has a port) */
	INIT_STOP_TERM,				/* SIGTERM to its main thread */
	INIT_STOP_KILL				/* SIGKILL to its process group */
};

/* How long a service gets after SIGTERM that followed an unanswered
   M_SERVER_QUIT, before SIGKILL (a service stopped by signal gets its
   stop_timeout after the SIGTERM instead) */
static const bigtime_t INIT_TERM_GRACE = 2000000;
/* How often SIGKILL is sent again while a killed service hasn't gone */
static const bigtime_t INIT_KILL_AGAIN = 5000000;

/* A stop has begun: bQuitSent says M_SERVER_QUIT went out (otherwise the
   caller sent SIGTERM).  Sets the stage and the deadline (stop_timeout). */
void init_stop_begin( Service *pcService, bool bQuitSent, bigtime_t nNow );

/* A stopping service is past its deadline: what to send now, with the
   stage and the deadline moved on.  QUIT -> TERM (INIT_TERM_GRACE), TERM ->
   KILL, KILL -> KILL again (INIT_KILL_AGAIN). */
int init_stop_escalate( Service *pcService, bigtime_t nNow );

/* M_SYSTEM_SHUTDOWN: 0, -EINVAL for an unknown action, -EALREADY when a
   shutdown or logout (nRunning >= 0, its action) is under way.  A second
   request is refused even when it asks for more (a power off during a
   logout): the caller can ask again once the logout is over. */
int init_check_shutdown( int nAction, int nRunning, std::string *pcReason );

/* "logout", "power off", "reboot" */
const char *init_shutdown_name( int nAction );

/* The "close_timeout" a request asked for (seconds, nAsked <= 0: none), as
   init uses it: 1 to 300, default INIT_CLOSE_TIMEOUT */
int init_close_timeout( int nAsked );

/* The services the shutdown can stop now, in reverse start order (cOrder is
   the start order): running (a pid), not already stopping, and with no
   running service that requires or wants them.  A finished oneshot has no
   pid, so it is skipped and holds nothing up.  If nothing is running but
   stopping, every running service is returned (a dependency loop must not
   hold the shutdown). */
std::vector<Service *> init_shutdown_next( const ServiceMap &cServices, const std::vector<std::string> &cOrder );

/* The running services (a pid), in reverse start order */
std::vector<Service *> init_still_running( const ServiceMap &cServices, const std::vector<std::string> &cOrder );

#endif /* __F_SERVERS_LIBSERVER_SERVICESHUTDOWN_H__ */
