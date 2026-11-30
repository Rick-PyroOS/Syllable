/*
 *  Services: start, stop and configure the services init_server runs.
 *  Installed as /applications/preferences/Services.
 */
#include <string.h>
#include <string>
#include <gui/rect.h>
#include <util/application.h>

#include "services_window.h"

using namespace os;

class ServicesApplication : public Application
{
public:
	ServicesApplication( const std::string &cSelect, const std::string &cLogDump )
		: Application( "application/x-vnd-ServicesPreferences" )
	{
		m_pcWindow = new ServicesWindow( Rect( 0, 0, 599, 619 ) );
		m_pcWindow->Lock();
		m_pcWindow->SetTestOptions( cSelect, cLogDump );
		m_pcWindow->Unlock();
		m_pcWindow->CenterInScreen();
		m_pcWindow->Show();
		m_pcWindow->MakeFocus();
	}

private:
	ServicesWindow *m_pcWindow;
};

/* Services [--select NAME] [--log-dump FILE] (services_window.h) */
int main( int argc, char **argv )
{
	std::string cSelect, cLogDump;
	for( int i = 1; i + 1 < argc; i++ )
	{
		if( strcmp( argv[i], "--select" ) == 0 )
			cSelect = argv[++i];
		else if( strcmp( argv[i], "--log-dump" ) == 0 )
			cLogDump = argv[++i];
	}
	ServicesApplication *pcApp = new ServicesApplication( cSelect, cLogDump );
	pcApp->Run();
	return 0;
}
