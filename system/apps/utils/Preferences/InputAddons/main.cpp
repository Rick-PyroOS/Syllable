/*
 *  InputAddons: turn the input server's add-ons (devices, input methods and
 *  filters) on or off. Installed as /applications/preferences/InputAddons.
 */
#include <gui/rect.h>
#include <util/application.h>

#include "addons_window.h"

using namespace os;

class InputAddonsApplication : public Application
{
public:
	InputAddonsApplication()
		: Application( "application/x-vnd-InputAddonsPreferences" )
	{
		m_pcWindow = new AddonsWindow( Rect( 0, 0, 519, 419 ) );
		m_pcWindow->CenterInScreen();
		m_pcWindow->Show();
		m_pcWindow->MakeFocus();
	}

private:
	AddonsWindow *m_pcWindow;
};

int main( int argc, char **argv )
{
	InputAddonsApplication *pcApp = new InputAddonsApplication();
	pcApp->Run();
	return 0;
}
