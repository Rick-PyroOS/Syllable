/*
 *  test_gui_server: an os::GuiServer for the init tests (test images only).
 *  It does nothing of its own: ServerCore answers ping, quit and restart.
 *  init_test checks that it survives a logout (DR_CLOSE_WINDOWS: the
 *  appserver sends every application but the servers M_QUIT) and that it
 *  still quits on M_SERVER_QUIT.  It has a window, as a GUI server may, so
 *  the logout has something of it to close.
 */
#include <gui/window.h>
#include <gui/view.h>
#include <servers/libserver/guiserver.h>

using namespace os;

class TestGuiServer : public GuiServer
{
public:
	TestGuiServer() : GuiServer( "test_gui_server" ) {}

	virtual status_t Init()
	{
		Window *pcWindow = new Window( Rect( 20, 20, 99, 59 ), "test_gui_server_window", "test_gui_server" );
		pcWindow->AddChild( new View( Rect( 0, 0, 79, 39 ), "view" ) );
		pcWindow->Show();
		Log( "up" );
		return 0;
	}
};

SERVER_MAIN( TestGuiServer )
