/*  libsyllable.so - the highlevel API library for Syllable
 *  Copyright (C) 2005 Syllable Team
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

#ifndef __F_GUI_TOOLBARHOST_H__
#define __F_GUI_TOOLBARHOST_H__

#include <gui/view.h>
#include <util/callbacklist.h>
#include <util/json.h>
#include <vector>

namespace os_priv { class ToolBarGrip; }

namespace os
{
#if 0 // Fool Emacs auto-indent
}
#endif

class ToolBar;
class Menu;

/** Toolbars in bands: rows of toolbars the user can rearrange
 * \ingroup gui
 * \par Description:
 *	A strip along one edge of a window that holds several toolbars in
 *	rows ("bands").  The user drags a toolbar by its grip to move it
 *	along its row, into another row, onto a new row, or to another edge
 *	of the window (a host on the left or right edge holds columns of
 *	vertical toolbars).  Right-clicking a grip or the strip lists every
 *	toolbar with a check mark to show or hide it, with "Large icons",
 *	"Show labels" and "Lock toolbars".
 *
 *	When a row is too narrow, its toolbars shrink (their items go into
 *	their overflow menus) and, past their smallest, the row wraps.
 *
 *	SaveLayout() and RestoreLayout() keep the user's arrangement, which
 *	on_layout_changed() reports.
 *
 *	A window makes its hosts itself (Window::GetToolBars()), between its
 *	menu bar and its content; a host can also go in any view.
 * \par Example:
 * \code
 *	ToolBarHost* pcBars = pcWindow->GetToolBars();
 *	pcBars->AddToolBar( pcStandard );
 *	pcBars->AddToolBar( pcFormat );			// beside it
 *	pcBars->AddToolBar( pcDebug, 1 );		// on a second row
 *	pcBars->RestoreLayout( cSettings.GetJSON( "toolbars" ) );
 *	pcBars->on_layout_changed( [=]() { cSettings.SetJSON( "toolbars", pcBars->SaveLayout() ); } );
 * \endcode
 * \sa os::ToolBar, Window::GetToolBars()
 *****************************************************************************/
class ToolBarHost : public View
{
public:
	ToolBarHost( const Rect& cFrame, const String& cName, orientation eOrientation = HORIZONTAL,
				 uint32 nResizeMask = CF_FOLLOW_LEFT | CF_FOLLOW_RIGHT | CF_FOLLOW_TOP,
				 uint32 nFlags = WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE );
	virtual ~ToolBarHost();

	/** HORIZONTAL: rows across (a top or bottom edge); VERTICAL: columns
	 *  (a left or right edge), whose toolbars are vertical */
	orientation GetOrientation() const;

	/** Adds pcToolBar (owned) at the end of row nRow, or on a new row at
	 *  the end if nRow is -1 or past the last row */
	void AddToolBar( ToolBar* pcToolBar, int nRow = 0 );
	/** Takes pcToolBar out (not deleted) */
	void RemoveToolBar( ToolBar* pcToolBar );
	/** Puts pcNew where pcOld is; pcOld is taken out (not deleted) */
	void ReplaceToolBar( ToolBar* pcOld, ToolBar* pcNew );
	/** Moves pcToolBar to row nRow (GetRowCount(): a new row at the end),
	 *  vOffset from the row's start (it goes after toolbars that start
	 *  before that) */
	void MoveToolBar( ToolBar* pcToolBar, int nRow, float vOffset = 0.0f );
	int GetToolBarCount() const;
	ToolBar* GetToolBarAt( int nIndex ) const;
	ToolBar* FindToolBar( const String& cName ) const;
	int GetRowCount() const;
	/** The row pcToolBar is on, or -1 */
	int GetRowOf( const ToolBar* pcToolBar ) const;

	void SetToolBarShown( ToolBar* pcToolBar, bool bShown );
	bool IsToolBarShown( const ToolBar* pcToolBar ) const;

	/** Locked: no grips, nothing can be moved */
	void SetLocked( bool bLocked );
	bool IsLocked() const;
	/** For all its toolbars (ToolBar::SetIconSize(), SetButtonStyle()) */
	void SetIconSize( float vSize );
	float GetIconSize() const;
	void SetLabelsShown( bool bShown );
	bool AreLabelsShown() const;

	/** The arrangement: each toolbar's row, offset, whether it is shown
	 *  and the items the user hid; locked, icon size and labels.  Names
	 *  are the toolbars' names. */
	JSON SaveLayout() const;
	/** Applies a SaveLayout(); toolbars it doesn't name stay where they
	 *  are, and names it has that the host hasn't are passed over */
	status_t RestoreLayout( const JSON& cLayout );

	/** Called when the user (or the code) moves, shows or hides a
	 *  toolbar, or changes the icon size, labels or lock */
	HandlerId on_layout_changed( std::function<void()> fnHandler );
	bool remove_handler( HandlerId nId );

	/** The menu the grips and the strip open on a right-click: each
	 *  toolbar with a check mark, "Add or remove buttons" for the toolbar
	 *  clicked (GetContextToolBar()), then the options.  For a window's
	 *  hosts, every toolbar of the window. */
	virtual Menu* MakeContextMenu();
	/** While MakeContextMenu() runs: the toolbar right-clicked, or NULL for the strip */
	ToolBar* GetContextToolBar() const;

	/** Its thickness (height, or width for VERTICAL) when vLength long */
	float GetThickness( float vLength ) const;
	virtual Point GetPreferredSize( bool bLargest ) const;
	virtual void FrameSized( const Point& cDelta );
	virtual void Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );
	virtual void MouseDown( const Point& cPosition, uint32 nButtons );
	virtual void HandleMessage( Message* pcMessage );

private:
	ToolBarHost& operator=( const ToolBarHost& );
	ToolBarHost( const ToolBarHost& );

	friend class ToolBar;
	friend class Window;
	friend class os_priv::ToolBarGrip;
	void _Layout();
	void _SaveInto( JSON& cLayout ) const;
	void _Changed( bool bUserMoved );
	void _ToolBarResized( ToolBar* pcToolBar );
	void _OpenContextMenu( const Point& cScreenPos, ToolBar* pcToolBar );
	// Dragging a toolbar by its grip (from ToolBar's grip)
	static void _Drag( ToolBar* pcToolBar, const Point& cScreenPointer, const Point& cGrab );
	bool _DropAt( ToolBar* pcToolBar, const Point& cPointer, const Point& cTopLeft );

	class Private;
	Private* m;
};

}

#endif	// __F_GUI_TOOLBARHOST_H__
