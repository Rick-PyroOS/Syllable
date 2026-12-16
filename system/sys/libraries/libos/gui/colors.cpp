/*  libsyllable.so - the highlevel API library for Syllable
 *  Copyright (C) 1999 - 2001 Kurt Skauen
 *  Copyright (C) 2003 The Syllable Team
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

#include <algorithm>
#include <cmath>
#include <string.h>
#include <stdio.h>
#include <atheos/types.h>

#include <gui/window.h>
#include <gui/view.h>
#include <gui/scrollbar.h>
#include <util/application.h>
#include <util/message.h>
#include <util/string.h>
#include <atheos/time.h>
#include <gui/stringview.h>
#include <gui/font.h>
#include <gui/bitmap.h>
#include <gui/tooltip.h>
#include <appserver/protocol.h>
#include <util/appserverconfig.h>
#include <macros.h>
#include <util/locker.h>

#include <map>
#include <memory>
#include <gui/animate.h>
#include <string>

using namespace os;


static Color32_s g_asDefaultColors[] = {
	Color32_s( 0xaa, 0xaa, 0xaa, 0xff ),	// COL_NORMAL
	Color32_s( 0xff, 0xff, 0xff, 0xff ),	// COL_SHINE
	Color32_s( 0x00, 0x00, 0x00, 0xff ),	// COL_SHADOW
	Color32_s( 0x66, 0x88, 0xbb, 0xff ),	// COL_SEL_WND_BORDER
	Color32_s( 0x78, 0x78, 0x78, 0xff ),	// COL_NORMAL_WND_BORDER
	Color32_s( 0x00, 0x00, 0x00, 0xff ),	// COL_MENU_TEXT
	Color32_s( 0x00, 0x00, 0x00, 0xff ),	// COL_SEL_MENU_TEXT
	Color32_s( 0xcc, 0xcc, 0xcc, 0xff ),	// COL_MENU_BACKGROUND
	Color32_s( 0x66, 0x88, 0xbb, 0xff ),	// COL_SEL_MENU_BACKGROUND
	Color32_s( 0x78, 0x78, 0x78, 0xff ),	// COL_SCROLLBAR_BG
	Color32_s( 0xaa, 0xaa, 0xaa, 0xff ),	// COL_SCROLLBAR_KNOB
	Color32_s( 0x78, 0x78, 0x78, 0xff ),	// COL_LISTVIEW_TAB
	Color32_s( 0xff, 0xff, 0xff, 0xff ),	// COL_LISTVIEW_TAB_TEXT
	Color32_s( 0x00, 0x00, 0x00, 0xff ),    // COL_ICON_TEXT
	Color32_s( 0xBA, 0xC7, 0xE3, 0xff ),    // COL_ICON_SELECTED
	Color32_s( 0xff, 0xff, 0xff, 0xff ),	// COL_ICON_BACKGROUND
	Color32_s( 0x00, 0xCC, 0x00, 0xff ),    // COL_FOCUS
	Color32_s( 100, 100, 100, 0xff), 		// COL_DISABLED
	Color32_s( 0x00, 0x00, 0x00, 0xff ),	// COL_TEXT
	Color32_s( 0xff, 0xff, 0xff, 0xff ),	// COL_TEXT_BACKGROUND
	Color32_s( 0x00, 0x32, 0xc8, 0xff ),	// COL_SELECTION
	Color32_s( 0xff, 0xff, 0xff, 0xff ),	// COL_SELECTION_TEXT

};

/** Get the value of one of the standard system colors.
 * \par Description:
 *	Call this function to obtain one of the user-configurable
 *	system colors. This should be used whenever possible instead
 *	of hardcoding colors to make it possible for the user to
 *	customize the look.
 * \par Note:
 * \par Warning:
 * \param nColor - One of the COL_xxx enums from default_color_t
 * \return
 *	The current color for the given system pen.
 * \sa
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

Color32_s os::get_default_color( default_color_t nColor )
{
	return ( g_asDefaultColors[nColor] );
}

/** \internal */

void os::__set_default_color( default_color_t nColor, const Color32_s & sColor )
{
	g_asDefaultColors[nColor] = sColor;
}

/* The theme's gradients (get_default_gradient()), from the appserver */
struct DefaultGradient
{
	Color32_s sFrom;
	Color32_s sTo;
};
static std::map<std::string, DefaultGradient> g_cDefaultGradients;
static Locker g_cDefaultGradientLock( "default_gradients" );

bool os::get_default_gradient( const char* pzName, Color32_s* psFrom, Color32_s* psTo )
{
	AutoLocker cLock( &g_cDefaultGradientLock );
	std::map<std::string, DefaultGradient>::const_iterator i = g_cDefaultGradients.find( pzName );
	if( i == g_cDefaultGradients.end() )
		return ( false );
	*psFrom = i->second.sFrom;
	*psTo = i->second.sTo;
	return ( true );
}

static bool same_color32( const Color32_s& a, const Color32_s& b )
{
	return ( a.red == b.red && a.green == b.green && a.blue == b.blue && a.alpha == b.alpha );
}

bool os::__set_default_gradients( const Message& cMsg, const char* pzPrefix )
{
	const std::string cNames = std::string( pzPrefix ) + "gradient_names";
	const std::string cColors = std::string( pzPrefix ) + "gradients";

	std::map<std::string, DefaultGradient> cNew;
	String cName;
	for( int i = 0; cMsg.FindString( cNames.c_str(), &cName, i ) == 0; ++i )
	{
		DefaultGradient sGradient;
		if( cMsg.FindColor32( cColors.c_str(), &sGradient.sFrom, 2 * i ) != 0 ||
			cMsg.FindColor32( cColors.c_str(), &sGradient.sTo, 2 * i + 1 ) != 0 )
			break;
		cNew[cName.c_str()] = sGradient;
	}

	AutoLocker cLock( &g_cDefaultGradientLock );
	bool bChanged = cNew.size() != g_cDefaultGradients.size();
	for( std::map<std::string, DefaultGradient>::const_iterator i = cNew.begin(); !bChanged && i != cNew.end(); ++i )
	{
		std::map<std::string, DefaultGradient>::const_iterator j = g_cDefaultGradients.find( i->first );
		bChanged = j == g_cDefaultGradients.end() || !same_color32( i->second.sFrom, j->second.sFrom ) ||
				   !same_color32( i->second.sTo, j->second.sTo );
	}
	g_cDefaultGradients.swap( cNew );
	return ( bChanged );
}

void os::set_default_color( default_color_t nColor, const Color32_s & sColor )
{
	g_asDefaultColors[nColor] = sColor;
}
