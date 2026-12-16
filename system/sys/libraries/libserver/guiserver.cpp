/*
 *  libserver: os::GuiServer (see <servers/libserver/guiserver.h>)
 */
#include <unistd.h>
#include <servers/libserver/guiserver.h>

using namespace os;

GuiServer::GuiServer( const String &cName )
	: Application( cName.c_str(), Application::APP_SERVER ), ServerCore( cName.c_str() )
{
}

GuiServer::GuiServer( const String &cName, Scope eScope )
	: Application( ServerCore::MakeLooperName( cName.c_str(), eScope, getuid() ).c_str(), Application::APP_SERVER ),
	  ServerCore( cName.c_str(), eScope, getuid() )
{
}

GuiServer::~GuiServer()
{
}

bool GuiServer::OkToQuit()
{
	return IsQuitting();
}

void GuiServer::QuitLooper()
{
	PostMessage( M_QUIT );
}

void GuiServer::DispatchMessage( Message *pcMessage, Handler *pcHandler )
{
	if( ( pcHandler == NULL || pcHandler == this ) && HandleServerMessage( pcMessage ) )
		return;
	Application::DispatchMessage( pcMessage, pcHandler );
}

void GuiServer::HandleMessage( Message *pcMessage )
{
	Application::HandleMessage( pcMessage );
}
