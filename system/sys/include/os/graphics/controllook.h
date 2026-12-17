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
#include <gui/animate.h>
#include <gui/viewstyle.h>
#include <gui/image.h>

namespace os
{
	class View;
}

namespace graphics
{

class SVGImage;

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
		STATE_NO_FRAME		= 0x0800,	///< A text field or button drawn without its frame and background (a borderless search box, Button::FRAME_NONE)
		STATE_FLAT			= 0x1000,	///< A button with no frame until the mouse is over it (toolbar and icon buttons)
		STATE_ACCENT		= 0x2000,	///< A button filled with the accent colour (the main action of a dialog)
		STATE_DESTRUCTIVE	= 0x4000,	///< A button whose action destroys something: drawn in the error colour
		STATE_ON_ACCENT		= 0x8000,	///< DrawLabel(): text drawn on an accent fill, in the selection's text colour
		STATE_FRAME_RECESSED	= 0x10000,	///< A button sunk into its parent (Button::FRAME_RECESSED)
		STATE_FRAME_FLAT	= 0x20000	///< A button with a plain fill and border, no gradient or highlight (Button::FRAME_FLAT)
	};

	/** The way an arrow points. */
	enum ArrowDirection
	{
		ARROW_UP,
		ARROW_DOWN,
		ARROW_LEFT,
		ARROW_RIGHT
	};

	/** Where a tab is in its tab bar, so a look can round only the outer
	 *  corners; and which side of the page the bar is on (TAB_SIDE_*), so
	 *  the current tab's mark faces the page and dividers lie across the
	 *  bar. */
	enum TabPosition
	{
		TAB_FIRST	= 0x01,
		TAB_LAST	= 0x02,
		TAB_MIDDLE	= 0x00,
		TAB_ONLY	= TAB_FIRST | TAB_LAST,
		TAB_SIDE_TOP	= 0x00,	///< Tabs above the page, side by side
		TAB_SIDE_BOTTOM	= 0x10,	///< Below it
		TAB_SIDE_LEFT	= 0x20,	///< To its left, one above another
		TAB_SIDE_RIGHT	= 0x30,	///< To its right
		TAB_SIDE_MASK	= 0x30
	};

	/** The small buttons on and beside tabs (DrawTabButton()). */
	enum TabGlyph
	{
		TAB_GLYPH_NONE,		///< Only the button: an image goes on it
		TAB_GLYPH_CLOSE,	///< Closes the tab
		TAB_GLYPH_ADD,		///< A new tab
		TAB_GLYPH_LIST,		///< A menu of every tab
		TAB_GLYPH_MENU		///< The tab's own menu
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

	/** The mark in a menu item's gutter (DrawMenuMark()). */
	enum MenuMark
	{
		MENU_MARK_CHECK,		///< A check item (os::CheckMenu)
		MENU_MARK_RADIO			///< One of a group (os::RadioMenuItem)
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
	// Button
	// ---------------------------------------------------------------

	/** The button's frame and background; the label is drawn with DrawLabel(). */
	virtual void DrawButton( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState ) = 0;
	/** Space between the button's edge and its label: left, top, right, bottom. */
	virtual os::Rect GetButtonPadding( os::View* pcView ) = 0;

	// ---------------------------------------------------------------
	// CheckBox, RadioButton, CheckMenu, RadioMenu, ItemList check boxes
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
	// TextField, Spinner, DropdownMenu (the text field part), InputBox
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
	/** A small button on a tab (its close button, its menu) or at the end
	 *  of the bar (new tab, the list of tabs).  STATE_HOVER, STATE_ACTIVE,
	 *  STATE_DISABLED, and STATE_SELECTED when its tab is the current one.
	 *  The default is a round wash on hover with a thin glyph. */
	virtual void DrawTabButton( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, TabGlyph eGlyph, uint32 nState );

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
	// Lists (ItemList), TableView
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
	/** A tooltip's outline: a rounded card and, for os::TIP_STYLE_ARROW, an
	 *  arrow out of one edge.  cFrame is the whole tip, arrow included.
	 *  eSide is where the tip sits from what it points at (os::TIP_ABOVE:
	 *  the arrow is on its bottom edge, pointing down); vArrowPos is the
	 *  arrow's point along that edge, from cFrame's left (or top). */
	virtual void ToolTipPath( Shape& cShape, os::View* pcView, const os::Rect& cFrame, os::tooltip_style eStyle, os::tooltip_placement eSide, float vArrowPos ) = 0;
	/** The tip's card (and arrow), on ToolTipPath()'s outline. */
	virtual void DrawToolTip( Graphics& cGraphics, os::View* pcView, const os::Rect& cFrame, uint32 nState, os::tooltip_style eStyle, os::tooltip_placement eSide, float vArrowPos ) = 0;
	/** The room between a tip's frame and its content, on each side (left,
	 *  top, right, bottom), the arrow's depth included on its side. */
	virtual os::Rect GetToolTipInsets( os::View* pcView, os::tooltip_style eStyle, os::tooltip_placement eSide ) = 0;
	/** How near the ends of its edge the arrow's point may come (it stays
	 *  clear of the rounded corners). */
	virtual float GetToolTipArrowMargin( os::View* pcView ) = 0;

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

	/** The space between the children of a layout node that uses the look's
	 *  spacing (os::LayoutNode::SetSpacing( os::LayoutNode::LOOK_SPACING )).
	 *  The default is 6. */
	virtual float GetLayoutSpacing( os::View* pcView );
	/** The borders round a layout node that uses the look's borders
	 *  (os::LayoutNode::SetLookBorders()).  The default is 8 on each side. */
	virtual os::Rect GetLayoutBorders( os::View* pcView );

	/** The highlight behind one item of an icon view: the icon and its label.
	 *  STATE_SELECTED, STATE_HOVER, STATE_FOCUSED (the selection's colours,
	 *  and the focus ring on the keyboard's item when STATE_ACTIVE is set
	 *  too), STATE_INACTIVE_WINDOW and STATE_DISABLED.  Nothing is drawn for
	 *  a plain item.  The default is DrawListRow(). */
	virtual void DrawIconItem( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState );
	/** The rectangle dragged out to select several items (icon views,
	 *  lists).  The default is DrawFocusRing(). */
	virtual void DrawSelectionMarquee( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState );
	/** A sample of a colour (colour pickers, colour buttons), see-through
	 *  colours over a checkerboard.  STATE_FOCUSED, STATE_HOVER and
	 *  STATE_DISABLED.  The default fills cRect. */
	virtual void DrawColourSwatch( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, const Colour& cColour, uint32 nState );
	/** A day's schedule behind its events (day views): a line at every
	 *  hour, fainter ones every nSlotMinutes.  vMidnightY is where the day
	 *  starts, and may be above cRect (scrolled).  The default draws the
	 *  hours' lines. */
	virtual void DrawScheduleGrid( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, float vMidnightY, float vHourHeight, int nSlotMinutes, uint32 nState );
	/** One event in a schedule, in cColour, with its title and (when it
	 *  has room) its time.  STATE_SELECTED, STATE_HOVER, STATE_FOCUSED and
	 *  STATE_DISABLED.  The default fills cRect and writes the title. */
	virtual void DrawEventBlock( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, const Colour& cColour, const os::String& cTitle, const os::String& cTime, uint32 nState );
	/** The line marking the time now across a schedule; cRect is the line
	 *  (top == bottom).  The default draws a red line. */
	virtual void DrawNowLine( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState );
	/** The mark of a check or radio menu item, in its gutter: STATE_CHECKED
	 *  when it is on, STATE_SELECTED when the item is highlighted (on the
	 *  accent), STATE_DISABLED.  The default draws a check box or a radio
	 *  button. */
	virtual void DrawMenuMark( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, MenuMark eMark, uint32 nState );
	/** The arrow of an item that opens a sub-menu, STATE_SELECTED when the
	 *  item is highlighted, STATE_DISABLED.  The default is DrawArrow(). */
	virtual void DrawMenuArrow( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState );
	/** The corners of a popup menu's window: 0 for square.  The window is
	 *  cut to that shape, and DrawMenuBackground() draws its edge to it. */
	virtual float GetMenuCornerRadius( os::View* pcView );

	// ---------------------------------------------------------------
	// Toasts and the on-screen display (added after the menus, for the
	// same reason)
	// ---------------------------------------------------------------

	/** What a toast notification is about: its stripe and its icon */
	enum ToastKind
	{
		TOAST_INFO,			///< Something to know
		TOAST_SUCCESS,		///< Something finished well
		TOAST_WARNING,		///< Something may go wrong
		TOAST_ERROR			///< Something went wrong
	};

	/** The outline of a toast's card, a rounded rectangle in cFrame like a
	 *  tooltip's: the toast's window is cut to it.  The default is a
	 *  rectangle with corners of 8. */
	virtual void ToastPath( Shape& cShape, os::View* pcView, const os::Rect& cFrame );
	/** A toast's card, filling cFrame (to ToastPath()): STATE_HOVER while
	 *  the pointer is on it.  The default is DrawToolTip(). */
	virtual void DrawToast( Graphics& cGraphics, os::View* pcView, const os::Rect& cFrame, ToastKind eKind, uint32 nState );
	/** The room between a toast's card and its content: left, top, right,
	 *  bottom.  The default is ( 12, 10, 12, 10 ). */
	virtual os::Rect GetToastInsets( os::View* pcView );
	/** A toast's icon when it has none of its own, by kind, fitted to
	 *  cRect.  The default is DrawAlertIcon() (info for TOAST_SUCCESS). */
	virtual void DrawToastIcon( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, ToastKind eKind, uint32 nState );

	/** The outline of the on-screen display's card (volume, brightness...):
	 *  its window is cut to it.  The default is a rectangle with corners
	 *  of 16. */
	virtual void OSDPath( Shape& cShape, os::View* pcView, const os::Rect& cFrame );
	/** The on-screen display's card, filling cFrame (to OSDPath()).  The
	 *  default is DrawToolTip(). */
	virtual void DrawOSD( Graphics& cGraphics, os::View* pcView, const os::Rect& cFrame, uint32 nState );
	/** The room between the on-screen display's card and its content.
	 *  The default is ( 20, 18, 20, 18 ). */
	virtual os::Rect GetOSDInsets( os::View* pcView );
	/** The on-screen display's level, vLevel from 0 to 1, in cRect: a bar,
	 *  or nSegments blocks when nSegments > 0.  The default is
	 *  DrawProgressBar(). */
	virtual void DrawOSDLevel( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, float vLevel, int nSegments, uint32 nState );

	// ---------------------------------------------------------------
	// Switches (added after the OSD, for the same reason)
	// ---------------------------------------------------------------

	/** The size of a switch's track, regular or small (bSmall).  The
	 *  default is ( 36, 20 ), small ( 28, 16 ). */
	virtual os::Point GetSwitchSize( os::View* pcView, bool bSmall );
	/** An on/off switch fitted to cRect (from GetSwitchSize()): a rounded
	 *  track and a round thumb at vPosition, 0 at the off end to 1 at the
	 *  on end (between while it slides or is dragged).  STATE_CHECKED when
	 *  it is on, STATE_HOVER, STATE_ACTIVE (pressed), STATE_FOCUSED,
	 *  STATE_DISABLED.  The default is DrawCheckBox(). */
	virtual void DrawSwitch( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, float vPosition, uint32 nState );

	// ---------------------------------------------------------------
	// Motion (os::animate's presets)
	// ---------------------------------------------------------------

	/** How long a kind of motion takes, in milliseconds.  0 makes it
	 *  jump to its end: a look without motion.  The defaults are 180 for
	 *  a fade, 220 for a slide, 200 for a move, a resize or an expand, 600
	 *  for a pulse, 420 for a shake, 520 for a bounce, 260 for a pop, 700
	 *  for a highlight, 600 for a count and 140 for a switch; for the
	 *  controls' state fades (os::StateFader) 110 for hover in, 150 for
	 *  hover out, 120 for a release and for the focus ring, 150 for a
	 *  check and for coming alive. */
	virtual int GetAnimationDuration( os::animation_kind eKind );
	/** The curve a kind of motion follows.  The defaults: out_cubic, but
	 *  in_out_sine for a pulse and a highlight, linear for a shake,
	 *  out_quad for a bounce and out_back for a pop; out_quad for the
	 *  state fades, in_out_quad for a check. */
	virtual os::ease::type GetAnimationEase( os::animation_kind eKind );

	// ---------------------------------------------------------------
	// Charts and gauges (os::ChartView, GaugeView, RingGauge, TimelineView)
	// ---------------------------------------------------------------

	/** The colour of a chart's nth series (or a timeline's nth track),
	 *  so charts fit the theme.  The default: the selection colour first,
	 *  then orange, amber, blue, green, purple, teal and grey, round
	 *  again after eight. */
	virtual Colour GetChartColour( os::View* pcView, int nIndex );
	/** The colour a gauge or a ring turns past a threshold: level 0 is
	 *  fine (the default: green), 1 a warning (amber), 2 bad (red). */
	virtual Colour GetLevelColour( os::View* pcView, int nLevel );

	// ---------------------------------------------------------------
	// Per-view style (gui/viewstyle.h): os::View::SetStyleColour(),
	// SetCornerRadius() and SetStyleClass()
	// ---------------------------------------------------------------

	/** The style's colour for eRole in exactly eState: the view's own,
	 *  else its class's.  The default looks at the view only;
	 *  DefaultControlLook looks in the application's style file and the
	 *  theme for the class too.
	 * \return false, leaving cColour alone, if none is set. */
	virtual bool GetStyleColour( os::View* pcView, os::style_role eRole, os::style_state eState, Colour& cColour );
	/** Bits ( 1 << style_state ) set by ResolveColour(): which states the
	 *  style had a colour for. */
	enum { STYLED_NORMAL = 1 << os::STYLE_NORMAL, STYLED_HOVER = 1 << os::STYLE_HOVER,
	       STYLED_PRESSED = 1 << os::STYLE_PRESSED, STYLED_CHECKED = 1 << os::STYLE_CHECKED,
	       STYLED_DISABLED = 1 << os::STYLE_DISABLED, STYLED_FOCUSED = 1 << os::STYLE_FOCUSED };
	/** pcView's colour for eRole in the state nState (STATE_* flags).
	 * \par Description:
	 *	cColour holds the look's own colour on entry.  The style's normal
	 *	colour replaces it, then each state's colour is blended in as far
	 *	as the view is into that state (os::StateFader's level, so styled
	 *	hovers fade like the look's own): hover, then focused, checked,
	 *	pressed and disabled, the later winning.
	 * \return the STYLED_* bits for the states the style had a colour
	 *	for, 0 if none: a look shades the style's normal colour itself
	 *	for a state without one. */
	virtual uint32 ResolveColour( os::View* pcView, os::style_role eRole, uint32 nState, Colour& cColour );
	/** The radius of each corner of pcView drawn as cRect, clockwise from
	 *  the top left: the view's, else its class's, else the theme's,
	 *  RADIUS_PILL worked out as half cRect's height. */
	virtual void GetCornerRadii( os::View* pcView, const os::Rect& cRect, float avRadii[4] );
	/** Read an application's style file (Application::LoadStyle()): the
	 *  theme file's "controls" and "classes", for the whole application.
	 *  The default look only; "" drops it.
	 * \return false if it couldn't be read. */
	virtual bool LoadStyle( const os::String& cPath );

	// ---------------------------------------------------------------
	// Icons (os::VectorImage, and os::Image)
	// ---------------------------------------------------------------

	/** The theme's icon cName (a name such as "document-save", never a
	 *  path), a new reference (Release() it), or NULL.  The default looks
	 *  in Pyro's icons/ and controls/; DefaultControlLook in the current
	 *  theme's first. */
	virtual SVGImage* FindIcon( const os::String& cName );
	/** Draw pcIcon in cRect for a control in nState (the state its label
	 *  is drawn in, STATE_ON_ACCENT included).  An os::VectorImage is
	 *  drawn as vectors: a monochrome one in the label's colour (the
	 *  view's STYLE_ICON colour, else its text colour), faded as the
	 *  label is when disabled; a many-coloured one in its own colours,
	 *  faded when disabled.  Any other os::Image is drawn scaled. */
	virtual void DrawIcon( Graphics& cGraphics, os::View* pcView, os::Image* pcIcon, const os::Rect& cRect, uint32 nState );
	/** An icon a text field shows in place of a glyph (TextField::
	 *  SetIcon( Side, Image* )), coloured as DrawFieldGlyph() colours its
	 *  glyphs.  The default is DrawIcon(). */
	virtual void DrawFieldIcon( Graphics& cGraphics, os::View* pcView, os::Image* pcIcon, const os::Rect& cRect, uint32 nState );

	/** The shapes a button can light up on hover in place of its frame
	 *  (os::Button::SetHoverShape()). */
	enum HoverShapeKind { HOVER_SHAPE_CIRCLE, HOVER_SHAPE_PILL, HOVER_SHAPE_SVG };

	// ---------------------------------------------------------------
	// Busy and progress on buttons (os::Button::SetBusy(), SetProgress(),
	// FinishBusy(); os::BusyIndicator)
	// ---------------------------------------------------------------

	/** How a button shows its progress: a fill sweeping under the label,
	 *  or a ring round the icon (for icon-only buttons). */
	enum ButtonProgressKind { BUTTON_PROGRESS_FILL, BUTTON_PROGRESS_RING };
	/** A spinner in cRect (square), at vPhase 0 to 1 of a turn: an arc in
	 *  the label's colour (white with STATE_ON_ACCENT, faded when
	 *  STATE_DISABLED).  The default draws nothing. */
	virtual void DrawBusySpinner( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, float vPhase, uint32 nState );
	/** A button's progress, 0 to 1: for a fill, cRect is the button's
	 *  bounds and the fill is drawn over its frame, under its label; for a
	 *  ring, cRect is the square the ring goes round.  The default draws
	 *  nothing. */
	virtual void DrawButtonProgress( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, float vProgress,
					 ButtonProgressKind eKind, uint32 nState );
	/** The mark a finished task leaves for a moment: a check when
	 *  bSuccess, else a cross, in cRect (square).  The default draws
	 *  nothing. */
	virtual void DrawResultMark( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, bool bSuccess, uint32 nState );
	/** A button's hover shape in cShape: a circle, a pill, or pcShape's
	 *  outline filled.  Filled as a flat button is: the view's
	 *  STYLE_HOVER_BACKGROUND (or background) colours, else a wash of
	 *  the text colour, fading with the hover and deeper pressed (when
	 *  the shape also gives a little); the focus ring follows a circle or
	 *  pill.  The default draws nothing. */
	virtual void DrawHoverShape( Graphics& cGraphics, os::View* pcView, const os::Rect& cShape, HoverShapeKind eShape,
				     SVGImage* pcShape, uint32 nState );

	// ---------------------------------------------------------------
	// Toolbar bands (os::ToolBar, os::ToolBarHost)
	// ---------------------------------------------------------------

	/** A toolbar's grip, the handle the user drags it by.  eOrientation is
	 *  the toolbar's: a horizontal toolbar has its grip at its left end.
	 *  STATE_HOVER, and STATE_ACTIVE while it is dragged.  The default
	 *  draws two lines of dots. */
	virtual void DrawToolBarGrip( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, os::orientation eOrientation, uint32 nState );
	/** How long a grip is along its toolbar.  The default is 8. */
	virtual float GetToolBarGripSize( os::View* pcView );
	/** The chevron at a toolbar's end that opens the items that don't fit
	 *  (and "Add or remove buttons"), pointing along the toolbar.
	 *  STATE_HOVER.  The default is a flat button's hover with two small
	 *  chevrons. */
	virtual void DrawToolBarOverflow( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, os::orientation eOrientation, uint32 nState );
	/** A split button's arrow part (an action, and a menu of its kinds):
	 *  on hover a flat button's hover and a divider on its left edge, and
	 *  always a down arrow.  STATE_HOVER, STATE_DISABLED. */
	virtual void DrawToolBarSplitArrow( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState );

	// ---------------------------------------------------------------
	// Steps (os::StepIndicator, os::Wizard)
	// ---------------------------------------------------------------

	enum StepKind { STEP_KIND_UPCOMING, STEP_KIND_CURRENT, STEP_KIND_DONE, STEP_KIND_ERROR };
	/** One step: its marker in cMarker (a circle with nNumber; a check
	 *  when done, a "!" in error) and its title in cTitleRect (centred
	 *  under the marker, or beside it, left-aligned).  STATE_HOVER when it
	 *  can be clicked and the pointer is on it.  The default fills the
	 *  current and done markers with the accent, error ones in red, and
	 *  outlines upcoming ones, whose titles are quieter. */
	virtual void DrawStep( Graphics& cGraphics, os::View* pcView, const os::Rect& cMarker, const os::Rect& cTitleRect,
						   int nNumber, const os::String& cTitle, StepKind eKind, uint32 nState );
	/** The line between two steps' markers, STATE_CHECKED when the step
	 *  before it is done.  The default is a 2 px line, in the accent when
	 *  done. */
	virtual void DrawStepConnector( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, os::orientation eOrientation, uint32 nState );
	/** A step marker's size.  The default is 24. */
	virtual float GetStepMarkerSize( os::View* pcView );

protected:
	ControlLook();
	/** The radius when the view hasn't one: its class's, else the
	 *  theme's.  The default is 4.  RADIUS_PILL is allowed. */
	virtual float GetDefaultCornerRadius( os::View* pcView );

private:
	ControlLook( const ControlLook& );
	ControlLook& operator=( const ControlLook& );
};

} // End of namespace

#endif	// __GRAPHICS_CONTROLLOOK_H_
