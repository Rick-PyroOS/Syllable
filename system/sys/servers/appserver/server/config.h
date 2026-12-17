/*
 *  The AtheOS application server
 *  Copyright (C) 1999 - 2001 Kurt Skauen
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */

#ifndef __F_CONFIG_H__
#define __F_CONFIG_H__

#include <stdio.h>
#include <string>
#include <map>

#include <atheos/types.h>
#include <gui/view.h>
#include <gui/font.h>
#include <util/message.h>

namespace os { class Settings; }

class AppserverConfig
{
public:
    AppserverConfig();
    ~AppserverConfig();
    static AppserverConfig* GetInstance();
    
    int	LoadConfig( bool bActivateConfig );
    int SaveConfig();
    bool	IsDirty() const;
    void	SetConfig( const os::Message* pcConfig );
    void	GetConfig( os::Message* pcConfig );

      // Input: the input server owns the keymap, key repeat and mouse
      // settings; the appserver keeps only the double-click delay, which it
      // uses itself (it gets it from the input server)
    void	SetDoubleClickTime( bigtime_t nDelay );
    bigtime_t	GetDoubleClickTime() const;

    void	SetPopoupSelectedWindows( bool bPopup );
    bool	GetPopoupSelectedWindows() const;

      // Compositing: antialiased window edges and other translucent pixels
      // blended over what is below.  Off, every shape is cut a whole pixel
      // at a time and nothing is blended (for slow machines).  On by default.
    void	SetCompositing( bool bCompositing );
    bool	GetCompositing() const { return( m_bCompositing ); }

      // Shadow screen: the screen drawn in system memory and copied to the
      // framebuffer (TopLayer::Present()).  On by default; switching it
      // repaints everything at once.
    void	SetShadowScreen( bool bShadowScreen );
    bool	GetShadowScreen() const { return( m_bShadowScreen ); }
      // Compositor metrics: a line in the system log every 5 s (metrics.h).
      // Off by default.
    void	SetCompositorMetrics( bool bMetrics );
    bool	GetCompositorMetrics() const { return( m_bCompositorMetrics ); }
      // Repaints highlighted in yellow for 250 ms.  Off by default.
    void	SetShowRepaints( bool bShow );
    bool	GetShowRepaints() const { return( m_bShowRepaints ); }
      // The mouse cursor drawn by the compositor (needs the shadow screen);
      // off: the sprite that saves what is under it.  On by default.
    void	SetCursorOverlay( bool bOverlay );
    bool	GetCursorOverlay() const { return( m_bCursorOverlay ); }

      // Motion: how much the GUI animates, 0 everything, 1 short fades
      // only, 2 nothing (os::get_motion()).  The applications read it.
    void	SetMotion( int nMotion );
    int		GetMotion() const { return( m_nMotion ); }

      // Font configuration:

    void		       GetDefaultFontNames( os::Message* pcArchive );
    const os::font_properties* GetFontConfig( const std::string& cName );
    status_t		       SetFontConfig( const std::string& cName, const os::font_properties& cProps );
    status_t		       AddFontConfig( const std::string& cName, const os::font_properties& cProps );
    status_t		       DeleteFontConfig( const std::string& cName );
    
      // Apperance/screen mode:
    int		SetWindowDecoratorPath( const std::string& cPath );
    std::string	GetWindowDecoratorPath() const;

    void	SetDesktopScreenMode( int nDesktop, const os::screen_mode& sMode );
    void	SetDefaultColor( os::default_color_t eIndex, const os::Color32_s& sColor );

      // Colour theme: the system colours from /system/config/themes/<name>.json,
      // its "light" or "dark" mode.  Setting a colour on its own
      // (SetDefaultColor()) leaves the theme: the colours are then the
      // user's own, and the theme name is "".
    status_t	SetTheme( const std::string& cName, const std::string& cMode );
    std::string	GetTheme() const;
    std::string	GetThemeMode() const;

      // The theme mode's gradients ("gradients": { "title_active": [ top,
      // bottom ], ... }), for decorators.  False when the theme has none of
      // that name (or the colours are the user's own): draw a blend of the
      // system colours instead.
    bool	GetGradient( const char* pzName, os::Color32_s* psFrom, os::Color32_s* psTo ) const;
      // Adds them to a message for the applications (os::get_default_gradient()):
      // "<prefix>gradient_names" and "<prefix>gradients", two colours a name
    void	AddGradients( os::Message* pcMsg, const char* pzPrefix ) const;

      // Misc configurations:

    
private:
    int		_LoadLegacyConfig( FILE* hFile, bool bActivateConfig );
    void	_ApplyDefaults( bool bActivateConfig );
    void	_AddDefaultFonts();
    void	_FromSettings( const os::Settings& cSettings, bool bActivateConfig );
    status_t	_ApplyTheme( const std::string& cName, const std::string& cMode );

    static AppserverConfig* s_pcInstance;
    bool		m_bDirty;
    std::string	m_cWindowDecoratorPath;
    bigtime_t	m_nDoubleClickDelay;
    bool		m_bCompositing;		// SetCompositing()
    bool		m_bShadowScreen;	// SetShadowScreen()
    bool		m_bCompositorMetrics;	// SetCompositorMetrics()
    bool		m_bShowRepaints;	// SetShowRepaints()
    bool		m_bCursorOverlay;	// SetCursorOverlay()
    int			m_nMotion;		// SetMotion()
    bool		m_bPopupSelectedWindows;	// Move window to front on "single-click"
    std::map<std::string,os::font_properties> m_cFontSettings;
    std::string	m_cTheme;		// "" when the colours are the user's own
    std::string	m_cThemeMode;		// "light" or "dark"
    std::map<std::string,std::pair<os::Color32_s,os::Color32_s> > m_cGradients;	// of m_cTheme
};


#endif // __F_CONFIG_H__
