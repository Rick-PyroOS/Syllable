/*  libsyllable.so - the highlevel API library for Syllable
 *
 *  os::ServerLink: a client's link to one of the system servers.
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */
#ifndef	__F_UTIL_SERVERLINK_H__
#define	__F_UTIL_SERVERLINK_H__

#include <string>
#include <atheos/types.h>
#include <util/message.h>

namespace os
{
#if 0
}
#endif // Fool Emacs auto-indent

class Locker;

/** A client's link to a system server.
 * \ingroup util libserver_client
 * \par Description:
 *	The base of the classes programs use to talk to a server that
 *	init_server runs (os::ServiceManager is one).  It finds the server's
 *	public port, "l:<server>", and sends it requests:
 *
 *	- Connect() waits for the port (up to the connect timeout) while init
 *	  says the service is starting, and says why it can't connect: init
 *	  isn't running, the service is stopped, it failed (with init's reason),
 *	  or it is still starting.
 *	- SendRequest() never hangs on a dead or stuck server: the reply is
 *	  waited for at most the request timeout.  A server that has gone is
 *	  found again (it may have been restarted) and the request sent once
 *	  more, if it can't have got the first one.
 *	- A user server (one per user, os::Server( name, Server::PER_USER ))
 *	  is reached with the PER_USER constructor: the port is
 *	  "l:<server>:<uid>", for the caller's own uid unless SetUid() names
 *	  another (a root system server notifying a user, say).  loginserver
 *	  runs the logged-in user's servers (their session services), so
 *	  Connect() asks it why one is missing, as it asks init for a system
 *	  server, and waits while it is starting; -ENOENT when that user isn't
 *	  logged in.  WatchRestarts() still says -ENOSYS (loginserver doesn't
 *	  take INIT_WATCH yet).
 *	- WatchRestarts() follows the service through init (INIT_WATCH): when
 *	  init restarts it, the link moves to the new port and calls
 *	  Reconnected().  A link that doesn't watch moves when a request finds
 *	  the old port gone (and calls Reconnected() then).
 *
 *	A subclass that is shared by a whole program (one per process, as
 *	os::RegistrarManager is) uses AddRef() and Release() for its static
 *	Get() and Put().
 *
 *	The methods may be called from any thread.  Reconnected() and
 *	ServicesChanged() run on the link's own watch thread or in the thread
 *	whose request noticed the restart.
 * \sa os::ServiceManager
 *****************************************************************************/
class ServerLink
{
public:
	/** cServer: the server's (looper) name, its port is "l:<cServer>".
	   cService: its service name in init, or "" (then nothing is asked of
	   init, and WatchRestarts() can't be used). */
	ServerLink( const std::string &cServer, const std::string &cService = "" );

	/** SYSTEM: the server init runs, "l:<server>".  PER_USER: a user server,
	   "l:<server>:<uid>" (SERVER_USER_PORT_FORMAT) */
	enum Scope { SYSTEM = 0, PER_USER = 1 };
	/** A link to a server of eScope.  nUid: whose (PER_USER only); -1 is the
	   caller's own, getuid().  cService: its session service name for
	   loginserver later; "" for now is fine. */
	ServerLink( const std::string &cServer, const std::string &cService, Scope eScope, int nUid = -1 );
	virtual ~ServerLink();

	Scope GetScope() const;
	/** PER_USER: the uid whose server this links to (SYSTEM: -1) */
	int GetUid() const;
	/** PER_USER: link to another user's server from now on (the next
	   request finds its port).  -EINVAL for a SYSTEM link. */
	status_t SetUid( int nUid );
	/** The port name it looks for: "l:<server>" or "l:<server>:<uid>" */
	std::string GetPortName() const;

	enum { DEFAULT_CONNECT_TIMEOUT = 5000000, DEFAULT_REQUEST_TIMEOUT = 5000000 };
	/** How long Connect() waits for the port, and SendRequest() for a reply */
	void SetTimeouts( bigtime_t nConnect, bigtime_t nRequest );

	/** Finds the server's port, waiting while it is starting.  0, or a
	   negative errno with the reason in *pcReason:
	     -ENOENT     there is no such server (no port, no such service, or
	                 init isn't running)
	     -ECONNREFUSED  init says the service is stopped, done or failed
	     -ETIMEDOUT  init says it is starting, but it wasn't up in time */
	status_t Connect( std::string *pcReason = NULL );
	bool IsConnected() const;
	port_id GetPort() const;

	/** Sends a request and waits for the reply (nTimeout < 0: the request
	   timeout).  Returns 0, a Connect() error, -ETIMEDOUT (no reply in
	   time), -EIO, or the reply's own "error" (int32) if it is negative,
	   with its "reason" (string) in *pcReason. */
	status_t SendRequest( Message *pcRequest, Message *pcReply, std::string *pcReason = NULL, bigtime_t nTimeout = -1 );
	/** Sends a message that has no reply */
	status_t SendMessage( Message *pcMessage, std::string *pcReason = NULL );

	/** Follows the service through init, so a restart is noticed at once
	   (Reconnected()).  Needs a service name. */
	status_t WatchRestarts();

	const std::string &GetServerName() const;
	const std::string &GetServiceName() const;

protected:
	/** The server came back (a new port): state the server kept for this
	   client (registrations, watches) is gone and can be made again here */
	virtual void Reconnected();
	/** Every INIT_SERVICE_CHANGED init sends the link while it watches
	   (StartWatching()), on the link's watch thread.  The default follows
	   the link's own service; call it from an override. */
	virtual void ServicesChanged( Message *pcMessage );

	/** Asks init for live updates (INIT_WATCH), to ServicesChanged() */
	status_t StartWatching( std::string *pcReason = NULL );
	void StopWatching();
	bool IsWatching() const;

	/** Reference counting for a shared link's Get() and Put() */
	void AddRef();
	int Release();			/**< the count left */

	/** One request to init itself (l:init_server), with the timeout.  As
	   SendRequest(). */
	static status_t InitRequest( Message *pcRequest, Message *pcReply, std::string *pcReason, bigtime_t nTimeout );
	/** The same to init_server or loginserver (pzPort: INIT_SERVER_PORT or
	   LOGIN_SERVER_PORT), which answer the same service requests */
	static status_t SupervisorRequest( const char *pzPort, Message *pcRequest, Message *pcReply, std::string *pcReason,
									   bigtime_t nTimeout );

private:
	ServerLink( const ServerLink & );
	ServerLink &operator=( const ServerLink & );

	friend class ServerLinkWatcher;
	void _Changed( Message *pcMessage );
	port_id _Find();
	void _Moved( port_id hNew );

	class Private;
	Private *m;
};

}

#endif	// __F_UTIL_SERVERLINK_H__
