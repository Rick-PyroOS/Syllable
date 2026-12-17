/** \file servers/libserver/server.h
 *  \brief os::Server, SERVER_MAIN() and the helpers any server can use.
 *  \ingroup libserver
 *
 *  libserver: the base every Syllable server is built on.
 *
 *  - os::server_notify_ready() tells init a server is up.  Any server can
 *    call it, whatever its base class (the appserver and the input server
 *    do, before they move to os::Server / os::GuiServer).
 *  - os::server_handle_control() answers init's M_SERVER_PING for any
 *    looper.
 *  - os::Server is an os::Looper with a public port ("l:<name>", or
 *    "l:<name>:<uid>" for a user server, ServerCore::PER_USER) whose
 *    messages go to os::ServerCore (<servers/libserver/servercore.h>) first:
 *    init's control messages, config and user config, with hooks to
 *    override.  os::GuiServer (<servers/libserver/guiserver.h>) is the same
 *    for a server that needs the appserver (an os::Application).
 *  - SERVER_MAIN( Class ) is main() for either kind.
 *
 *  Servers exit on failure and let init restart them: no while(1) loops in
 *  main().  system/sys/servers/example is the template for a new server
 *  (\ref example_server, \ref new_server).
 *
 *  \sa \ref server_lifecycle
 */
#ifndef __F_SERVERS_LIBSERVER_SERVER_H__
#define __F_SERVERS_LIBSERVER_SERVER_H__

#include <stdio.h>
#include <util/looper.h>
#include <util/message.h>
#include <util/string.h>
#include <servers/libserver/protocol.h>
#include <servers/libserver/servercore.h>

namespace os
{

/** Tells init the server is up: sends M_SERVER_READY to l:init_server, or
 *  to the supervisor INIT_SUPERVISOR names (l:loginserver for a session
 *  service).
 *  \ingroup libserver
 *  Does nothing (and returns 0) when the program wasn't started by init (no
 *  INIT_SERVICE in the environment), so a server run by hand still works.
 *  For a server that isn't an os::Server or os::GuiServer (the appserver,
 *  the input server); those call server_ready() through server_main().
 *  \param pzName the service name, or NULL: the INIT_SERVICE name is used.
 *  \param hPort the port the server answers on (-1: none).
 *  \return 0, or a negative error (init's port isn't there). */
status_t server_notify_ready( const char *pzName, port_id hPort );

/** True when init started this program (INIT_SERVICE is set)
 *  \ingroup libserver */
bool server_started_by_init();

/** Replies to M_SERVER_PING, for a looper that isn't an os::Server.
 *  \ingroup libserver
 *  \return true if it was that message. */
bool server_handle_control( Message *pcMessage );

/** A system server: an os::Looper whose messages go to os::ServerCore first.
 *  \ingroup libserver
 *  \par Description:
 *	Its port is public as "l:<name>".  Every message goes to
 *	ServerCore::HandleServerMessage() first (from DispatchMessage()), so
 *	init's control messages (ping, quit, restart, config, user config,
 *	login and shutdown) need no code in the server; the rest reach
 *	HandleMessage().  Override the ServerCore hooks (Init(), SaveState(),
 *	ConfigLoaded(), LoadUserConfig(), ...) for what is the server's own.
 *	main() is SERVER_MAIN( Class ).
 *
 *	A server that needs the appserver (windows, input events) is an
 *	os::GuiServer instead.
 *  \sa os::ServerCore, os::GuiServer, SERVER_MAIN(), \ref server_lifecycle
 */
class Server : public Looper, public ServerCore
{
public:
	/** \param cName the server's name: its looper's, and its port is "l:<cName>".
	 *  \param nPriority the looper thread's priority.
	 *  \param nPortSize how many messages the port holds (a server many
	 *  programs send to without waiting, such as syslogserver, wants more) */
	Server( const String &cName, int nPriority = NORMAL_PRIORITY, int nPortSize = DEFAULT_PORT_SIZE );
	/** A user server (eScope = PER_USER): one per user, for the user it runs
	 *  as (getuid()).  Its port is "l:<cName>:<uid>" and its config
	 *  $HOME/Settings/<cName>; clients find it with
	 *  os::ServerLink( cName, "", ServerLink::PER_USER ).
	 *  \code
	 *  MyServer() : os::Server( "my_server", os::Server::PER_USER ) {}
	 *  \endcode */
	Server( const String &cName, Scope eScope, int nPriority = NORMAL_PRIORITY, int nPortSize = DEFAULT_PORT_SIZE );
	virtual ~Server();

	/** The server's own messages.  ServerCore has had every message first
	 *  (DispatchMessage()); call Server::HandleMessage() for anything you
	 *  don't handle. */
	virtual void HandleMessage( Message *pcMessage );
	/** Hands the message to ServerCore::HandleServerMessage() first */
	virtual void DispatchMessage( Message *pcMessage, Handler *pcHandler );

	/** Only M_SERVER_QUIT, M_SERVER_RESTART or Exit() end a server, not a
	 *  stray M_QUIT */
	virtual bool OkToQuit();

protected:
	virtual void QuitLooper();
};

/** The body of SERVER_MAIN(), for os::Server and os::GuiServer alike.
 *  \ingroup libserver
 *  The config file, Init(), the public port, M_SERVER_READY to init (not
 *  with --standalone), Run().  An exception or an Init() error: logged,
 *  status 1.
 *  \param pcServer the server's ServerCore part.
 *  \param pcLooper the same object as a looper.
 *  \return the exit status (ServerCore::GetLastExitStatus()).
 *  \sa \ref server_lifecycle */
int server_main( ServerCore *pcServer, Looper *pcLooper );

/** Parses the arguments for ServerCore (server_parse_args()) and keeps
 *  them (ServerCore::SetArgs()).
 *  \ingroup libserver
 *  \return false (with the usage printed) on a bad one. */
bool server_main_args( const char *pzProgram, int argc, char **argv );

/** Sends M_SERVER_READY for a ServerCore.
 *  \ingroup libserver
 *  The INIT_SERVICE name, the port, the pid, and "server_core" (init then
 *  sends it the user config and shutdown messages).  Nothing when it isn't
 *  under init. */
status_t server_ready( ServerCore *pcServer, port_id hPort );

}

/** main() for a server class (os::Server or os::GuiServer) with a default
 *  constructor.
 *  \ingroup libserver
 *  Parses --standalone and --config FILE, makes the server, and runs
 *  server_main().  Exit status 2 for bad arguments, 1 for an exception in
 *  the constructor.
 *  \code
 *  class MyServer : public os::Server
 *  {
 *  public:
 *      MyServer() : os::Server( "my_server" ) {}
 *  };
 *  SERVER_MAIN( MyServer )
 *  \endcode */
#define SERVER_MAIN( ServerClass ) \
	int main( int argc, char **argv ) \
	{ \
		if( !os::server_main_args( argv[0], argc, argv ) ) \
			return 2; \
		ServerClass *pcServer; \
		try \
		{ \
			pcServer = new ServerClass(); \
		} \
		catch( ... ) \
		{ \
			fprintf( stderr, "%s: failed to start (an exception in its constructor)\n", argv[0] ); \
			return 1; \
		} \
		return os::server_main( pcServer, pcServer ); \
	}

#endif /* __F_SERVERS_LIBSERVER_SERVER_H__ */
