/*
 *  loginwindow: Pyro's login screen, on libos.
 *
 *  loginserver runs it as its "login-window" service, as root, while nobody
 *  is logged in.  It sends the chosen user and the password to loginserver
 *  (LOGIN_AUTHENTICATE, <servers/libserver/protocol.h>) and quits when
 *  loginserver accepts them; loginserver then runs the session and starts
 *  this window again after the logout.  Power off and restart go to init
 *  (os::ServiceManager).
 */
#ifndef __F_LOGINWINDOW_LOGINWINDOW_H__
#define __F_LOGINWINDOW_LOGINWINDOW_H__

#include <gui/window.h>

class LoginView;

/* One borderless window over the whole screen, behind everything */
class LoginWindow : public os::Window
{
public:
	LoginWindow( const os::Rect &cFrame );

	virtual void TimerTick( int nID );
	virtual void ScreenModeChanged( const os::IPoint &cResolution, os::color_space eSpace );
	virtual bool OkToQuit();

private:
	LoginView *m_pcView;
	int m_nFocusTries;
};

#endif
