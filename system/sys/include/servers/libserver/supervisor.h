/** \file servers/libserver/supervisor.h
 *  \brief os::Supervisor: starts services in dependency order, restarts them
 *  when they exit, and stops them.
 *  \ingroup libserver
 *
 *  libserver: the supervision code init_server was the first to have, here
 *  so that every supervisor shares one implementation (design doc Sections
 *  2.14 and 2.15): init_server for the system services, loginserver for each
 *  user's session services.  What the service files say and what happens
 *  when a service exits are the plain functions in servicepolicy.h,
 *  servicegraph.h and serviceshutdown.h; this class does the rest:
 *
 *  - Start(): fork, the child's environment (INIT_SERVICE, INIT_SERVICE_PID,
 *    INIT_SUPERVISOR, SERVER_DEBUG), its output (log = none, file:PATH, or
 *    inherited), its own process group, then exec;
 *  - Tick() (every 100 ms, from the thread that forked them: Syllable's
 *    wait4() only sees the calling thread's children): reaps the children,
 *    finds the ones waitpid() missed, kills a service that doesn't get ready
 *    in time, moves a stop on from M_SERVER_QUIT to SIGTERM to SIGKILL, and
 *    starts whatever can start;
 *  - Stop(), StopNext() (the shutdown order), MarkReady(), the requests.
 *
 *  A supervisor derives from it and implements Now() and SendQuit(); the
 *  other hooks are optional.  The hooks run on the supervisor's thread,
 *  except InChild() and ChildOutput(), which run in the forked child.
 *
 *  The unit tests (servers/init/tests/unit/test_supervisor.cpp) run it on
 *  the host with real child processes.
 */
#ifndef __F_SERVERS_LIBSERVER_SUPERVISOR_H__
#define __F_SERVERS_LIBSERVER_SUPERVISOR_H__

#include <string>
#include <vector>
#include <sys/types.h>
#include <atheos/types.h>
#include <servers/libserver/service.h>

namespace os
{

class Message;

/** Starts services, keeps them running and stops them.
 *  \ingroup libserver
 *  \sa <servers/libserver/supervisor.h> */
class Supervisor
{
public:
	/** \param cPort the supervisor's port name, for the children's
	 *  INIT_SUPERVISOR (protocol.h): where their M_SERVER_READY goes.  ""
	 *  for init_server (the default, l:init_server). */
	Supervisor( const std::string &cPort = "" );
	virtual ~Supervisor();

	/** \name The services */
	/** @{ */
	/** Takes pcService (it deletes it).  Call ComputeOrder() when done adding. */
	void AddService( Service *pcService );
	/** Forgets every service that isn't running (pid -1); returns how many
	 *  are left because they still run. */
	int DeleteStoppedServices();
	Service *Find( const std::string &cName );
	Service *FindPid( pid_t nPid );
	/** The start order (init_compute_order()).  The services in a cycle
	 *  are marked failed; the rest still start. */
	void ComputeOrder();
	const std::vector<std::string> &GetOrder() const { return m_cOrder; }
	/** The running services (a pid), last started first */
	std::vector<Service *> GetRunning();
	/** @} */

	/** Reap(), CheckTimers(), Evaluate().  Call it every 100 ms or so from
	 *  the thread that called Start() (the one children are reaped from). */
	void Tick();
	/** Starts every wanted service whose dependencies are ready */
	void Evaluate();
	/** Reaps the children that have exited */
	void Reap();
	/** Readiness (ready = port:NAME), ready and stop timeouts, and children
	 *  waitpid() didn't report */
	void CheckTimers();

	/** fork() and exec() it.  false: it didn't start (state failed, or a
	 *  retry in a second if fork() failed). */
	bool Start( Service *pcService );
	/** M_SERVER_QUIT (stop = message, and it has a port: SendQuit()),
	 *  else SIGTERM; CheckTimers() escalates.  Stops its dependents first. */
	void Stop( Service *pcService, const char *pzWhy );
	/** Stops the running services that require it (not oneshots).  They stay
	 *  wanted, so they start again when it's back. */
	void StopDependents( Service *pcService, const char *pzWhy );
	/** The service is up: ready, then Evaluate() (what waited for it) */
	void MarkReady( Service *pcService, port_id hPort );
	/** M_SERVER_READY's fields.  false (and nothing done) when no service
	 *  has that name, or it has another pid. */
	bool HandleReady( const std::string &cName, port_id hPort, pid_t nPid, bool bServerCore );
	void SetState( Service *pcService, int nState, const std::string &cReason = "" );

	/** \name Requests
	 *  INIT_START_SERVICE, INIT_STOP_SERVICE and INIT_RESTART_SERVICE: 0, or
	 *  a negative errno with *pcReason (servicepolicy.h says which). */
	/** @{ */
	int RequestStart( Service *pcService, std::string *pcReason );
	int RequestStop( Service *pcService, bool bWithDependents, std::vector<std::string> *pcDependents,
					 std::string *pcReason );
	int RequestRestart( Service *pcService );
	/** @} */

	/** \name Ending
	 *  A logout or shutdown: StopWanting() so that nothing starts or
	 *  restarts any more, then StopNext() each tick until it returns
	 *  nothing (every service has gone). */
	/** @{ */
	void StopWanting( const char *pzWhy );
	/** Stops the services that can stop now (init_shutdown_next(): nothing
	 *  running requires or wants them), last started first.  Returns the
	 *  services still running. */
	std::vector<Service *> StopNext( const char *pzWhy );
	/** @} */

	/** The service fields of INIT_LIST_SERVICES (bFull false) and
	 *  INIT_GET_SERVICE (bFull: also "port", "exec", "file",
	 *  "override_file" and "server_core"), as protocol.h lists them */
	void AddFields( Message *pcMsg, Service *pcService, bool bFull );
	/** Where a service's local override file goes ("override_file") */
	void SetLocalDir( const std::string &cDir ) { m_cLocalDir = cDir; }
	const std::string &GetLocalDir() const { return m_cLocalDir; }

	/** What LogLine() is given */
	enum { LOG_INFO = 0, LOG_MARK = 1 };

protected:
	/** \name Hooks */
	/** @{ */
	/** The time (get_system_time()) */
	virtual bigtime_t Now() = 0;
	/** Sends M_SERVER_QUIT to pcService->m_hPort without blocking: false
	 *  when it couldn't (the port is full or gone), and SIGTERM goes instead */
	virtual bool SendQuit( Service *pcService ) = 0;
	/** A line about the services: LOG_INFO for the log, LOG_MARK for a state
	 *  change worth a test's eye.  By default: stdout. */
	virtual void LogLine( int nKind, const std::string &cLine );
	/** Changes to the command line, $BOOTMODE say (after the split on spaces) */
	virtual void ExpandArgs( Service *pcService, std::vector<std::string> *pcArgs );
	/** Before fork(): false stops the start (nothing forked) */
	virtual bool BeforeFork( Service *pcService );
	/** fork() failed (after BeforeFork()) */
	virtual void ForkFailed( Service *pcService );
	/** In the child, before its output is set up: true when it has set up
	 *  stdout and stderr itself (log pipes); false for the defaults (log =
	 *  none: /dev/null; file:PATH: that file; else inherited).
	 *  Async-signal-safe calls only. */
	virtual bool ChildOutput( Service *pcService );
	/** In the child, last before exec(): after the environment, the output,
	 *  the process group and chdir( "/" ).  Where loginserver becomes the
	 *  user.  Async-signal-safe calls only, and no return on failure:
	 *  _exit( 127 ). */
	virtual void InChild( Service *pcService );
	/** In the parent, after fork(), before the state changes */
	virtual void AfterFork( Service *pcService, pid_t nPid );
	/** MarkReady(): it's ready, before Evaluate() */
	virtual void ServiceReady( Service *pcService );
	/** Stop(): before M_SERVER_QUIT or SIGTERM goes out */
	virtual void ServiceStopping( Service *pcService );
	/** It has exited (nExit: status, or -signal), before its dependents stop
	 *  and init_decide_exit() decides */
	virtual void ServiceExited( Service *pcService, int nExit );
	/** After the exit decision: its new state is set */
	virtual void ServiceExitDecided( Service *pcService, int nExit );
	/** @} */

	/** A line for LogLine() */
	void Log( int nKind, const char *pzFormat, ... ) __attribute__ ( ( format( printf, 3, 4 ) ) );

	ServiceMap m_cServices;
	std::vector<std::string> m_cOrder;

private:
	void Exited( Service *pcService, int nStatus );
	bool CheckGone( Service *pcService, bigtime_t nNow );

	std::string m_cPort;
	std::string m_cLocalDir;
};

/** Splits a command line on spaces; "double quotes" keep spaces in one argument
 *  \ingroup libserver */
std::vector<std::string> supervisor_split_command( const std::string &cLine );

}

#endif /* __F_SERVERS_LIBSERVER_SUPERVISOR_H__ */
