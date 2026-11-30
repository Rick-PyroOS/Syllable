/*
 *  Services: start, stop and configure the services init_server runs.
 *  Installed as /applications/preferences/Services.
 */
#include <gui/rect.h>
#include <util/application.h>

#include "services_window.h"

using namespace os;

class ServicesApplication : public Application
{
public:
	ServicesApplication() : Application( "application/x-vnd-ServicesPreferences" )
	{
		m_pcWindow = new ServicesWindow( Rect( 0, 0, 599, 619 ) );
		m_pcWindow->CenterInScreen();
		m_pcWindow->Show();
		m_pcWindow->MakeFocus();
	}

private:
	ServicesWindow *m_pcWindow;
};

int main( int argc, char **argv )
{
	ServicesApplication *pcApp = new ServicesApplication();
	pcApp->Run();
	return 0;
}
