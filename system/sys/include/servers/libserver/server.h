/*
 *  libserver: the base every Syllable server is built on.
 *
 *  - os::server_notify_ready() tells init a server is up.  Any server can
 *    call it, whatever its base class (the appserver and the input server
 *    do, before they move to os::Server / os::GuiServer).
 *  - os::server_handle_control() answers init's M_SERVER_PING for any
 *    looper.
 *  - os::Server is an os::Looper with a public port ("l:<name>") whose
 *    messages go to os::ServerCore (<servers/libserver/servercore.h>) first:
 *    init's control messages, config and user config, with hooks to
 *    override.  os::GuiServer (<servers/libserver/guiserver.h>) is the same
 *    for a server that needs the appserver (an os::Application).
 *  - SERVER_MAIN( Class ) is main() for either kind.
 *
 *  Servers exit on failure and let init restart them: no while(1) loops in
 *  main().  system/sys/servers/example is the template for a new server.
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

/* Sends M_SERVER_READY to init.  Does nothing (and returns 0) when the
   program wasn't started by init (no INIT_SERVICE in the environment), so
   a server run by hand still works.  pzName may be NULL: the INIT_SERVICE
   name is used. */
status_t server_notify_ready( const char *pzName, port_id hPort );

/* True when init started this program (INIT_SERVICE is set) */
bool server_started_by_init();

/* Replies to M_SERVER_PING.  Returns true if it was that message. */
bool server_handle_control( Message *pcMessage );

class Server : public Looper, public ServerCore
{
public:
	/* nPortSize: how many messages the port holds (a server many programs
	   send to without waiting, such as syslogserver, wants more) */
	Server( const String &cName, int nPriority = NORMAL_PRIORITY, int nPortSize = DEFAULT_PORT_SIZE );
	virtual ~Server();

	/* The server's own messages.  ServerCore has had every message first
	   (DispatchMessage()); call Server::HandleMessage() for anything you
	   don't handle. */
	virtual void HandleMessage( Message *pcMessage );
	virtual void DispatchMessage( Message *pcMessage, Handler *pcHandler );

	/* Only M_SERVER_QUIT, M_SERVER_RESTART or Exit() end a server, not a
	   stray M_QUIT */
	virtual bool OkToQuit();

protected:
	virtual void QuitLooper();
};

/* The body of SERVER_MAIN(), for os::Server and os::GuiServer alike: the
   config file, Init(), the public port, M_SERVER_READY to init (not with
   --standalone), Run().  Returns the exit status.  An exception or an
   Init() error: logged, status 1. */
int server_main( ServerCore *pcServer, Looper *pcLooper );

/* Parses the arguments for ServerCore (server_parse_args()); false (with
   the usage printed) on a bad one */
bool server_main_args( const char *pzProgram, int argc, char **argv );

/* Sends M_SERVER_READY for a ServerCore: the INIT_SERVICE name, the port,
   the pid, and "server_core" (init then sends it the user config and
   shutdown messages).  Nothing when it isn't under init. */
status_t server_ready( ServerCore *pcServer, port_id hPort );

}

/* main() for a server class (os::Server or os::GuiServer) with a default
   constructor */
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
