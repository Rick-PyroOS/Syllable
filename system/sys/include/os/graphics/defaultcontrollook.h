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

#ifndef __GRAPHICS_DEFAULTCONTROLLOOK_H_
#define __GRAPHICS_DEFAULTCONTROLLOOK_H_

#include <graphics/controllook.h>
#include <graphics/colour.h>

namespace graphics
{

/** The built-in look, drawn in C++ with the system colours.
 * \par Description:
 *	Uses the colours from os::get_default_color() (graphics::Colour's
 *	COL_* values), so it follows the colour preferences.
 * \par
 *	Every control is drawn: buttons (plain, flat, accent and destructive),
 *	check boxes, radio buttons, scroll bars, sliders, progress bars,
 *	dropdowns, menus, frames, splitters, calendars, alert icons, the text
 *	field parts and the list parts.  The accent is the selection colour
 *	(Pyro's ember in its themes).
 * \sa ControlLook
 *****************************************************************************/
class DefaultControlLook : public ControlLook
{
public:
	DefaultControlLook();
	virtual ~DefaultControlLook();

	virtual void DrawBackground( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState );
	virtual void DrawLabel( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, const os::String& cLabel, uint32 nState, eAlignmentMode eAlign = TEXTLAYOUT_ALIGN_CENTER, eVertAlignmentMode eVertAlign = TEXTLAYOUT_ALIGN_MIDDLE );
	virtual void DrawFocusRing( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState );
	virtual void DrawArrow( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, ArrowDirection eDirection, uint32 nState );
	virtual void DrawButton( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState );
	virtual os::Rect GetButtonPadding( os::View* pcView );
	virtual void DrawCheckBox( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState );
	virtual void DrawRadioButton( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState );
	virtual os::Point GetIndicatorSize( os::View* pcView );
	virtual float GetIndicatorSpacing( os::View* pcView );
	virtual void DrawScrollBarTrack( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, os::orientation eOrientation, uint32 nState );
	virtual void DrawScrollBarThumb( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, os::orientation eOrientation, uint32 nState );
	virtual void DrawScrollBarButton( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, ArrowDirection eDirection, uint32 nState );
	virtual float GetScrollBarSize( os::View* pcView );
	virtual void DrawSliderTrack( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, const os::Rect& cFill, os::orientation eOrientation, uint32 nState );
	virtual void DrawSliderKnob( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, os::orientation eOrientation, uint32 nState );
	virtual void DrawSliderTicks( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, int nCount, os::orientation eOrientation, uint32 nState );
	virtual os::Point GetSliderKnobSize( os::View* pcView, os::orientation eOrientation );
	virtual void DrawProgressBar( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, float vProgress, os::orientation eOrientation, uint32 nState );
	virtual void DrawTextField( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState );
	virtual os::Rect GetTextFieldInsets( os::View* pcView );
	virtual void DrawSpinnerButton( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, ArrowDirection eDirection, uint32 nState );
	virtual void DrawDropdownButton( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState );
	virtual void DrawTabBar( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState );
	virtual void DrawTab( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nPosition, uint32 nState );
	virtual void DrawTabPage( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState );
	virtual float GetTabBarHeight( os::View* pcView );
	virtual void DrawMenuBar( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState );
	virtual void DrawMenuBackground( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState );
	virtual void DrawMenuItem( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState );
	virtual void DrawMenuSeparator( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState );
	virtual void DrawListHeader( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState );
	virtual void DrawListColumn( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState );
	virtual void DrawListRow( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, int nRow, uint32 nState );
	virtual void DrawTreeExpander( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState );
	virtual void DrawGroupFrame( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, const os::Rect& cLabelRect, uint32 nState );
	virtual void DrawSeparator( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, os::orientation eOrientation, uint32 nState );
	virtual float GetSeparatorThickness( os::View* pcView );
	virtual void DrawSplitter( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, os::orientation eOrientation, uint32 nState );
	virtual void DrawToolBar( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState );
	virtual void DrawStatusBar( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState );
	virtual void DrawStatusBarPanel( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState );
	virtual void DrawToolTip( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState );

protected:
	/** cResult = cColour with each channel multiplied by vFactor (> 1 lightens, < 1 darkens), clamped to 0..1. */
	static void Shade( Colour& cResult, const Colour& cColour, double vFactor );
	/** cResult = cA * ( 1 - vMix ) + cB * vMix. */
	static void Blend( Colour& cResult, const Colour& cA, const Colour& cB, double vMix );
	/** The corner radius used for buttons and fields. */
	virtual int GetCornerRadius( os::View* pcView ) const;
	/** True when the appserver's theme mode is "dark".  Asked once, then
	 *  cached until ColorConfigChanged(). */
	bool IsDarkMode();
	/** The appserver's theme name ("" for none).  Asked once with the
	 *  mode, and cached until ColorConfigChanged(). */
	os::String GetThemeName();
	/** Draw the theme's glyph pzName (<theme>/controls/<pzName>.svg, else
	 *  Pyro's) in cTint, fitted to cRect.
	 * \return false, drawing nothing, if neither theme has the glyph;
	 *	draw a fallback in code then. */
	bool DrawThemeGlyph( Graphics& cGraphics, const char* pzName, const os::Rect& cRect, const Colour& cTint );

public:
	virtual void ColorConfigChanged();

	virtual os::Rect GetTextFieldContentRect( os::View* pcView, const os::Rect& cFrame, uint32 nState );
	virtual void DrawCaret( Graphics& cGraphics, os::View* pcView, const os::Rect& cCaret, uint32 nState );
	virtual float GetCaretWidth( os::View* pcView );
	virtual void GetSelectionColours( os::View* pcView, uint32 nState, Colour& cBackground, Colour& cText );
	virtual void DrawFieldGlyph( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, FieldGlyph eGlyph, uint32 nState );

	virtual void DrawSectionHeader( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, const os::String& cTitle, uint32 nState );
	virtual os::Point GetKeyCapSize( os::View* pcView, const os::String& cKeys );
	virtual void DrawKeyCap( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, const os::String& cKeys, uint32 nState );
	virtual void DrawGridTile( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState );

	virtual void DrawProgressBarBusy( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, float vPhase, os::orientation eOrientation, uint32 nState );
	virtual os::Rect GetMenuItemPadding( os::View* pcView );
	virtual void DrawAlertIcon( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, AlertIcon eIcon, uint32 nState );
	virtual void DrawCalendarDay( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState );
	virtual float GetSplitterThickness( os::View* pcView );

	/** The accent fill (COL_SELECTION) and the text drawn on it
	 *  (COL_SELECTION_TEXT), faded towards the window's colour when
	 *  nState has STATE_DISABLED. */
	void GetAccentColours( uint32 nState, Colour& cAccent, Colour& cOnAccent );
	/** The theme's "error" colour, else a red that reads on light and dark. */
	void GetErrorColour( Colour& cColour );
	/** A quiet line colour: towards COL_SHINE on a dark theme and COL_SHADOW
	 *  on a light one, vMix of the way from COL_NORMAL. */
	void GetLineColour( Colour& cColour, double vMix );

protected:
	/** The theme's control colour pzName (warning, error, caret,
	 *  selection_inactive, selection_inactive_text) for the current mode,
	 *  from the "controls" object of the mode in
	 *  /system/config/themes/<theme>.json.  Read once, with the mode, and
	 *  cached until ColorConfigChanged().
	 * \return false, leaving cColour alone, if the theme doesn't set it. */
	bool GetThemeControlColour( const char* pzName, Colour& cColour );

	/** The box of a check box (bRound false) or radio button, without its mark. */
	void DrawIndicatorBox( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState, bool bRound );
	/** A progress bar's empty trough. */
	void DrawProgressTrough( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState );
	/** The done part cDone of a progress bar, clipped to cTrough. */
	void FillProgress( Graphics& cGraphics, const os::Rect& cTrough, const os::Rect& cDone, uint32 nState );

private:
	class Private;
	Private* m;
};

} // End of namespace

#endif	// __GRAPHICS_DEFAULTCONTROLLOOK_H_
