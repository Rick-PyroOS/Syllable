/*  libatheos.so - the highlevel API library for AtheOS
 *  Copyright (C) 1999 - 2001  Kurt Skauen
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 *
 *  This library is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Library General Public License for more details.
 *
 *  You should have received a copy of the GNU Library General Public
 *  License along with this library; if not, write to the Free
 *  Software Foundation, Inc., 59 Temple Place - Suite 330, Boston,
 *  MA 02111-1307, USA
 */

#ifndef __F_APP_APPSERVERCONFIG_H__
#define __F_APP_APPSERVERCONFIG_H__

#include <atheos/types.h>
#include <util/message.h>
#include <util/string.h>

namespace os
{
#if 0
}
#endif // Fool Emacs auto-indent

class AppserverConfig
{
public:
    AppserverConfig();
    ~AppserverConfig();

    status_t Commit();
    status_t SetPopoupSelectedWindows( bool bPopup );
    bool     GetPopoupSelectedWindows() const;

    status_t	SetDoubleClickTime( bigtime_t nDelay );
    bigtime_t	GetDoubleClickTime() const;

    /* Compositing: antialiased window edges and other translucent pixels
       blended over what is below.  Off, shapes are cut a whole pixel at a
       time and nothing is blended, for slow machines.  On by default. */
    status_t	SetCompositing( bool bCompositing );
    bool	GetCompositing() const;

    /* The compositor (all take effect at once):
       shadow screen: the screen drawn in system memory and copied to the
       framebuffer, so nothing reads video memory back and the cursor isn't
       hidden for every window repaint.  On by default.
       compositor metrics: a line in the system log every 5 seconds with
       what the compositor did.  Off by default.
       show repaints: what is drawn on the screen is highlighted in yellow
       for a moment.  Off by default. */
    status_t	SetShadowScreen( bool bShadowScreen );
    bool	GetShadowScreen() const;
    status_t	SetCompositorMetrics( bool bMetrics );
    bool	GetCompositorMetrics() const;
    status_t	SetShowRepaints( bool bShow );
    bool	GetShowRepaints() const;
    /* The mouse cursor drawn by the compositor (with the shadow screen on),
       instead of a sprite.  On by default. */
    status_t	SetCursorOverlay( bool bOverlay );
    bool	GetCursorOverlay() const;

    /* Deprecated: the input server owns key repeat; these only keep the
       ABI and return defaults.  Use Application::GetKeyboardConfig() and
       Application::SetKeyboardTimings(). */
    status_t	SetKeyDelay( bigtime_t nDelay );
    status_t	SetKeyRepeat( bigtime_t nDelay );
    
    bigtime_t	GetKeyDelay() const;
    bigtime_t	GetKeyRepeat() const;

    /* The colour theme: a file in /system/config/themes (without .json),
       and its mode, "light" or "dark".  Commit() switches every
       application's colours and repaints.  GetTheme() is "" when the
       colours are the user's own (set one by one). */
    status_t	SetTheme( const String& cName, const String& cMode );
    String	GetTheme() const;
    String	GetThemeMode() const;

    /* How much the GUI animates (os::get_motion()): 0 everything, 1 only
       short fades, 2 nothing.  Commit() tells every application. */
    status_t	SetMotion( int nMotion );
    int		GetMotion() const;

private:
    Message m_cConfig;
    bool    m_bModified;
};


    
    
} // end of namespace

#endif // __F_APP_APPSERVERCONFIG_H__
