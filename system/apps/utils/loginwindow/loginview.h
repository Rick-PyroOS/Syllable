/*
 *  loginwindow: the login screen itself, one view over the whole screen.
 *
 *  It draws the background, the clock, the other users' pictures, the card
 *  with the chosen user and the bottom bar with cairo (graphics::Graphics);
 *  the password field, the buttons and the keymap menu are libos controls
 *  on top of it.
 */
#ifndef __F_LOGINWINDOW_LOGINVIEW_H__
#define __F_LOGINWINDOW_LOGINVIEW_H__

#include <string>
#include <vector>

#include <gui/view.h>
#include <gui/rect.h>

#include "usersettings.h"

namespace os
{
	class TextField;
	class Button;
	class DropdownMenu;
	class BitmapImage;
	class Menu;
}

class LoginView : public os::View
{
public:
	LoginView( const os::Rect &cFrame );
	~LoginView();

	virtual void AttachedToWindow();
	virtual void FrameSized( const os::Point &cDelta );
	virtual void Paint( const os::Rect &cUpdateRect );
	virtual void Paint( const os::Rect &cUpdateRect, graphics::Graphics &cGraphics );
	virtual void MouseDown( const os::Point &cPosition, uint32 nButtons );
	virtual void KeyDown( const char *pzString, const char *pzRawString, uint32 nQualifiers );
	virtual void HandleMessage( os::Message *pcMessage );

	/* Once a second, from the window's timer */
	void Tick();

	/* Choose the user (an index into the users), with their keymap */
	void SelectUser( int nUser );
	/* Alt+Left / Alt+Right */
	void SelectNextUser( int nStep );
	/* The keyboard to the password field */
	void FocusPassword();
	bool PasswordHasFocus() const;
	/* Send the password to loginserver (Enter, or the Log in button) */
	void LogIn();

private:
	void Layout();
	void ShowError( const std::string &cText );
	void ClearError();
	void OpenPowerMenu();
	void PowerOff( bool bRestart );
	void KeymapChosen();
	void SelectKeymap( const std::string &cKeymap );

	void DrawBackground( graphics::Graphics &cGraphics );
	void DrawClock( graphics::Graphics &cGraphics );
	void DrawUserRow( graphics::Graphics &cGraphics );
	void DrawCard( graphics::Graphics &cGraphics );
	void DrawBottomBar( graphics::Graphics &cGraphics );
	void DrawAvatar( graphics::Graphics &cGraphics, const os::Rect &cRect, int nUser, bool bRing );

	std::vector<LoginUser_s> m_cUsers;
	std::vector<os::BitmapImage*> m_cPictures;	/* one per user, NULL for none */
	int m_nUser;								/* the chosen one, -1 if there are none */
	LoginSettings m_cSettings;
	std::string m_cError;
	std::string m_cHost;
	std::string m_cClockText;

	os::TextField *m_pcPassword;
	os::Button *m_pcLogIn;
	os::DropdownMenu *m_pcKeymap;
	os::Button *m_pcPower;
	os::Menu *m_pcPowerMenu;				/* made the first time it opens */

	/* Where things are (Layout()) */
	os::Rect m_cClockRect;
	os::Rect m_cDateRect;
	os::Rect m_cCardRect;
	os::Rect m_cAvatarRect;
	os::Rect m_cNameRect;
	os::Rect m_cErrorRect;
	os::Rect m_cBarRect;
	std::vector<os::Rect> m_cUserRects;		/* the row of users above the card */
};

#endif
