#include "loginwindow.h"
#include "loginview.h"

enum { CLOCK_TIMER = 1, FOCUS_TIMER };

/* How many times (half a second apart) the window asks for the keyboard
   after it opens */
static const int FOCUS_TRIES = 10;

LoginWindow::LoginWindow( const os::Rect &cFrame )
	: os::Window( cFrame, "login_window", "Login", os::WND_NO_BORDER | os::WND_BACKMOST, os::ALL_DESKTOPS )
{
	m_pcView = new LoginView( GetBounds() );
	AddChild( m_pcView );
	AddTimer( this, CLOCK_TIMER, 1000000, false );
	m_nFocusTries = 0;
	AddTimer( this, FOCUS_TIMER, 500000, true );
}

void LoginWindow::TimerTick( int nID )
{
	if( nID == CLOCK_TIMER )
		m_pcView->Tick();
	else if( nID == FOCUS_TIMER )
	{
		/* At boot the window came up inactive and with no focus child (in
		   spite of the MakeFocus() calls in main() and AttachedToWindow()),
		   so typing went nowhere until a click.  Ask again until the
		   window is active and the password field has the keyboard.
		   Only in the first seconds: later the keymap menu or the power
		   menu may have it, and they keep it. */
		if( ( !IsActive() || !m_pcView->PasswordHasFocus() ) && ++m_nFocusTries <= FOCUS_TRIES )
		{
			if( !IsActive() )
				MakeFocus( true );
			m_pcView->FocusPassword();
			AddTimer( this, FOCUS_TIMER, 500000, true );
		}
	}
}

void LoginWindow::ScreenModeChanged( const os::IPoint &cResolution, os::color_space eSpace )
{
	ResizeTo( os::Point( cResolution.x, cResolution.y ) );
}

/* Nobody closes the login screen: it goes when loginserver accepts a login */
bool LoginWindow::OkToQuit()
{
	return false;
}
