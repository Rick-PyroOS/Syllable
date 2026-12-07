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

#ifndef __GRAPHICS_CONTROLLOOK_H_
#define __GRAPHICS_CONTROLLOOK_H_

#include <atheos/types.h>
#include <gui/rect.h>
#include <gui/point.h>
#include <gui/guidefines.h>
#include <util/string.h>
#include <graphics/graphics_base.h>
#include <graphics/textlayout.h>

namespace os
{
	class View;
}

namespace graphics
{

/** How every libos control draws itself.
 * \par Description:
 *	Controls don't draw themselves.  In Paint( const Rect&, Graphics& )
 *	they work out their state and their parts' rectangles, and call the
 *	current look, ControlLook::Get(), once per part.  Changing the look
 *	(SetLook()) changes every control.
 * \par
 *	DefaultControlLook is the built-in look, in C++.  A CSS look will
 *	implement the same interface later: that's why every method takes
 *	the os::View that is drawing.  A C++ look only needs the rectangle
 *	and the state; a CSS look uses the view to find the widget's place
 *	in the tree (its type, name, classes, parents and siblings).
 * \par
 *	Rectangles are in the view's coordinates, in logical points
 *	(the appserver scales them on HiDPI screens).  The Get...()
 *	methods give metrics, so controls can size themselves from the look.
 * \sa DefaultControlLook
 *****************************************************************************/
class ControlLook
{
public:
	/** State flags, or'ed together into the nState arguments. */
	enum State
	{
		STATE_NORMAL		= 0,
		STATE_DISABLED		= 0x0001,	///< Not enabled (Control::IsEnabled() is false)
		STATE_HOVER			= 0x0002,	///< The mouse is over it
		STATE_ACTIVE		= 0x0004,	///< Pressed: the mouse button or key is down on it
		STATE_FOCUSED		= 0x0008,	///< It has the keyboard focus
		STATE_CHECKED		= 0x0010,	///< On: check boxes, radio buttons, toggle buttons, expanded tree nodes
		STATE_PARTIAL		= 0x0020,	///< Neither on nor off (a tri-state check box)
		STATE_DEFAULT		= 0x0040,	///< The window's default button
		STATE_SELECTED		= 0x0080,	///< Selected: list rows, the current tab, the open menu item
		STATE_INACTIVE_WINDOW	= 0x0100,	///< Its window doesn't have the focus
		STATE_WARNING		= 0x0200,	///< A text field whose content may be wrong (validation): an amber ring
		STATE_ERROR			= 0x0400,	///< A text field whose content is wrong (validation): a red ring; wins over STATE_WARNING
		STATE_NO_FRAME		= 0x0800,	///< A text field drawn without its frame and background (a borderless search box)
		STATE_FLAT			= 0x1000,	///< A button with no frame until the mouse is over it (toolbar and icon buttons)
		STATE_ACCENT		= 0x2000,	///< A button filled with the accent colour (the main action of a dialog)
		STATE_DESTRUCTIVE	= 0x4000,	///< A button whose action destroys something: drawn in the error colour
		STATE_ON_ACCENT		= 0x8000	///< DrawLabel(): text drawn on an accent fill, in the selection's text colour
	};

	/** The way an arrow points. */
	enum ArrowDirection
	{
		ARROW_UP,
		ARROW_DOWN,
		ARROW_LEFT,
		ARROW_RIGHT
	};

	/** Where a tab is in its tab bar, so a look can round only the outer corners. */
	enum TabPosition
	{
		TAB_FIRST	= 0x01,
		TAB_LAST	= 0x02,
		TAB_MIDDLE	= 0x00,
		TAB_ONLY	= TAB_FIRST | TAB_LAST
	};

	/** The small glyphs inside a text field (DrawFieldGlyph()). */
	enum FieldGlyph
	{
		FIELD_GLYPH_SEARCH,		///< A magnifier, at the start of a search field
		FIELD_GLYPH_CLEAR		///< Clears the field, at its end
	};

	/** The icon an alert shows (DrawAlertIcon()). */
	enum AlertIcon
	{
		ALERT_ICON_INFO,		///< Something to know
		ALERT_ICON_WARNING,		///< Something may go wrong
		ALERT_ICON_ERROR,		///< Something went wrong
		ALERT_ICON_QUESTION,	///< A choice to make
		ALERT_ICON_TIP			///< A hint (the Pyro flame)
	};


public:
	virtual ~ControlLook();

	/** The look every control uses.  The first call creates a DefaultControlLook. */
	static ControlLook* Get();

	/** Make pcLook the look of every control in this application.
	 *  The caller keeps ownership; pass NULL to go back to the default look.
	 *  Windows aren't repainted: call Invalidate() on them. */
	static void SetLook( ControlLook* pcLook );

	// ---------------------------------------------------------------
	// Shared by many controls
	// ---------------------------------------------------------------

	/** The plain background of a view (what View::Paint() erases with). */
	virtual void DrawBackground( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState ) = 0;

	/** A text label.  Text with an underscore accelerator ("_Open") shows the accelerator. */
	virtual void DrawLabel( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, const os::String& cLabel, uint32 nState,
							eAlignmentMode eAlign = TEXTLAYOUT_ALIGN_CENTER,
							eVertAlignmentMode eVertAlign = TEXTLAYOUT_ALIGN_MIDDLE ) = 0;

	/** The keyboard focus indicator around cRect. */
	virtual void DrawFocusRing( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState ) = 0;

	/** A small arrow (scroll bars, spinners, drop-down menus, submenus). */
	virtual void DrawArrow( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, ArrowDirection eDirection, uint32 nState ) = 0;

	// ---------------------------------------------------------------
	// Button, ImageButton
	// ---------------------------------------------------------------

	/** The button's frame and background; the label is drawn with DrawLabel(). */
	virtual void DrawButton( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState ) = 0;
	/** Space between the button's edge and its label: left, top, right, bottom. */
	virtual os::Rect GetButtonPadding( os::View* pcView ) = 0;

	// ---------------------------------------------------------------
	// CheckBox, RadioButton, CheckMenu, RadioMenu, CheckNode
	// ---------------------------------------------------------------

	/** The box itself, with its check mark when STATE_CHECKED (a dash when STATE_PARTIAL). */
	virtual void DrawCheckBox( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState ) = 0;
	/** The circle itself, with its dot when STATE_CHECKED. */
	virtual void DrawRadioButton( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState ) = 0;
	/** The size of the check box or radio button indicator. */
	virtual os::Point GetIndicatorSize( os::View* pcView ) = 0;
	/** Space between the indicator and the label. */
	virtual float GetIndicatorSpacing( os::View* pcView ) = 0;

	// ---------------------------------------------------------------
	// ScrollBar
	// ---------------------------------------------------------------

	virtual void DrawScrollBarTrack( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, os::orientation eOrientation, uint32 nState ) = 0;
	virtual void DrawScrollBarThumb( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, os::orientation eOrientation, uint32 nState ) = 0;
	/** One of the arrow buttons at the ends; draw the arrow with DrawArrow() or in here. */
	virtual void DrawScrollBarButton( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, ArrowDirection eDirection, uint32 nState ) = 0;
	/** The width of a vertical scroll bar (the height of a horizontal one). */
	virtual float GetScrollBarSize( os::View* pcView ) = 0;

	// ---------------------------------------------------------------
	// Slider
	// ---------------------------------------------------------------

	/** The groove.  cFill is the part from the minimum to the knob (empty if not shown). */
	virtual void DrawSliderTrack( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, const os::Rect& cFill, os::orientation eOrientation, uint32 nState ) = 0;
	virtual void DrawSliderKnob( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, os::orientation eOrientation, uint32 nState ) = 0;
	/** nCount tick marks spread evenly along cRect. */
	virtual void DrawSliderTicks( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, int nCount, os::orientation eOrientation, uint32 nState ) = 0;
	virtual os::Point GetSliderKnobSize( os::View* pcView, os::orientation eOrientation ) = 0;

	// ---------------------------------------------------------------
	// ProgressBar
	// ---------------------------------------------------------------

	/** The whole bar; vProgress is 0.0 to 1.0. */
	virtual void DrawProgressBar( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, float vProgress, os::orientation eOrientation, uint32 nState ) = 0;

	// ---------------------------------------------------------------
	// TextView, Spinner, DropdownMenu (the text field part), InputBox
	// ---------------------------------------------------------------

	/** The frame and background around editable text.  STATE_FOCUSED
	 *  gives it a focus ring; STATE_WARNING and STATE_ERROR an amber or
	 *  red one (the theme's colours); STATE_NO_FRAME leaves the frame and
	 *  background out.  The caret, the selection and the glyphs inside
	 *  are DrawCaret(), GetSelectionColours() and DrawFieldGlyph(). */
	virtual void DrawTextField( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState ) = 0;
	/** The space the frame takes on each side: left, top, right, bottom. */
	virtual os::Rect GetTextFieldInsets( os::View* pcView ) = 0;

	// ---------------------------------------------------------------
	// Spinner
	// ---------------------------------------------------------------

	/** The up or down button next to the field. */
	virtual void DrawSpinnerButton( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, ArrowDirection eDirection, uint32 nState ) = 0;

	// ---------------------------------------------------------------
	// DropdownMenu
	// ---------------------------------------------------------------

	/** The button that opens the list (the field itself is DrawTextField()). */
	virtual void DrawDropdownButton( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState ) = 0;

	// ---------------------------------------------------------------
	// TabView
	// ---------------------------------------------------------------

	/** The strip behind the tabs. */
	virtual void DrawTabBar( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState ) = 0;
	/** One tab; the current tab has STATE_SELECTED.  nPosition is a TabPosition. */
	virtual void DrawTab( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nPosition, uint32 nState ) = 0;
	/** The frame around the page under the tabs. */
	virtual void DrawTabPage( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState ) = 0;
	virtual float GetTabBarHeight( os::View* pcView ) = 0;

	// ---------------------------------------------------------------
	// Menu, MenuItem, PopupMenu
	// ---------------------------------------------------------------

	/** A menu bar across the top of a window. */
	virtual void DrawMenuBar( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState ) = 0;
	/** The background and frame of an open menu. */
	virtual void DrawMenuBackground( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState ) = 0;
	/** The background of one item; the highlighted item has STATE_SELECTED.  The label is DrawLabel(). */
	virtual void DrawMenuItem( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState ) = 0;
	virtual void DrawMenuSeparator( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState ) = 0;

	// ---------------------------------------------------------------
	// ListView, TreeView, TableView
	// ---------------------------------------------------------------

	/** The column header strip. */
	virtual void DrawListHeader( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState ) = 0;
	/** One column title in the header.  STATE_SELECTED marks the sort column. */
	virtual void DrawListColumn( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState ) = 0;
	/** The background of one row.  nRow is its index, for striped rows. */
	virtual void DrawListRow( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, int nRow, uint32 nState ) = 0;
	/** The open/close triangle of a tree node; STATE_CHECKED means expanded. */
	virtual void DrawTreeExpander( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState ) = 0;

	// ---------------------------------------------------------------
	// FrameView, Separator, Splitter
	// ---------------------------------------------------------------

	/** A group frame.  cLabelRect is where the title goes (the frame line breaks there); empty if none. */
	virtual void DrawGroupFrame( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, const os::Rect& cLabelRect, uint32 nState ) = 0;
	virtual void DrawSeparator( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, os::orientation eOrientation, uint32 nState ) = 0;
	/** Thickness of a separator across its orientation; used for its preferred size. */
	virtual float GetSeparatorThickness( os::View* pcView ) = 0;
	/** The bar between a splitter's two halves. */
	virtual void DrawSplitter( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, os::orientation eOrientation, uint32 nState ) = 0;

	// ---------------------------------------------------------------
	// ToolBar, StatusBar, ToolTip
	// ---------------------------------------------------------------

	virtual void DrawToolBar( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState ) = 0;
	virtual void DrawStatusBar( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState ) = 0;
	/** One panel of a status bar. */
	virtual void DrawStatusBarPanel( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState ) = 0;
	virtual void DrawToolTip( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState ) = 0;

	// ---------------------------------------------------------------
	// Notifications
	// ---------------------------------------------------------------

	/** The colours or the theme changed (M_COLOR_CONFIG_CHANGED from the
	 *  appserver).  os::Application calls this before the windows repaint;
	 *  a look drops anything it cached about the colours or the theme. */
	virtual void ColorConfigChanged() {}

	// ---------------------------------------------------------------
	// Text fields (added after the rest, so the slots above keep their
	// places in the vtable; each has a default here, so a look written
	// before them still builds and runs)
	// ---------------------------------------------------------------

	/** Where a text field's text goes: cFrame less the frame and the
	 *  padding inside it.  nState matters for STATE_NO_FRAME (no frame to
	 *  leave out).  The default is cFrame less GetTextFieldInsets(). */
	virtual os::Rect GetTextFieldContentRect( os::View* pcView, const os::Rect& cFrame, uint32 nState );

	/** The text cursor.  It is drawn GetCaretWidth() wide from
	 *  cCaret.left, from cCaret.top to cCaret.bottom, so the field can
	 *  pass the line's rectangle at the cursor's x.  The default fills it
	 *  with COL_TEXT. */
	virtual void DrawCaret( Graphics& cGraphics, os::View* pcView, const os::Rect& cCaret, uint32 nState );
	/** How wide the text cursor is, in points.  The default is 1. */
	virtual float GetCaretWidth( os::View* pcView );

	/** The colours of selected text: cBackground behind it, cText for it.
	 *  With STATE_INACTIVE_WINDOW in nState, the quieter colours for a
	 *  window without the focus.  The default is COL_SELECTION and
	 *  COL_SELECTION_TEXT in both cases. */
	virtual void GetSelectionColours( os::View* pcView, uint32 nState, Colour& cBackground, Colour& cText );

	/** A glyph inside a text field, fitted to cRect.  STATE_HOVER and
	 *  STATE_ACTIVE (pressed) apply to the clear glyph, which works as a
	 *  button.  The default draws nothing. */
	virtual void DrawFieldGlyph( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, FieldGlyph eGlyph, uint32 nState );

	// ---------------------------------------------------------------
	// ItemList (added after the text fields, for the same reason; the
	// row itself is DrawListRow())
	// ---------------------------------------------------------------

	/** The title row of a group of items.  The default draws cTitle with
	 *  DrawLabel(), left-aligned and indented. */
	virtual void DrawSectionHeader( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, const os::String& cTitle, uint32 nState );

	/** The size a key cap for cKeys ("Ctrl+K", "Enter") takes.  The
	 *  default is the text's size with a little padding. */
	virtual os::Point GetKeyCapSize( os::View* pcView, const os::String& cKeys );
	/** A keyboard shortcut drawn as a key cap, fitted to cRect (from
	 *  GetKeyCapSize()).  nState is the row's: STATE_SELECTED draws it for
	 *  a selected row.  The default draws the text with DrawLabel(). */
	virtual void DrawKeyCap( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, const os::String& cKeys, uint32 nState );

	/** The background of one tile in a grid (ItemList's grid mode):
	 *  STATE_SELECTED, STATE_HOVER, STATE_ACTIVE, STATE_FOCUSED.  The
	 *  default is DrawListRow(). */
	virtual void DrawGridTile( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState );

	// ---------------------------------------------------------------
	// Controls (added after the lists, for the same reason)
	// ---------------------------------------------------------------

	/** A progress bar that doesn't know how far along it is: a band that
	 *  moves along the trough.  vPhase runs from 0 to 1 and wraps; the
	 *  control advances it on a timer.  The default draws
	 *  DrawProgressBar() at vPhase. */
	virtual void DrawProgressBarBusy( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, float vPhase, os::orientation eOrientation, uint32 nState );

	/** The room around a menu item's text: left, top, right, bottom.
	 *  The default is ( 8, 3, 8, 3 ). */
	virtual os::Rect GetMenuItemPadding( os::View* pcView );

	/** An alert's icon, fitted to cRect.  The default draws nothing. */
	virtual void DrawAlertIcon( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, AlertIcon eIcon, uint32 nState );

	/** The background of one day in a calendar: STATE_SELECTED for the
	 *  chosen day, STATE_CHECKED for today, STATE_HOVER, and
	 *  STATE_DISABLED for a day of the month before or after.  The
	 *  default is DrawListRow(). */
	virtual void DrawCalendarDay( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState );

	/** How thick a splitter's bar is.  The default is 6. */
	virtual float GetSplitterThickness( os::View* pcView );

protected:
	ControlLook();

private:
	ControlLook( const ControlLook& );
	ControlLook& operator=( const ControlLook& );
};

} // End of namespace

#endif	// __GRAPHICS_CONTROLLOOK_H_
