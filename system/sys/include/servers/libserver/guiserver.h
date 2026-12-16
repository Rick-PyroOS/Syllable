/** \file servers/libserver/guiserver.h
 *  \brief os::GuiServer: a server that is also an os::Application.
 *  \ingroup libserver
 *
 *  libserver: os::GuiServer, a server that needs the appserver: an
 *  os::Application (windows, the input server's Voyeur, events) whose
 *  messages go to os::ServerCore first, as os::Server's do
 *  (<servers/libserver/servercore.h>).  It is made an APP_SERVER
 *  application, so the appserver doesn't close it when a user logs out.
 *  main() is SERVER_MAIN( Class ) (<servers/libserver/server.h>).
 *
 *  Its service file should require the appserver: os::Application can't be
 *  made without one.
 *
 *  \sa \ref server_lifecycle
 */
#ifndef __F_SERVERS_LIBSERVER_GUISERVER_H__
#define __F_SERVERS_LIBSERVER_GUISERVER_H__

#include <util/application.h>
#include <servers/libserver/server.h>

namespace os
{

/** A system server that needs the appserver: an os::Application whose
 *  messages go to os::ServerCore first.
 *  \ingroup libserver
 *  \par Description:
 *	Everything os::Server does (init's control messages answered without
 *	code of its own, SERVER_MAIN(), the config file), on an
 *	os::Application, so it can open windows, watch input (the input
 *	server's Voyeur) and use the appserver's events.  It is made an
 *	APP_SERVER application: the appserver doesn't close it at logout, and
 *	it ignores the M_QUIT the appserver sends applications then.
 *
 *	Its service file must require the appserver (`requires = appserver`):
 *	an os::Application can't be made without one.
 *  \sa os::Server, os::ServerCore, SERVER_MAIN()
 */
class GuiServer : public Application, public ServerCore
{
public:
	/** \param cName the server's name; also its application name, and its
	 *  port's ("l:<name>") */
	GuiServer( const String &cName );
	/** A user server that draws (notification_server): eScope = PER_USER
	 *  gives the port "l:<cName>:<uid>" (os::Server's PER_USER constructor) */
	GuiServer( const String &cName, Scope eScope );
	virtual ~GuiServer();

	virtual void HandleMessage( Message *pcMessage );
	/** Hands the message to ServerCore::HandleServerMessage() first */
	virtual void DispatchMessage( Message *pcMessage, Handler *pcHandler );
	/** Only M_SERVER_QUIT, M_SERVER_RESTART or Exit() end it: not the
	 *  M_QUIT the appserver sends applications at logout */
	virtual bool OkToQuit();

protected:
	virtual void QuitLooper();
};

}

#endif /* __F_SERVERS_LIBSERVER_GUISERVER_H__ */
