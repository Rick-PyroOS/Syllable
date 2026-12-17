/** \file servers/libserver/protocol.h
 *  \brief init_server's protocol: M_SERVER_READY, the INIT_* requests,
 *  live updates, shutdown and the service states.
 *  \ingroup libserver_protocol
 *
 *  libserver: the protocol between init_server, the servers it starts and
 *  the programs that control them (the service command, later the Services
 *  app).  See docs/init-server-design (project notes) Section 2.7.
 *
 *  The server control codes (M_SERVER_PING, M_SERVER_QUIT, ...) are the ones
 *  in <syllable/messages.h>; this header adds M_SERVER_READY and init's own
 *  requests.
 *
 *  \sa \ref init_protocol, os::ServiceManager (the client side)
 */
#ifndef __F_SERVERS_LIBSERVER_PROTOCOL_H__
#define __F_SERVERS_LIBSERVER_PROTOCOL_H__

#include <syllable/messages.h>

/** init's public port.  os::Looper names its port "l:" + the looper name. */
#define INIT_SERVER_NAME	"init_server"
#define INIT_SERVER_PORT	"l:init_server"

/** Set by init in every service's environment: the service's name. */
#define INIT_SERVICE_ENV	"INIT_SERVICE"
/** ... and the pid init started it with (getpid() in the child, decimal).
   The environment is inherited, so every program a service starts (every
   application the user runs from the desktop, say) has INIT_SERVICE
   too; this tells the service itself from its children
   (os::ServerLog, libsyslog). */
#define INIT_SERVICE_PID_ENV	"INIT_SERVICE_PID"
/** ... and the port of the supervisor that started it, when it isn't init:
   "l:loginserver" for a session service.  A server's M_SERVER_READY goes
   there (os::server_ready()); unset, it goes to l:init_server. */
#define INIT_SUPERVISOR_ENV	"INIT_SUPERVISOR"

/** Where the service files are */
#define INIT_SERVICE_DIR	"/system/config/services"
#define INIT_SERVICE_LOCAL_DIR	"/system/config/services/local"

/** User servers (os::ServerCore::PER_USER): one per logged-in user, run as
   that user (Section 2.15 of the init-server design).
   - Their port is "l:<name>:<uid>" (port names are system-wide, so two
     users' servers can't share one).  The server's looper is named
     "<name>:<uid>" to get it; os::ServerLink finds it the same way.
   - Their service files are in SESSION_SERVICE_DIR (shipped:
     syllable_server( ... SESSION )) and $HOME/SESSION_USER_SERVICE_DIR (the
     user's own).  Nothing reads them yet: loginserver will (M6a).
   - Their default config file is $HOME/SERVER_USER_CONFIG_DIR/<name>. */
#define SERVER_USER_PORT_FORMAT		"l:%s:%d"
#define SESSION_SERVICE_DIR			"/system/config/session"
#define SESSION_USER_SERVICE_DIR	"Settings/Session"
#define SERVER_USER_CONFIG_DIR		"Settings"

enum
{
	/** A service to init: "I'm up."  Fields: "name" (string), "port" (int32,
	   the port the service answers on, or -1), "pid" (int32), and from
	   libserver's os::Server and os::GuiServer "server_core" (bool, true):
	   it handles every control message (os::ServerCore), so init sends it
	   M_SERVER_SAVE_USER_CONFIG and M_SYSTEM_SHUTDOWN at a logout or
	   shutdown.  No reply. */
	M_SERVER_READY = 2000000100,

	/** Requests to l:init_server.  Every reply has "error" (int32, 0 or a
	   negative errno) and, on error, "reason" (string). */
	INIT_LIST_SERVICES = 2000000200,	/**< reply: the service fields below, one of each per service, in start order */
	INIT_GET_SERVICE,					/**< "name" -> the service fields below, plus "port", "exec", "file" */
	INIT_START_SERVICE,					/**< "name" */
	INIT_STOP_SERVICE,					/**< "name", optional "with_dependents" (bool).  -EBUSY when
										   running services require it: "dependents" (string, space separated) */
	INIT_RESTART_SERVICE,				/**< "name" */
	INIT_GET_ORDER,						/**< reply: "name", in start order */

	/** Live updates.  Send INIT_WATCH with a reply handler
	   (Messenger::SendMessage( &cMsg, pcHandler )): init replies to it, then
	   sends that handler an INIT_SERVICE_CHANGED with every service (a
	   snapshot, "snapshot" = true) and one whenever a service's fields change.
	   Init drops a watcher whose port is gone or full.  INIT_UNWATCH, sent with
	   the same reply handler, stops it. */
	INIT_WATCH,
	INIT_UNWATCH,
	/** "name", "enabled" (bool) and/or "restart" (string: always, on-failure,
	   never).  Writes them to the service's override file in
	   INIT_SERVICE_LOCAL_DIR (never the shipped file).  -EPERM for control =
	   system.  Reply: "file" (the override written) and "note": what takes
	   effect when ("enabled" at the next boot, "restart" from the next start). */
	INIT_SET_SERVICE_OPTION,
	/** From init to a watcher, no reply: the service fields below, one of each
	   per changed service; "snapshot" (bool) on the first one */
	INIT_SERVICE_CHANGED,

	/** Who is logged in, from the program that runs the session
	   (loginserver; dlogin under the old boot): "user" (string; "" or none:
	   nobody), "uid", "gid" (int32), "home" (string), and "manager"
	   (string, optional): the session manager's port, LOGIN_SERVER_PORT.
	   With no manager init sends the user's M_SERVER_SAVE_USER_CONFIG to
	   the servers at a logout or shutdown.  With one, init sends the
	   manager INIT_SESSION_ENDING when the logout or shutdown begins and
	   leaves the user's config to it.  Reply: none but "error". */
	INIT_SET_SESSION,
	/** Reply: "user" ("" for nobody), "uid", "gid", "home", "manager", and
	   "shutdown" (int32): the logout or shutdown under way
	   (INIT_SHUTDOWN_*), or -1 */
	INIT_GET_SESSION,

	/** The log records init keeps (the last 64 KB of each service's output,
	   and its own lines, tag "init"; <servers/libserver/log.h>): "name"
	   (string: a service or tag; "" for every one), optional "after"
	   (int64: only records numbered after it), "tail" (int32: only the last
	   N), "max_bytes" (int32, at most and by default SYSLOG_MAX_BATCH).
	   Reply, oldest first: per record "seq", "time" (int64), "level", "pid"
	   (int32), "tag", "text" (strings); "more" (bool: ask again with "after"
	   the last "seq"), "last_seq" (int64: the newest record of any tag),
	   "lost" (int64: records that left init's buffer before syslogserver
	   had them), "reader" ("select" or "polling": how init reads the
	   pipes), and for a service its "log" setting.  -ENOENT for a name init
	   has neither a service nor records for. */
	INIT_GET_LOG,

	/** From init to the session manager (INIT_SET_SESSION's "manager"), no
	   reply: a logout or shutdown has begun, "action" (int32,
	   INIT_SHUTDOWN_*).  The appserver is closing the applications; the
	   manager stops restarting the session's services, stops them once the
	   desktop has gone, and saves the user's config. */
	INIT_SESSION_ENDING,

	/** init's own internal timer and child messages (not for clients) */
	INIT_PRIVATE_FIRST = 2000000300
};

/** loginserver: authentication, the session, and each user's session
   services (Sections 2.14 and 2.15 of the init-server design).  dlogin is
   its login window.  Its port also answers INIT_LIST_SERVICES,
   INIT_GET_SERVICE, INIT_START_SERVICE, INIT_STOP_SERVICE and
   INIT_RESTART_SERVICE for the session services, with init's fields (the
   names are the service files' in SESSION_SERVICE_DIR and the user's
   SESSION_USER_SERVICE_DIR).  INIT_GET_SERVICE takes an optional "uid"
   (int32): -ENOENT when that user isn't the one logged in. */
#define LOGIN_SERVER_NAME	"loginserver"
#define LOGIN_SERVER_PORT	"l:loginserver"

enum
{
	/** From the login window: "user", "password" (strings).  Reply
	   "error": 0 (the session is starting: the window should go), -ENOENT
	   (no such user), -EACCES (wrong password), -EBUSY (a session is
	   already running or ending); "reason" (string) on error. */
	LOGIN_AUTHENTICATE = 2000000600,
	/** Reply: "user" ("" for nobody), "uid", "gid", "home", "state" (int32,
	   login_session_state) */
	LOGIN_GET_SESSION
};

/** Where the session is (LOGIN_GET_SESSION) */
enum login_session_state
{
	LOGIN_STATE_NONE = 0,		/**< nobody logged in: the login window is up */
	LOGIN_STATE_STARTING,		/**< logging in: the servers are loading the user's settings */
	LOGIN_STATE_ACTIVE,			/**< the session services are running */
	LOGIN_STATE_ENDING			/**< logging out: stopping them, saving the user's settings */
};

/** M_SYSTEM_SHUTDOWN (<syllable/messages.h>) to l:init_server ends the session
   and, for a power off or reboot, stops every service in reverse dependency
   order, syncs and powers off or reboots.  Fields:
     "action" (int32): one of these (the numbers shutdown.cpp and the Dock
       have always sent the appserver in DR_CLOSE_WINDOWS);
     "close_timeout" (int32, seconds, optional, 1-300, default
       INIT_CLOSE_TIMEOUT): how long the applications get to close;
     "wait" (bool, optional, logout only): reply when the session has ended,
       with "still_open" (strings: the applications that hadn't closed in
       time).  Otherwise init replies at once.
   Reply "error": 0, -EINVAL (no such action) or -EALREADY (a shutdown or
   logout is already under way: the first one goes on as asked).
   init sends M_SYSTEM_SHUTDOWN with the same "action" on to the services
   that handle it (M_SERVER_READY's "server_core"), as a notice. */
enum
{
	INIT_SHUTDOWN_LOGOUT = 0,
	INIT_SHUTDOWN_POWEROFF = 1,
	INIT_SHUTDOWN_REBOOT = 2
};
enum
{
	INIT_CLOSE_TIMEOUT = 30,			/**< seconds the applications get by default */
	INIT_SHUTDOWN_DEADLINE = 60			/**< seconds after which init powers off or reboots anyway */
};

/* The service fields in INIT_LIST_SERVICES, INIT_GET_SERVICE and
   INIT_SERVICE_CHANGED:
     "name", "description", "type" (simple, oneshot), "control" (system,
     admin, user), "restart" (the configured policy), "log" (syslog, none,
     file:PATH; inherit is syslog), "requires", "wants" (space separated:
     every service wants the log server, syslogserver) and "reason" (why it is
     waiting or failed): strings;
     "state" (init_service_state), "pid" (-1: none), "restarts",
     "last_exit" (exit status, or -signal): int32;
     "enabled", "wanted" (init is keeping it running), "override" (it has a
     file in INIT_SERVICE_LOCAL_DIR): bool */

/** Service states, as INIT_LIST_SERVICES and INIT_GET_SERVICE report them */
enum init_service_state
{
	INIT_STATE_STOPPED = 0,		/**< not running, not wanted */
	INIT_STATE_WAITING,			/**< wanted, waiting for a dependency or a restart delay */
	INIT_STATE_STARTING,		/**< running, not ready yet */
	INIT_STATE_READY,			/**< running and ready */
	INIT_STATE_STOPPING,		/**< asked to stop, not exited yet */
	INIT_STATE_DONE,			/**< a one-shot service that finished successfully */
	INIT_STATE_FAILED			/**< gave up: start failed, or too many restarts */
};

#ifdef __cplusplus
extern "C" {
#endif

/** The state's name ("ready", "failed", ...) */
const char *init_state_name( int nState );

#ifdef __cplusplus
}
#endif

#endif /* __F_SERVERS_LIBSERVER_PROTOCOL_H__ */
