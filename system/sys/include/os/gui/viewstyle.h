/*  libos - the highlevel API library for Pyro
 *  Copyright (C) 2026 The Pyro developers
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

#ifndef __F_GUI_VIEWSTYLE_H__
#define __F_GUI_VIEWSTYLE_H__

namespace os
{
#if 0	// Fool Emacs auto-indent
}
#endif

/** \file gui/viewstyle.h
 * Per-view style: the colours and corner radius one control is drawn with,
 * in place of the theme's.  Set them with View::SetStyleColour(),
 * View::SetCornerRadius() and View::SetStyleClass(); the control look
 * (graphics::ControlLook) reads them.
 *
 * A colour is found in this order, the first that is set winning:
 *	-# the view's own colour for the state it is in;
 *	-# the view's style class, in the application's style file
 *	   (Application::LoadStyle()), then in the theme;
 *	-# the view's own normal colour (and its class's), from which the
 *	   look works out the hover, pressed and disabled shades;
 *	-# the application's style file's "controls", then the theme's;
 *	-# the look's own colour from the palette.
 *
 * In a theme or style file, a class is an object in "classes" (in each
 * mode, or at the top of a style file for every mode).  Its keys are the
 * role names below, alone for the normal state or followed by a state,
 * and "radius":
 * \code
 *	"classes": {
 *		"close":  { "background_hover": "#e8432e", "icon_hover": "#ffffff", "radius": "pill" },
 *		"danger": { "background": "#c62828", "text": "#ffffff" }
 *	}
 * \endcode
 * Styles are not inherited by child views: give the children the class.
 */

/** What a style colour is for */
enum style_role
{
	STYLE_TEXT,			///< "text": the label or the text
	STYLE_BACKGROUND,		///< "background": the fill behind it (a button's face, a field's background, a check box's box)
	STYLE_BORDER,			///< "border": the frame line
	STYLE_ICON,			///< "icon": the tint of glyphs and marks (arrows, a check mark); the text colour if not set
	STYLE_CARET,			///< "caret": the text cursor
	STYLE_SELECTION,		///< "selection": the background of selected text
	STYLE_SELECTION_TEXT,		///< "selection_text": selected text
	STYLE_PLACEHOLDER,		///< "placeholder": the hint in an empty field
	STYLE_FOCUS,			///< "focus": the focus ring
	STYLE_HOVER_BACKGROUND,		///< "hover_background": the wash a flat button shows under the mouse
	STYLE_ROLE_COUNT
};

/** Which state a style colour is for */
enum style_state
{
	STYLE_NORMAL,			///< (no suffix) at rest; the others fall back to it
	STYLE_HOVER,			///< "_hover": the mouse is over it
	STYLE_PRESSED,			///< "_pressed": held down
	STYLE_CHECKED,			///< "_checked": on (toggle buttons, check boxes, radio buttons)
	STYLE_DISABLED,			///< "_disabled": not enabled
	STYLE_FOCUSED,			///< "_focused": it has the keyboard focus
	STYLE_STATE_COUNT
};

/** View::SetCornerRadius(): the look's (and theme's) radius */
static const float RADIUS_THEME = -1.0f;
/** View::SetCornerRadius(): half the control's height, a pill */
static const float RADIUS_PILL = -2.0f;

/** The corners, for View::GetCornerRadius() */
enum view_corner
{
	CORNER_TOP_LEFT,
	CORNER_TOP_RIGHT,
	CORNER_BOTTOM_RIGHT,
	CORNER_BOTTOM_LEFT
};

/** The name of a role in a theme or style file ("text", "background"...) */
const char* style_role_name( style_role eRole );
/** The suffix of a state in a theme or style file ("", "_hover"...) */
const char* style_state_suffix( style_state eState );

} // end of namespace

#endif // __F_GUI_VIEWSTYLE_H__
