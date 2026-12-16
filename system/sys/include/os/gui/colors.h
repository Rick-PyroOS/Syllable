/*  libos - the highlevel API library for Pyro
 *  Copyright (C) 1999 - 2001 Kurt Skauen
 *  Copyright (C) 2003 - 2004 The Syllable Team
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

#ifndef	__F_GUI_COLORS_H__
#define	__F_GUI_COLORS_H__

/** \file gui/colors.h
 * \par Description:
 *	The system palette (the user's or the theme's colours, one per
 *	default_color_t role) and the theme's gradients.  Moved out of
 *	gui/view.h, which still includes it.
 *****************************************************************************/

#include <gui/gfxtypes.h>

namespace os
{

class Message;

/** The roles of the system palette: get_default_color() gives the colour
 *  the user or the theme chose for each. */
enum default_color_t
{
    COL_NORMAL,
    COL_SHINE,
    COL_SHADOW,
    COL_SEL_WND_BORDER,
    COL_NORMAL_WND_BORDER,
    COL_MENU_TEXT,
    COL_SEL_MENU_TEXT,
    COL_MENU_BACKGROUND,
    COL_SEL_MENU_BACKGROUND,
    COL_SCROLLBAR_BG,
    COL_SCROLLBAR_KNOB,
    COL_LISTVIEW_TAB,
    COL_LISTVIEW_TAB_TEXT,
    COL_ICON_TEXT,
    COL_ICON_SELECTED,
	COL_ICON_BG,
	COL_FOCUS,
    COL_DISABLED,
    COL_TEXT,			// text on COL_NORMAL and in lists and text fields
    COL_TEXT_BACKGROUND,	// lists, text fields, dropdown lists
    COL_SELECTION,		// the highlighted (focused) row or selection
    COL_SELECTION_TEXT,		// text on COL_SELECTION
    COL_COUNT
};

Color32_s get_default_color( default_color_t nColor );
void set_default_color( default_color_t nColor, const Color32_s& sColor );

/** The theme's gradient pzName: its colours from the top (or left) to the
 *  bottom (or right).  The Pyro theme has "title_active", "title", "accent",
 *  "button_hover", "button_pressed", "close_hover" and "close_pressed"; a
 *  theme may add others.  False, and *psFrom and *psTo left alone, when the
 *  theme has no such gradient (or the colours are the user's own, not a
 *  theme's): draw a blend of the system colours instead.  The appserver sends
 *  them with the colours, and again when the theme changes. */
bool get_default_gradient( const char* pzName, Color32_s* psFrom, Color32_s* psTo );

/** \internal Sets a palette colour without telling anyone (Application and
 *  the appserver's config). */
void __set_default_color( default_color_t nColor, const Color32_s& sColor );
/** \internal Replaces the gradients with those in cMsg: "<prefix>gradient_names"
 *  (strings) and "<prefix>gradients" (two Color32_s per name).  True if they changed. */
bool __set_default_gradients( const Message& cMsg, const char* pzPrefix );

} // end of namespace os

#endif	// __F_GUI_COLORS_H__
