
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

#include <stdio.h>
#include <assert.h>
#include <ctype.h>
#include <malloc.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/stat.h>
#include <algorithm>

#include <util/settings.h>
#include <util/json.h>
#include <gui/fontdefaults.h>
#include <storage/file.h>
#include <storage/directory.h>

#include "config.h"
#include "server.h"
#include "desktop.h"
#include "keyboard.h"
#include "sapplication.h"
#include "swindow.h"
#include "layer.h"
#include "toplayer.h"
#include "metrics.h"

using namespace os;

AppserverConfig *AppserverConfig::s_pcInstance = NULL;

AppserverConfig::AppserverConfig()
{
	s_pcInstance = this;

	m_nDoubleClickDelay = 500000LL;
	m_bPopupSelectedWindows = false;
	m_bCompositing = true;
	m_bShadowScreen = true;
	m_bCompositorMetrics = false;
	m_bShowRepaints = false;
	m_bCursorOverlay = true;
	m_nMotion = 0;
	m_cThemeMode = "light";

	_AddDefaultFonts();

	m_bDirty = false;
}

/* The system's default fonts, both sets: libsyllable's "System/..." and
   libos's "Pyro/..." (os/gui/fontdefaults.h, the one place they are set).
   Both before any settings are read (a settings file from before the Pyro
   set keeps these for it) and for a new installation */
void AppserverConfig::_AddDefaultFonts()
{
	for( unsigned int i = 0; i < DEFAULT_FONT_COUNT; ++i )
	{
		const os::default_font_s& sFont = os::g_asDefaultFonts[i];

		AddFontConfig( sFont.pzConfigName, os::font_properties( sFont.pzFamily, sFont.pzStyle, sFont.nFlags, sFont.vSize ) );
	}
}

AppserverConfig::~AppserverConfig()
{
}

AppserverConfig *AppserverConfig::GetInstance()
{
	return ( s_pcInstance );
}

bool AppserverConfig::IsDirty() const
{
	return ( m_bDirty );
}

void AppserverConfig::SetConfig( const Message * pcConfig )
{
	std::string cPath;
	if( pcConfig->FindString( "window_decorator", &cPath ) == 0 )
	{
		SetWindowDecoratorPath( cPath );
	}
	bool bPopup;

	if( pcConfig->FindBool( "popoup_sel_win", &bPopup ) == 0 )
	{
		SetPopoupSelectedWindows( bPopup );
	}
	bool bCompositing;

	if( pcConfig->FindBool( "compositing", &bCompositing ) == 0 )
	{
		SetCompositing( bCompositing );
	}
	bool bFlag;

	if( pcConfig->FindBool( "shadow_screen", &bFlag ) == 0 )
	{
		SetShadowScreen( bFlag );
	}
	if( pcConfig->FindBool( "compositor_metrics", &bFlag ) == 0 )
	{
		SetCompositorMetrics( bFlag );
	}
	if( pcConfig->FindBool( "show_repaints", &bFlag ) == 0 )
	{
		SetShowRepaints( bFlag );
	}
	if( pcConfig->FindBool( "cursor_overlay", &bFlag ) == 0 )
	{
		SetCursorOverlay( bFlag );
	}
	int32 nMotion;

	if( pcConfig->FindInt32( "motion", &nMotion ) == 0 )
	{
		SetMotion( nMotion );
	}
	bigtime_t nDelay;

	if( pcConfig->FindInt64( "doubleclick_delay", &nDelay ) == 0 )
	{
		SetDoubleClickTime( nDelay );
	}

	Message cColorConfig;

	if( pcConfig->FindMessage( "color_config", &cColorConfig ) == 0 )
	{
		for( int i = 0; i < COL_COUNT; ++i )
		{
			Color32_s sColor;

			if( cColorConfig.FindColor32( "color_table", &sColor, i ) != 0 )
			{
				break;
			}
			__set_default_color( static_cast < default_color_t > ( i ), sColor );
		}
		m_bDirty = true;
	}

	// The theme last, so it wins over a colour table sent with it (a
	// client's GetConfig()/Commit() sends everything back)
	std::string cTheme = m_cTheme;
	std::string cMode = m_cThemeMode;
	bool bTheme = pcConfig->FindString( "theme", &cTheme ) == 0;
	bTheme = ( pcConfig->FindString( "theme_mode", &cMode ) == 0 ) || bTheme;
	if( bTheme && cTheme != "" )
	{
		if( ( cTheme != m_cTheme || cMode != m_cThemeMode ) && SetTheme( cTheme, cMode ) == 0 )
		{
			// The colours to the applications first, then repaint with them
			SrvApplication::NotifyColorCfgChanged();
			SrvApplication::RepaintAll();
			SrvApplication::ThemeCursorsChanged();
		}
	}
}

void AppserverConfig::GetConfig( Message * pcConfig )
{
	pcConfig->AddString( "window_decorator", m_cWindowDecoratorPath );
	pcConfig->AddBool( "popoup_sel_win", m_bPopupSelectedWindows );
	pcConfig->AddBool( "compositing", m_bCompositing );
	pcConfig->AddBool( "shadow_screen", m_bShadowScreen );
	pcConfig->AddBool( "compositor_metrics", m_bCompositorMetrics );
	pcConfig->AddBool( "show_repaints", m_bShowRepaints );
	pcConfig->AddBool( "cursor_overlay", m_bCursorOverlay );
	pcConfig->AddInt32( "motion", m_nMotion );
	pcConfig->AddInt64( "doubleclick_delay", m_nDoubleClickDelay );

	Message cColorConfig;

	cColorConfig.AddFloat( "shine_tint", 0.9f );
	cColorConfig.AddFloat( "shadow_tint", 0.9f );
	for( int i = 0; i < COL_COUNT; ++i )
	{
		cColorConfig.AddColor32( "color_table", get_default_color( static_cast < default_color_t > ( i ) ) );
	}
	pcConfig->AddMessage( "color_config", &cColorConfig );
	pcConfig->AddString( "theme", m_cTheme );
	pcConfig->AddString( "theme_mode", m_cThemeMode );

}


int AppserverConfig::SetWindowDecoratorPath( const std::string & cPath )
{
	if( m_cWindowDecoratorPath == cPath )
	{
		return ( 0 );
	}

	if( AppServer::GetInstance()->LoadWindowDecorator( cPath ) == 0 )
	{
		m_cWindowDecoratorPath = cPath;
		m_bDirty = true;
		return ( 0 );
	}
	else
	{
		return ( 1 );
	}
}

/* Every window's shape is rebuilt for it: the decorators again (they ask
   Layer::CanBlendEdges()), and the shapes the server keeps */
void AppserverConfig::SetCompositing( bool bCompositing )
{
	if( m_bCompositing == bCompositing )
		return;
	m_bCompositing = bCompositing;
	m_bDirty = true;
	SrvApplication::ReplaceDecorators();
}

/* Takes effect at once: the screen is drawn again, into the shadow screen
   or straight to the framebuffer */
void AppserverConfig::SetShadowScreen( bool bShadowScreen )
{
	if( m_bShadowScreen == bShadowScreen )
		return;
	m_bShadowScreen = bShadowScreen;
	m_bDirty = true;
	if( g_pcTopView != NULL )
	{
		g_cLayerGate.Close();
		g_pcTopView->SetShadowScreen( bShadowScreen );
		SrvWindow::HandleMouseTransaction();
		g_cLayerGate.Open();
	}
}

void AppserverConfig::SetCompositorMetrics( bool bMetrics )
{
	if( m_bCompositorMetrics == bMetrics )
		return;
	m_bCompositorMetrics = bMetrics;
	g_bCompositorMetrics = bMetrics;
	m_bDirty = true;
}

void AppserverConfig::SetShowRepaints( bool bShow )
{
	if( m_bShowRepaints == bShow )
		return;
	m_bShowRepaints = bShow;
	g_bShowRepaints = bShow;
	m_bDirty = true;
}

/* Takes effect at once, if the shadow screen is on (it needs it) */
void AppserverConfig::SetCursorOverlay( bool bOverlay )
{
	if( m_bCursorOverlay == bOverlay )
		return;
	m_bCursorOverlay = bOverlay;
	m_bDirty = true;
	if( g_pcTopView != NULL )
	{
		g_cLayerGate.Close();
		g_pcTopView->SetCursorOverlay( bOverlay );
		g_cLayerGate.Open();
	}
}

/* The applications are told as for a colour change: they read it again */
void AppserverConfig::SetMotion( int nMotion )
{
	nMotion = std::max( 0, std::min( 2, nMotion ) );
	if( m_nMotion == nMotion )
		return;
	m_nMotion = nMotion;
	m_bDirty = true;
	SrvApplication::NotifyColorCfgChanged();
}

std::string AppserverConfig::GetWindowDecoratorPath() const
{
	return ( m_cWindowDecoratorPath );
}

void AppserverConfig::SetDesktopScreenMode( int nDesktop, const screen_mode & sMode )
{
	g_cLayerGate.Close();
	set_desktop_screenmode( nDesktop, sMode );
	g_cLayerGate.Open();
	m_bDirty = true;
}

void AppserverConfig::SetDefaultColor( default_color_t eIndex, const Color32_s & sColor )
{
	__set_default_color( eIndex, sColor );
	m_cTheme = "";
	m_bDirty = true;
}

static const char* const THEMES_DIR = "/system/config/themes";

/* The theme file's name for each os::default_color_t, in order */
static const char* const g_apzThemeColorNames[] = {
	"normal", "shine", "shadow", "window_border_active", "window_border",
	"menu_text", "menu_text_selected", "menu", "menu_selected",
	"scrollbar", "scrollbar_knob", "list_header", "list_header_text",
	"icon_text", "icon_selected", "icon_background", "focus", "disabled",
	"text", "text_background", "selection", "selection_text"
};

/* Sets the system colours from a theme's mode, without saving or telling the
   applications.  A colour the mode leaves out keeps its value; a mode the
   theme doesn't have falls back to "light". */
status_t AppserverConfig::_ApplyTheme( const std::string& cName, const std::string& cMode )
{
	if( cName.empty() || cName.find( '/' ) != std::string::npos )
		return ( -EINVAL );

	os::JSON cTheme;
	if( cTheme.Load( os::String( THEMES_DIR ) + "/" + cName.c_str() + ".json" ) != 0 || cTheme.HasError() )
	{
		dbprintf( "Error: could not load the theme %s from %s\n", cName.c_str(), THEMES_DIR );
		return ( -ENOENT );
	}

	os::JSON cModes = cTheme.GetObject( "modes" );
	std::string cUsedMode = cMode;
	if( !cModes.HasValue( cUsedMode.c_str() ) )
		cUsedMode = "light";
	if( !cModes.HasValue( cUsedMode.c_str() ) )
	{
		dbprintf( "Error: the theme %s has no %s or light mode\n", cName.c_str(), cMode.c_str() );
		return ( -EINVAL );
	}

	os::JSON cColors = cModes.GetObject( cUsedMode.c_str() );
	const int nNames = sizeof( g_apzThemeColorNames ) / sizeof( g_apzThemeColorNames[0] );
	for( int i = 0; i < COL_COUNT && i < nNames; ++i )
	{
		const default_color_t eColor = default_color_t( i );
		__set_default_color( eColor, cColors.GetColor32( g_apzThemeColorNames[i], get_default_color( eColor ) ) );
	}

	// Gradients: name: [ from, to ], from the top (or left) of what is filled
	m_cGradients.clear();
	if( cColors.HasValue( "gradients" ) )
	{
		os::JSON cGradients = cColors.GetObject( "gradients" );
		const Color32_s sNone( 0, 0, 0, 0 );
		for( int i = 0; i < cGradients.CountMembers(); ++i )
		{
			const os::String cName = cGradients.GetMemberName( i );
			if( cGradients.GetCount( cName.c_str() ) < 2 )
				continue;
			const Color32_s sFrom = cGradients.GetColor32( cName.c_str(), sNone, 0 );
			const Color32_s sTo = cGradients.GetColor32( cName.c_str(), sNone, 1 );
			m_cGradients[cName.c_str()] = std::make_pair( sFrom, sTo );
		}
	}
	return ( 0 );
}

void AppserverConfig::AddGradients( os::Message* pcMsg, const char* pzPrefix ) const
{
	if( m_cTheme.empty() )
		return;
	const std::string cNames = std::string( pzPrefix ) + "gradient_names";
	const std::string cColors = std::string( pzPrefix ) + "gradients";
	for( std::map<std::string,std::pair<Color32_s,Color32_s> >::const_iterator i = m_cGradients.begin(); i != m_cGradients.end(); ++i )
	{
		pcMsg->AddString( cNames.c_str(), i->first );
		pcMsg->AddColor32( cColors.c_str(), i->second.first );
		pcMsg->AddColor32( cColors.c_str(), i->second.second );
	}
}

bool AppserverConfig::GetGradient( const char* pzName, Color32_s* psFrom, Color32_s* psTo ) const
{
	if( m_cTheme.empty() )
		return ( false );
	std::map<std::string,std::pair<Color32_s,Color32_s> >::const_iterator i = m_cGradients.find( pzName );
	if( i == m_cGradients.end() )
		return ( false );
	*psFrom = i->second.first;
	*psTo = i->second.second;
	return ( true );
}

/* Switches to a theme and mode, and saves it.  The caller tells the
   applications (SrvApplication::NotifyColorCfgChanged()). */
status_t AppserverConfig::SetTheme( const std::string& cName, const std::string& cMode )
{
	const std::string cNewMode = cMode == "dark" ? "dark" : "light";
	status_t nError = _ApplyTheme( cName, cNewMode );
	if( nError != 0 )
		return ( nError );

	m_cTheme = cName;
	m_cThemeMode = cNewMode;
	m_bDirty = true;
	return ( 0 );
}

std::string AppserverConfig::GetTheme() const
{
	return ( m_cTheme );
}

std::string AppserverConfig::GetThemeMode() const
{
	return ( m_cThemeMode );
}

void AppserverConfig::SetDoubleClickTime( bigtime_t nDelay )
{
	if( nDelay != m_nDoubleClickDelay )
	{
		m_nDoubleClickDelay = nDelay;
		m_bDirty = true;
	}
}

bigtime_t AppserverConfig::GetDoubleClickTime() const
{
	return ( m_nDoubleClickDelay );
}

void AppserverConfig::SetPopoupSelectedWindows( bool bPopup )
{
	if( bPopup != m_bPopupSelectedWindows )
	{
		m_bPopupSelectedWindows = bPopup;
		m_bDirty = true;
	}
}

bool AppserverConfig::GetPopoupSelectedWindows() const
{
	return ( m_bPopupSelectedWindows );
}

void AppserverConfig::GetDefaultFontNames( os::Message * pcArchive )
{
	std::map <std::string, os::font_properties >::iterator i;

	for( i = m_cFontSettings.begin(); i != m_cFontSettings.end(  ); ++i )
	{
		pcArchive->AddString( "config_names", ( *i ).first );
	}
}

const os::font_properties * AppserverConfig::GetFontConfig( const std::string & cName )
{
	std::map <std::string, os::font_properties >::iterator i = m_cFontSettings.find( cName );

	if( i == m_cFontSettings.end() )
	{
		return ( NULL );
	}
	else
	{
		return ( &( *i ).second );
	}
}

status_t AppserverConfig::SetFontConfig( const std::string & cName, const font_properties & cProps )
{
	std::map <std::string, os::font_properties >::iterator i = m_cFontSettings.find( cName );

	if( i == m_cFontSettings.end() )
	{
		return ( -ENOENT );
	}
	else
	{
		( *i ).second = cProps;
		m_bDirty = true;
		return ( 0 );
	}
}
status_t AppserverConfig::AddFontConfig( const std::string & cName, const font_properties & cProps )
{
	std::map <std::string, os::font_properties >::iterator i = m_cFontSettings.find( cName );

	if( i == m_cFontSettings.end() )
	{
		m_cFontSettings.insert( std::pair < std::string, os::font_properties > ( cName, cProps ) );
		return ( 0 );
	}
	else
	{
		( *i ).second = cProps;
		m_bDirty = true;
		return ( 0 );
	}
}
status_t AppserverConfig::DeleteFontConfig( const std::string & cName )
{
	std::map <std::string, os::font_properties >::iterator i = m_cFontSettings.find( cName );

	if( i == m_cFontSettings.end() )
	{
		return ( -ENOENT );
	}
	else
	{
		m_cFontSettings.erase( i );
		m_bDirty = true;
		return ( 0 );
	}

}

static bool match_name( const char *pzName, const char *pzBuffer )
{
	return ( strncmp( pzBuffer, pzName, strlen( pzName ) ) == 0 );
}

/* The text format the appserver used before os::Settings (the old
   /system/config/appserver file): read once, by LoadConfig(), to carry an
   existing installation's settings over */
int AppserverConfig::_LoadLegacyConfig( FILE *hFile, bool bActivateConfig )
{
	int nLine = 0;

	for( ;; )
	{
		char zLineBuf[4096];

		nLine++;

		if( fgets( zLineBuf, 4096, hFile ) == NULL )
		{
			break;
		}
		if( zLineBuf[0] == '#' )
		{
			continue;
		}
		bool bEmpty = true;

		for( int i = 0; zLineBuf[i] != 0; ++i )
		{
			if( isspace( zLineBuf[i] ) == false )
			{
				bEmpty = false;
				break;
			}
		}
		if( bEmpty )
		{
			continue;
		}
		if( match_name( "Desktop", zLineBuf ) )
		{
			int nDesktop, nWidth, nHeight;
			screen_mode sMode;
			char zBackDropPath[1024];
			char zColorSpace[16];
			bool bValid = false;

			if( sscanf( zLineBuf, "Desktop %d = %d %d %f %f %f %f %f %15s %1023s\n", &nDesktop, &nWidth, &nHeight, &sMode.m_vHPos, &sMode.m_vVPos, &sMode.m_vHSize, &sMode.m_vVSize, &sMode.m_vRefreshRate, zColorSpace, zBackDropPath ) == 10 )
			{
				bValid = true;
			}
			else if( sscanf( zLineBuf, "Desktop %d = %d %d %15s %1023s\n", &nDesktop, &nWidth, &nHeight, zColorSpace, zBackDropPath ) == 5 )
			{
				sMode.m_vHPos = 80.0f;
				sMode.m_vVPos = 50.0f;
				sMode.m_vHSize = 70.0f;
				sMode.m_vVSize = 80.0f;
				sMode.m_vRefreshRate = 60.0f;

				bValid = true;
			}
			if( bValid )
			{
				sMode.m_nWidth = nWidth;
				sMode.m_nHeight = nHeight;

				if( strcmp( zColorSpace, "RGB32" ) == 0 )
				{
					sMode.m_eColorSpace = CS_RGB32;
				}
				else if( strcmp( zColorSpace, "RGB24" ) == 0 )
				{
					sMode.m_eColorSpace = CS_RGB24;
				}
				else if( strcmp( zColorSpace, "RGB16" ) == 0 )
				{
					sMode.m_eColorSpace = CS_RGB16;
				}
				else if( strcmp( zColorSpace, "RGB15" ) == 0 )
				{
					sMode.m_eColorSpace = CS_RGB15;
				}
				else if( strcmp( zColorSpace, "CMAP8" ) == 0 )
				{
					sMode.m_eColorSpace = CS_CMAP8;
				}
				else if( strcmp( zColorSpace, "GRAY8" ) == 0 )
				{
					sMode.m_eColorSpace = CS_GRAY8;
				}
				else if( strcmp( zColorSpace, "GRAY1" ) == 0 )
				{
					sMode.m_eColorSpace = CS_GRAY1;
				}
				else if( strcmp( zColorSpace, "YUV422" ) == 0 )
				{
					sMode.m_eColorSpace = CS_YUV422;
				}
				else if( strcmp( zColorSpace, "YUV411" ) == 0 )
				{
					sMode.m_eColorSpace = CS_YUV411;
				}
				else if( strcmp( zColorSpace, "YUV420" ) == 0 )
				{
					sMode.m_eColorSpace = CS_YUV420;
				}
				else if( strcmp( zColorSpace, "YUV444" ) == 0 )
				{
					sMode.m_eColorSpace = CS_YUV444;
				}
				else if( strcmp( zColorSpace, "YUV9" ) == 0 )
				{
					sMode.m_eColorSpace = CS_YUV9;
				}
				else if( strcmp( zColorSpace, "YUV12" ) == 0 )
				{
					sMode.m_eColorSpace = CS_YUV12;
				}
				else
				{
					dbprintf( "Invalid color-space at line %d in appserver config file\n", nLine );
					sMode.m_eColorSpace = CS_RGB16;
				}
				set_desktop_config( nDesktop, sMode, zBackDropPath );
			}
			else
			{
				dbprintf( "Error: Syntax error in appserver config file at line %d\n", nLine );
			}
		}
		if( match_name( "DefaultFont:", zLineBuf ) )
		{
			char zName[1024];
			char zFamily[512];
			char zStyle[512];
			uint32 nFlags;
			float vSize;
			float vShare;
			float vRotation;

			if( sscanf( zLineBuf, "DefaultFont: \"%1023[^\"]\" \"%511[^\"]\" \"%511[^\"]\" %x %f %f %f\n", zName, zFamily, zStyle, &nFlags, &vSize, &vShare, &vRotation ) == 7 )
			{
				AddFontConfig( zName, os::font_properties( zFamily, zStyle, nFlags, vSize, vShare, vRotation ) );
			}
			else
			{
				dbprintf( "Error: Syntax error in appserver config file at line %d\n", nLine );
			}
		}
		if( match_name( "WndDecorator", zLineBuf ) )
		{
			char zPath[1024];

			if( sscanf( zLineBuf, "WndDecorator = %1023s\n", zPath ) == 1 )
			{
				if( bActivateConfig )
				{
					SetWindowDecoratorPath( zPath );
				}
				else
				{
					m_cWindowDecoratorPath = zPath;
				}
			}
			else
			{
				dbprintf( "Error: Syntax error in appserver config file at line %d\n", nLine );
			}
		}
		if( match_name( "PopupSelWin", zLineBuf ) )
		{
			char zValue[64];

			if( sscanf( zLineBuf, "PopupSelWin = %63s\n", zValue ) == 1 )
			{
				m_bPopupSelectedWindows = strcmp( zValue, "true" ) == 0;
			}
			else
			{
				dbprintf( "Error: Syntax error in appserver config file at line %d\n", nLine );
			}
		}

		if( match_name( "DoubleClickDelay", zLineBuf ) )
		{
			bigtime_t nValue;

			if( sscanf( zLineBuf, "DoubleClickDelay = %Ld\n", &nValue ) == 1 )
			{
				m_nDoubleClickDelay = nValue;
			}
			else
			{
				dbprintf( "Error: Syntax error in appserver config file at line %d\n", nLine );
			}
		}
		if( match_name( "Color", zLineBuf ) )
		{
			int i, r, g, b, a;

			if( sscanf( zLineBuf, "Color %d = %d %d %d %d\n", &i, &r, &g, &b, &a ) == 5 )
			{
				__set_default_color( default_color_t( i ), Color32_s( r, g, b, a ) );
			}
			else
			{
				dbprintf( "Error: Syntax error in appserver config file at line %d\n", nLine );
			}
		}

	}
	m_bDirty = false;
	return ( 0 );
}



/* The appserver's settings: an os::Settings file, like the input server's.
   Field names, all per index where there's more than one:
     desktop_width, desktop_height (int32), desktop_color_space (string:
     RGB32, RGB16...), desktop_refresh, desktop_hpos, desktop_vpos,
     desktop_hsize, desktop_vsize (float), desktop_backdrop (string), for
     desktops 0..31;
     font_name, font_family, font_style (string), font_flags (int32),
     font_size, font_shear, font_rotation (float), one per default font;
     window_decorator (string), popup_selected_windows (bool),
     compositing (bool), shadow_screen (bool), compositor_metrics (bool),
     show_repaints (bool), cursor_overlay (bool), motion (int32: 0 full, 1 reduced, 2 off),
     doubleclick_delay (int64, microseconds);
     color (Color32), one per default_color_t, COL_COUNT of them;
     theme (string: a file in /system/config/themes, "" for the user's own
     colours), theme_mode (string: light or dark). */
static const char* const APPSERVER_CONFIG_DIR = "/system/config/appserver";
static const char* const APPSERVER_SETTINGS_FILE = "/system/config/appserver/Settings";
static const char* const APPSERVER_SETTINGS_NEW = "/system/config/appserver/Settings.new";
/* Before os::Settings: a text file where the directory is now */
static const char* const APPSERVER_LEGACY_FILE = "/system/config/appserver";
static const char* const APPSERVER_LEGACY_KEPT = "/system/config/appserver.old";

static const struct
{
	color_space eSpace;
	const char* pzName;
} g_asColorSpaceNames[] = {
	{ CS_RGB32, "RGB32" }, { CS_RGB24, "RGB24" }, { CS_RGB16, "RGB16" }, { CS_RGB15, "RGB15" },
	{ CS_CMAP8, "CMAP8" }, { CS_GRAY8, "GRAY8" }, { CS_GRAY1, "GRAY1" }, { CS_YUV422, "YUV422" },
	{ CS_YUV411, "YUV411" }, { CS_YUV420, "YUV420" }, { CS_YUV444, "YUV444" }, { CS_YUV9, "YUV9" },
	{ CS_YUV12, "YUV12" }
};

static const char* color_space_name( color_space eSpace )
{
	for( uint i = 0; i < sizeof( g_asColorSpaceNames ) / sizeof( g_asColorSpaceNames[0] ); ++i )
	{
		if( g_asColorSpaceNames[i].eSpace == eSpace )
			return ( g_asColorSpaceNames[i].pzName );
	}
	return ( "INV" );
}

static color_space color_space_from_name( const char* pzName )
{
	for( uint i = 0; i < sizeof( g_asColorSpaceNames ) / sizeof( g_asColorSpaceNames[0] ); ++i )
	{
		if( strcmp( g_asColorSpaceNames[i].pzName, pzName ) == 0 )
			return ( g_asColorSpaceNames[i].eSpace );
	}
	dbprintf( "Invalid color space %s in the appserver settings\n", pzName );
	return ( CS_RGB16 );
}

/* The defaults of a new installation (what the image's text config file
   used to set) */
void AppserverConfig::_ApplyDefaults( bool bActivateConfig )
{
	screen_mode sMode;

	sMode.m_nWidth = 1024;
	sMode.m_nHeight = 768;
	sMode.m_eColorSpace = CS_RGB32;
	sMode.m_vRefreshRate = 60.0f;
	sMode.m_vHPos = 80.0f;
	sMode.m_vVPos = 50.0f;
	sMode.m_vHSize = 70.0f;
	sMode.m_vVSize = 80.0f;
	for( int i = 0; i < 32; ++i )
	{
		set_desktop_config( i, sMode, "" );
	}

	_AddDefaultFonts();

	const char* pzDecorator = "/system/drivers/appserver/decorators/Pyro";
	if( bActivateConfig )
		SetWindowDecoratorPath( pzDecorator );
	else
		m_cWindowDecoratorPath = pzDecorator;
	m_bPopupSelectedWindows = true;
	m_nDoubleClickDelay = 500000LL;

	static const Color32_s asColors[] = {
		Color32_s( 211, 211, 211, 255 ), Color32_s( 255, 255, 255, 255 ), Color32_s( 150, 150, 150, 255 ),
		Color32_s( 102, 136, 227, 255 ), Color32_s( 211, 211, 211, 255 ), Color32_s( 0, 0, 0, 255 ),
		Color32_s( 0, 0, 0, 255 ), Color32_s( 215, 215, 215, 255 ), Color32_s( 101, 134, 247, 255 ),
		Color32_s( 120, 120, 120, 255 ), Color32_s( 211, 211, 211, 255 ), Color32_s( 211, 211, 215, 255 ),
		Color32_s( 0, 0, 0, 255 ), Color32_s( 0, 0, 0, 255 ), Color32_s( 186, 199, 227, 255 ),
		Color32_s( 255, 255, 255, 255 ), Color32_s( 0, 204, 0, 255 ), Color32_s( 100, 100, 100, 255 ),
		Color32_s( 0, 0, 0, 255 ), Color32_s( 255, 255, 255, 255 ), Color32_s( 0, 50, 200, 255 ),
		Color32_s( 255, 255, 255, 255 )
	};
	for( int i = 0; i < COL_COUNT && i < int( sizeof( asColors ) / sizeof( asColors[0] ) ); ++i )
	{
		__set_default_color( default_color_t( i ), asColors[i] );
	}

	// A new installation: the Pyro theme, light (the classic colours above
	// stay if its file is missing)
	if( _ApplyTheme( "Pyro", "light" ) == 0 )
	{
		m_cTheme = "Pyro";
		m_cThemeMode = "light";
	}
}

void AppserverConfig::_FromSettings( const os::Settings& cSettings, bool bActivateConfig )
{
	for( int i = 0; i < 32; ++i )
	{
		int32 nWidth = cSettings.GetInt32( "desktop_width", -1, i );
		if( nWidth <= 0 )
			continue;

		screen_mode sMode;
		sMode.m_nWidth = nWidth;
		sMode.m_nHeight = cSettings.GetInt32( "desktop_height", 480, i );
		sMode.m_eColorSpace = color_space_from_name( cSettings.GetString( "desktop_color_space", "RGB16", i ).c_str() );
		sMode.m_vRefreshRate = cSettings.GetFloat( "desktop_refresh", 60.0f, i );
		sMode.m_vHPos = cSettings.GetFloat( "desktop_hpos", 80.0f, i );
		sMode.m_vVPos = cSettings.GetFloat( "desktop_vpos", 50.0f, i );
		sMode.m_vHSize = cSettings.GetFloat( "desktop_hsize", 70.0f, i );
		sMode.m_vVSize = cSettings.GetFloat( "desktop_vsize", 80.0f, i );
		set_desktop_config( i, sMode, cSettings.GetString( "desktop_backdrop", "", i ).c_str() );
	}

	int nFonts = 0;
	if( cSettings.GetNameInfo( "font_name", NULL, &nFonts ) != 0 )
		nFonts = 0;
	for( int i = 0; i < nFonts; ++i )
	{
		AddFontConfig( cSettings.GetString( "font_name", "", i ).c_str(),
		               os::font_properties( cSettings.GetString( "font_family", "", i ).c_str(),
		                                    cSettings.GetString( "font_style", "", i ).c_str(),
		                                    cSettings.GetInt32( "font_flags", FPF_SYSTEM | FPF_SMOOTHED, i ),
		                                    cSettings.GetFloat( "font_size", 8.0f, i ),
		                                    cSettings.GetFloat( "font_shear", 0.0f, i ),
		                                    cSettings.GetFloat( "font_rotation", 0.0f, i ) ) );
	}

	os::String cDecorator = cSettings.GetString( "window_decorator", "" );
	if( cDecorator != "" )
	{
		if( bActivateConfig )
			SetWindowDecoratorPath( cDecorator.c_str() );
		else
			m_cWindowDecoratorPath = cDecorator.c_str();
	}
	m_bPopupSelectedWindows = cSettings.GetBool( "popup_selected_windows", m_bPopupSelectedWindows );
	m_bCompositing = cSettings.GetBool( "compositing", m_bCompositing );
	/* Read when the TopLayer is made (or the screen mode changes) */
	m_bShadowScreen = cSettings.GetBool( "shadow_screen", m_bShadowScreen );
	m_bCompositorMetrics = cSettings.GetBool( "compositor_metrics", m_bCompositorMetrics );
	g_bCompositorMetrics = m_bCompositorMetrics;
	m_bShowRepaints = cSettings.GetBool( "show_repaints", m_bShowRepaints );
	g_bShowRepaints = m_bShowRepaints;
	m_bCursorOverlay = cSettings.GetBool( "cursor_overlay", m_bCursorOverlay );
	m_nMotion = std::max( 0, std::min( 2, int( cSettings.GetInt32( "motion", m_nMotion ) ) ) );
	m_nDoubleClickDelay = cSettings.GetInt64( "doubleclick_delay", m_nDoubleClickDelay );

	for( int i = 0; i < COL_COUNT; ++i )
	{
		__set_default_color( default_color_t( i ), cSettings.GetColor32( "color", get_default_color( default_color_t( i ) ), i ) );
	}

	// The theme over the saved colours, so a changed theme file shows.
	// Settings from before themes have no "theme": their colours stay.
	m_cTheme = cSettings.GetString( "theme", "" ).c_str();
	m_cThemeMode = cSettings.GetString( "theme_mode", "light" ).c_str();
	if( m_cTheme != "" && _ApplyTheme( m_cTheme, m_cThemeMode ) != 0 )
		m_cTheme = "";
}

/* Reads /system/config/appserver/Settings.  The first time, it carries the
   old text file (/system/config/appserver) over, keeping it as
   appserver.old; with neither, a new installation gets the defaults.  Both
   of those write the Settings file at once.  bActivateConfig: also load the
   decorator (the appserver is running), not just remember its path. */
int AppserverConfig::LoadConfig( bool bActivateConfig )
{
	struct stat sStat;

	if( stat( APPSERVER_LEGACY_FILE, &sStat ) == 0 && S_ISREG( sStat.st_mode ) )
	{
		FILE* hFile = fopen( APPSERVER_LEGACY_FILE, "r" );
		if( hFile != NULL )
		{
			dbprintf( "Converting %s to os::Settings (%s)\n", APPSERVER_LEGACY_FILE, APPSERVER_SETTINGS_FILE );
			_LoadLegacyConfig( hFile, bActivateConfig );
			fclose( hFile );
		}
		if( rename( APPSERVER_LEGACY_FILE, APPSERVER_LEGACY_KEPT ) != 0 )
		{
			dbprintf( "Error: could not move %s aside: %s\n", APPSERVER_LEGACY_FILE, strerror( errno ) );
			return ( -1 );
		}
		return ( SaveConfig() );
	}

	os::Settings* pcSettings = NULL;
	try
	{
		pcSettings = new os::Settings( new os::File( APPSERVER_SETTINGS_FILE, O_RDONLY ) );
	}
	catch( ... )
	{
		pcSettings = NULL;
	}
	if( pcSettings == NULL || pcSettings->Load() != 0 )
	{
		delete pcSettings;
		dbprintf( "No appserver settings (%s): using the defaults\n", APPSERVER_SETTINGS_FILE );
		_ApplyDefaults( bActivateConfig );
		return ( SaveConfig() );
	}
	_FromSettings( *pcSettings, bActivateConfig );
	delete pcSettings;
	m_bDirty = false;
	return ( 0 );
}

/* Writes the settings to Settings.new, then renames it over Settings, so a
   crash halfway never leaves a broken file */
int AppserverConfig::SaveConfig()
{
	if( os::Directory::Create( APPSERVER_CONFIG_DIR, S_IRWXU | S_IRGRP | S_IXGRP | S_IROTH | S_IXOTH ) < 0 )
	{
		dbprintf( "Error: could not create %s: %s\n", APPSERVER_CONFIG_DIR, strerror( errno ) );
		return ( -1 );
	}

	os::Settings* pcSettings;
	try
	{
		pcSettings = new os::Settings( new os::File( APPSERVER_SETTINGS_NEW, O_WRONLY | O_CREAT | O_TRUNC ) );
	}
	catch( ... )
	{
		dbprintf( "Error: could not write %s: %s\n", APPSERVER_SETTINGS_NEW, strerror( errno ) );
		return ( -1 );
	}

	for( int i = 0; i < 32; ++i )
	{
		screen_mode sMode;
		std::string cBackdropPath;

		get_desktop_config( &i, &sMode, &cBackdropPath );
		pcSettings->SetInt32( "desktop_width", sMode.m_nWidth, i );
		pcSettings->SetInt32( "desktop_height", sMode.m_nHeight, i );
		pcSettings->SetString( "desktop_color_space", color_space_name( sMode.m_eColorSpace ), i );
		pcSettings->SetFloat( "desktop_refresh", sMode.m_vRefreshRate, i );
		pcSettings->SetFloat( "desktop_hpos", sMode.m_vHPos, i );
		pcSettings->SetFloat( "desktop_vpos", sMode.m_vVPos, i );
		pcSettings->SetFloat( "desktop_hsize", sMode.m_vHSize, i );
		pcSettings->SetFloat( "desktop_vsize", sMode.m_vVSize, i );
		pcSettings->SetString( "desktop_backdrop", cBackdropPath.c_str(), i );
	}

	int nFont = 0;
	std::map <std::string, os::font_properties >::iterator cIterator;
	for( cIterator = m_cFontSettings.begin(); cIterator != m_cFontSettings.end(); ++cIterator, ++nFont )
	{
		const os::font_properties& cProps = ( *cIterator ).second;

		pcSettings->SetString( "font_name", ( *cIterator ).first.c_str(), nFont );
		pcSettings->SetString( "font_family", cProps.m_cFamily.c_str(), nFont );
		pcSettings->SetString( "font_style", cProps.m_cStyle.c_str(), nFont );
		pcSettings->SetInt32( "font_flags", cProps.m_nFlags, nFont );
		pcSettings->SetFloat( "font_size", cProps.m_vSize, nFont );
		pcSettings->SetFloat( "font_shear", cProps.m_vShear, nFont );
		pcSettings->SetFloat( "font_rotation", cProps.m_vRotation, nFont );
	}

	pcSettings->SetString( "window_decorator", m_cWindowDecoratorPath.c_str() );
	pcSettings->SetBool( "popup_selected_windows", m_bPopupSelectedWindows );
	pcSettings->SetBool( "compositing", m_bCompositing );
	pcSettings->SetBool( "shadow_screen", m_bShadowScreen );
	pcSettings->SetBool( "compositor_metrics", m_bCompositorMetrics );
	pcSettings->SetBool( "show_repaints", m_bShowRepaints );
	pcSettings->SetBool( "cursor_overlay", m_bCursorOverlay );
	pcSettings->SetInt32( "motion", m_nMotion );
	pcSettings->SetInt64( "doubleclick_delay", m_nDoubleClickDelay );

	for( int i = 0; i < COL_COUNT; ++i )
	{
		pcSettings->SetColor32( "color", get_default_color( default_color_t( i ) ), i );
	}
	pcSettings->SetString( "theme", m_cTheme.c_str() );
	pcSettings->SetString( "theme_mode", m_cThemeMode.c_str() );

	status_t nError = pcSettings->Save();
	delete pcSettings;
	if( nError != 0 || rename( APPSERVER_SETTINGS_NEW, APPSERVER_SETTINGS_FILE ) != 0 )
	{
		dbprintf( "Error: could not save %s\n", APPSERVER_SETTINGS_FILE );
		return ( -1 );
	}
	m_bDirty = false;
	return ( 0 );
}
