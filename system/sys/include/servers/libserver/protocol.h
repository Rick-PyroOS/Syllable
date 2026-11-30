/*
 *  libserver: the protocol between init_server, the servers it starts and
 *  the programs that control them (the service command, later the Services
 *  app).  See docs/init-server-design (project notes) Section 2.7.
 *
 *  The server control codes (M_SERVER_PING, M_SERVER_QUIT, ...) are the ones
 *  in <syllable/messages.h>; this header adds M_SERVER_READY and init's own
 *  requests.
 */
#ifndef __F_SERVERS_LIBSERVER_PROTOCOL_H__
#define __F_SERVERS_LIBSERVER_PROTOCOL_H__

#include <syllable/messages.h>

/* init's public port.  os::Looper names its port "l:" + the looper name. */
#define INIT_SERVER_NAME	"init_server"
#define INIT_SERVER_PORT	"l:init_server"

/* Set by init in every service's environment: the service's name. */
#define INIT_SERVICE_ENV	"INIT_SERVICE"

/* Where the service files are */
#define INIT_SERVICE_DIR	"/system/config/services"
#define INIT_SERVICE_LOCAL_DIR	"/system/config/services/local"

enum
{
	/* A service to init: "I'm up."  Fields: "name" (string), "port" (int32,
	   the port the service answers on, or -1), "pid" (int32). No reply. */
	M_SERVER_READY = 2000000100,

	/* Requests to l:init_server.  Every reply has "error" (int32, 0 or a
	   negative errno) and, on error, "reason" (string). */
	INIT_LIST_SERVICES = 2000000200,	/* reply: the service fields below, one of each per service, in start order */
	INIT_GET_SERVICE,					/* "name" -> the service fields below, plus "port", "exec", "file" */
	INIT_START_SERVICE,					/* "name" */
	INIT_STOP_SERVICE,					/* "name", optional "with_dependents" (bool).  -EBUSY when
										   running services require it: "dependents" (string, space separated) */
	INIT_RESTART_SERVICE,				/* "name" */
	INIT_GET_ORDER,						/* reply: "name", in start order */

	/* Live updates.  Send INIT_WATCH with a reply handler
	   (Messenger::SendMessage( &cMsg, pcHandler )): init replies to it, then
	   sends that handler an INIT_SERVICE_CHANGED with every service (a
	   snapshot, "snapshot" = true) and one whenever a service's fields change.
	   Init drops a watcher whose port is gone or full.  INIT_UNWATCH, sent with
	   the same reply handler, stops it. */
	INIT_WATCH,
	INIT_UNWATCH,
	/* "name", "enabled" (bool) and/or "restart" (string: always, on-failure,
	   never).  Writes them to the service's override file in
	   INIT_SERVICE_LOCAL_DIR (never the shipped file).  -EPERM for control =
	   system.  Reply: "file" (the override written) and "note": what takes
	   effect when ("enabled" at the next boot, "restart" from the next start). */
	INIT_SET_SERVICE_OPTION,
	/* From init to a watcher, no reply: the service fields below, one of each
	   per changed service; "snapshot" (bool) on the first one */
	INIT_SERVICE_CHANGED,

	/* init's own internal timer and child messages (not for clients) */
	INIT_PRIVATE_FIRST = 2000000300
};

/* The service fields in INIT_LIST_SERVICES, INIT_GET_SERVICE and
   INIT_SERVICE_CHANGED:
     "name", "description", "type" (simple, oneshot), "control" (system,
     admin, user), "restart" (the configured policy), "log" (inherit, none,
     file:PATH), "requires", "wants" (space separated) and "reason" (why it is
     waiting or failed): strings;
     "state" (init_service_state), "pid" (-1: none), "restarts",
     "last_exit" (exit status, or -signal): int32;
     "enabled", "wanted" (init is keeping it running), "override" (it has a
     file in INIT_SERVICE_LOCAL_DIR): bool */

/* Service states, as INIT_LIST_SERVICES and INIT_GET_SERVICE report them */
enum init_service_state
{
	INIT_STATE_STOPPED = 0,		/* not running, not wanted */
	INIT_STATE_WAITING,			/* wanted, waiting for a dependency or a restart delay */
	INIT_STATE_STARTING,		/* running, not ready yet */
	INIT_STATE_READY,			/* running and ready */
	INIT_STATE_STOPPING,		/* asked to stop, not exited yet */
	INIT_STATE_DONE,			/* a one-shot service that finished successfully */
	INIT_STATE_FAILED			/* gave up: start failed, or too many restarts */
};

#ifdef __cplusplus
extern "C" {
#endif

/* The state's name ("ready", "failed", ...) */
const char *init_state_name( int nState );

#ifdef __cplusplus
}
#endif

#endif /* __F_SERVERS_LIBSERVER_PROTOCOL_H__ */
