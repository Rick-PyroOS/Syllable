/*
 *  libserver: os::GuiServer, a server that needs the appserver: an
 *  os::Application (windows, the input server's Voyeur, events) whose
 *  messages go to os::ServerCore first, as os::Server's do
 *  (<servers/libserver/servercore.h>).  It is made an APP_SERVER
 *  application, so the appserver doesn't close it when a user logs out.
 *  main() is SERVER_MAIN( Class ) (<servers/libserver/server.h>).
 *
 *  Its service file should require the appserver: os::Application can't be
 *  made without one.
 */
#ifndef __F_SERVERS_LIBSERVER_GUISERVER_H__
#define __F_SERVERS_LIBSERVER_GUISERVER_H__

#include <util/application.h>
#include <servers/libserver/server.h>

namespace os
{

class GuiServer : public Application, public ServerCore
{
public:
	/* cName: the server's name; also its application name, and its port's
	   ("l:<name>") */
	GuiServer( const String &cName );
	virtual ~GuiServer();

	virtual void HandleMessage( Message *pcMessage );
	virtual void DispatchMessage( Message *pcMessage, Handler *pcHandler );
	/* Only M_SERVER_QUIT, M_SERVER_RESTART or Exit() end it: not the
	   M_QUIT the appserver sends applications at logout */
	virtual bool OkToQuit();

protected:
	virtual void QuitLooper();
};

}

#endif /* __F_SERVERS_LIBSERVER_GUISERVER_H__ */
