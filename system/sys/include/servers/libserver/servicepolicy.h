/*
 *  libserver: the decisions a supervisor (init_server, loginserver) makes
 *  about one service: reading its files, what to do when it exits (restart
 *  policy, backoff, restart limit), and which requests it refuses.  Plain
 *  functions with the time passed in and no system calls but file reads and
 *  writes, so init's unit tests (servers/init/tests/unit) run them on the
 *  host.  os::Supervisor (<servers/libserver/supervisor.h>) does the
 *  forking and signalling; the supervisors do the logging and messages.
 */
#ifndef __F_SERVERS_LIBSERVER_SERVICEPOLICY_H__
#define __F_SERVERS_LIBSERVER_SERVICEPOLICY_H__

#include <string>
#include <vector>
#include <servers/libserver/service.h>

/* os::SERVER_EXIT_RESTART (<servers/libserver/server.h>, which needs the
   GUI headers): exit with it to be restarted at once.  supervisor.cpp checks
   that the two agree. */
enum { INIT_EXIT_RESTART = 75 };

/* The longest restart delay (backoff cap) */
static const bigtime_t INIT_MAX_RESTART_DELAY = 30000000;

/* Reads one service: the shipped file cPath (if it exists) and the local
   override cLocalPath on top of it (if that exists).  Returns NULL when the
   service isn't for cBootMode ("boot", a list, default "normal").  Parse
   errors ("PATH line N: what") are added to pcErrors; the lines that parsed
   still count.  Only the file's settings are set (the state is a new
   Service's: stopped, not wanted). */
Service *init_load_service( const std::string &cName, const std::string &cPath, const std::string &cLocalPath,
							const std::string &cBootMode, const std::string &cAppserverPath,
							std::vector<std::string> *pcErrors );

/* Every service in cDir and cLocalDir (a file only in cLocalDir is a
   service of its own), for cBootMode, in the order the directories list
   them. */
std::vector<Service *> init_load_services( const std::string &cDir, const std::string &cLocalDir,
										   const std::string &cBootMode, const std::string &cAppserverPath,
										   std::vector<std::string> *pcErrors );

/* What init does after a service has exited */
struct ExitDecision
{
	int m_nState;				/* the state it goes to */
	std::string m_cReason;
	bool m_bRestart;			/* it starts again at m_nNextStart */
	bigtime_t m_nDelay;			/* in how long */
};

/* nExit: the exit status, or -signal.  bWasStopping: init (or a request)
   stopped it; bWasReady: it was up.  Updates the service's restart
   bookkeeping (wanted, restart times, current delay, restarts, next start).
   - stopped on purpose: waiting if still wanted (a restart), else stopped
   - a oneshot that exited 0: done
   - restart = always, or on-failure and nExit != 0, and still wanted:
     restart, unless it has restarted more than restart_limit times in
     restart_window seconds (then failed); the delay starts at restart_delay
     and doubles up to INIT_MAX_RESTART_DELAY, except that INIT_EXIT_RESTART,
     or a signal to a service that was up (with no backoff running),
     restarts at once
   - otherwise not wanted any more: stopped after exit 0, else failed */
ExitDecision init_decide_exit( Service *pcService, int nExit, bool bWasStopping, bool bWasReady, bigtime_t nNow );

/* A service up (ready) for a minute starts its backoff over.  Returns true
   when it reset it. */
bool init_reset_backoff( Service *pcService, bigtime_t nNow );

/* INIT_START_SERVICE: 0, or -EALREADY (running and not stopping) */
int init_check_start( const Service *pcService, std::string *pcReason );
/* INIT_START_SERVICE and INIT_RESTART_SERVICE: wanted again, the restart
   limit and backoff start over, and a oneshot may run again */
void init_reset_for_start( Service *pcService );
/* INIT_STOP_SERVICE: 0; -EPERM for control = system; -EBUSY when running
   services require it and !bWithDependents (their names in *pcDependents) */
int init_check_stop( const ServiceMap &cServices, const Service *pcService, bool bWithDependents,
					 std::vector<std::string> *pcDependents, std::string *pcReason );
/* INIT_SET_SERVICE_OPTION: 0; -EPERM for control = system; -EINVAL for
   nothing to set or a restart that isn't always, on-failure or never */
int init_check_option( const Service *pcService, bool bHaveEnabled, bool bHaveRestart,
					   const std::string &cRestart, std::string *pcReason );
/* Writes the override file cPath: what it had, with enabled and/or restart
   set.  Returns 0, or -errno with *pcReason.  On success *pcReason is empty,
   or says what in the old file didn't parse (the lines that did are kept). */
int init_write_override( const std::string &cPath, bool bHaveEnabled, bool bEnabled, bool bHaveRestart,
						 const std::string &cRestart, std::string *pcReason );

#endif /* __F_SERVERS_LIBSERVER_SERVICEPOLICY_H__ */
