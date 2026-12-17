/** \file servers/libserver/service.h
 *  \brief One supervised service, as its file describes it and as its
 *  supervisor is running it.
 *  \ingroup libserver
 *
 *  libserver: plain data, shared by the two supervisors (init_server for the
 *  system services, loginserver for each user's session services), the
 *  supervision code (os::Supervisor, <servers/libserver/supervisor.h>) and
 *  the logic in servicegraph.cpp, servicepolicy.cpp and serviceshutdown.cpp
 *  (which init's unit tests, servers/init/tests/unit, build on the host).
 *  The functions keep init's "init_" prefix: they were init's first.
 */
#ifndef __F_SERVERS_LIBSERVER_SERVICE_H__
#define __F_SERVERS_LIBSERVER_SERVICE_H__

#include <string>
#include <vector>
#include <map>
#include <sys/types.h>
#include <atheos/types.h>

struct Service
{
	Service();

	/* From the service file */
	std::string m_cName;
	std::string m_cPath;				/* the file it came from */
	std::string m_cDescription;
	std::string m_cExec;
	std::vector<std::string> m_cRequires;
	std::vector<std::string> m_cWants;
	std::string m_cType;				/* simple, oneshot */
	std::string m_cReady;				/* message, started, port:<name> */
	std::string m_cRestart;				/* always, on-failure, never: what applies to this run */
	std::string m_cRestartSetting;		/* the configured one, applied at the next start */
	std::string m_cStop;				/* message, signal */
	std::string m_cControl;				/* system, admin, user */
	std::string m_cLog;					/* syslog (inherit is the same), none, file:<path> */
	int m_nReadyTimeout;				/* seconds */
	int m_nRestartDelay;				/* seconds, the first delay */
	int m_nRestartLimit;				/* restarts ... */
	int m_nRestartWindow;				/* ... in this many seconds */
	int m_nStopTimeout;					/* seconds */
	bool m_bEnabled;
	bool m_bDisplayServer;				/* the appserver: reset the kernel's port when it exits */
	bool m_bLogServer;					/* syslogserver: everything wants it; it gets init's log records */
	bool m_bDebugToKernel;				/* debug_to_kernel: its dbprintf() lines on the serial port too */
	bool m_bDebug;						/* debug = true: started with SERVER_DEBUG=1 (<servers/libserver/debug.h>) */
	bool m_bProfile;					/* run it with /etc/profile's environment */
	bool m_bOverride;					/* has a file in the local services dir */
	bool m_bEndsSession;				/* ends_session = true (session services: the desktop): when it
										   exits and isn't restarted, loginserver ends the session */

	/* Run-time state */
	int m_nState;
	bool m_bWanted;						/* should be running */
	pid_t m_nPid;
	port_id m_hPort;
	int m_nRestarts;
	int m_nLastExit;					/* exit status, or -signal */
	std::string m_cReason;				/* why it's waiting or failed */
	bigtime_t m_nStartedAt;
	bigtime_t m_nNextStart;				/* restart delay: not before this */
	bigtime_t m_nDeadline;				/* ready or stop timeout */
	bigtime_t m_nCurrentDelay;
	std::vector<bigtime_t> m_cRestartTimes;
	bool m_bKilled;						/* init sent it SIGKILL */
	int m_nStopStage;					/* while stopping: INIT_STOP_QUIT, _TERM or _KILL sent last (shutdown.h) */
	bool m_bServerCore;					/* its M_SERVER_READY said "server_core": it takes user config and shutdown notices */
	bool m_bRan;						/* a oneshot that has run this boot (only a start or restart request runs it again) */
	bigtime_t m_nOrphanSince;			/* main thread gone, other threads left: since when (0: not seen) */
	std::string m_cSentKey;				/* what watchers were last told (see InitServer::Flush()) */
};

/* The services by name */
typedef std::map<std::string, Service *> ServiceMap;

#endif /* __F_SERVERS_LIBSERVER_SERVICE_H__ */
