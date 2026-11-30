/*
 *  libserver: the base every Syllable server is built on.
 *
 *  - os::server_notify_ready() tells init a server is up.  Any server can
 *    call it, whatever its base class (the appserver and the input server
 *    do, before they move to os::Server).
 *  - os::server_handle_control() answers init's M_SERVER_PING for any
 *    looper.
 *  - os::Server is an os::Looper with a public port ("l:<name>") that
 *    handles init's control messages and has a common main(), SERVER_MAIN().
 *
 *  Servers exit on failure and let init restart them: no while(1) loops in
 *  main().
 */
#ifndef __F_SERVERS_LIBSERVER_SERVER_H__
#define __F_SERVERS_LIBSERVER_SERVER_H__

#include <util/looper.h>
#include <util/message.h>
#include <util/string.h>
#include <servers/libserver/protocol.h>

namespace os
{

/* Exit with this code to ask init to restart the server at once (no delay) */
enum { SERVER_EXIT_RESTART = 75 };

/* Sends M_SERVER_READY to init.  Does nothing (and returns 0) when the
   program wasn't started by init (no INIT_SERVICE in the environment), so
   a server run by hand still works.  pzName may be NULL: the INIT_SERVICE
   name is used. */
status_t server_notify_ready( const char *pzName, port_id hPort );

/* True when init started this program (INIT_SERVICE is set) */
bool server_started_by_init();

/* Replies to M_SERVER_PING.  Returns true if it was that message. */
bool server_handle_control( Message *pcMessage );

class Server : public Looper
{
public:
	Server( const String &cName, int nPriority = NORMAL_PRIORITY );
	virtual ~Server();

	/* Called once, before the port is public and before init is told the
	   server is ready.  An error exits the program with status 1, and init
	   restarts it according to its service file. */
	virtual status_t Init();

	/* Called on M_SERVER_QUIT and M_SERVER_RESTART, before the server exits */
	virtual void SaveState();

	/* The server's own messages.  Call Server::HandleMessage() for anything
	   you don't handle. */
	virtual void HandleMessage( Message *pcMessage );

	virtual bool OkToQuit();

	/* Ask the server to exit with this status (0: done, SERVER_EXIT_RESTART:
	   init restarts it at once) */
	void Exit( int nStatus );

	/* The body of SERVER_MAIN(): Init(), public port, Run(), ready, wait.
	   --standalone: don't tell init (for running a server by hand). */
	static int Main( Server *pcServer, int argc, char **argv );

private:
	static int s_nExitStatus;
	bool m_bQuitting;
};

}

/* main() for a server class with a default constructor */
#define SERVER_MAIN( ServerClass ) \
	int main( int argc, char **argv ) \
	{ \
		return os::Server::Main( new ServerClass(), argc, argv ); \
	}

#endif /* __F_SERVERS_LIBSERVER_SERVER_H__ */
