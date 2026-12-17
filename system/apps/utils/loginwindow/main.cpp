#include <stdio.h>
#include <signal.h>
#include <unistd.h>

#include <gui/desktop.h>
#include <util/application.h>

#include "loginwindow.h"

/* loginserver stops the window with SIGTERM.  The kernel delivers it to one
   thread, the main one; left to the default action, that thread alone dies
   and the window thread then faults reading the environment, which was on
   its stack (strftime() -> tzset() -> getenv()).  End the whole process. */
static void terminated( int nSignal )
{
	_exit( 0 );
}

int main( int argc, char **argv )
{
	signal( SIGTERM, terminated );

	os::Application *pcApp = new os::Application( "application/x-vnd.pyro-loginwindow" );

	os::IPoint cScreen = os::Desktop().GetResolution();
	LoginWindow *pcWindow = new LoginWindow( os::Rect( 0, 0, cScreen.x - 1, cScreen.y - 1 ) );
	pcWindow->Show();
	pcWindow->MakeFocus();

	pcApp->Run();
	return 0;
}
