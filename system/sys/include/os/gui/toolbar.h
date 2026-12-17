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

#ifndef __F_GUI_TOOLBAR_H__
#define __F_GUI_TOOLBAR_H__

#include <gui/view.h>
#include <gui/image.h>
#include <util/string.h>
#include <functional>
#include <vector>

namespace os
{
#if 0 // Fool Emacs auto-indent
}
#endif

class Menu;
class Action;
class ToolBarHost;

/** A row (or column) of buttons and other controls
 * \ingroup gui
 * \par Description:
 *	A toolbar holds actions (as Qt's QToolBar does), shown as flat
 *	buttons that follow them, plus split buttons, popup menus,
 *	separators and any other view (a search field, a dropdown).
 *
 *	Items that don't fit are hidden, and a chevron at the end opens a
 *	menu with them and "Add or remove buttons", where the user can hide
 *	items they don't use (SetItemShown()).
 *
 *	In a os::ToolBarHost (Window::GetToolBars()) a toolbar has a grip:
 *	the user drags it to reorder toolbars in a row, to another row, or
 *	to another edge of the window, and right-clicks it to show or hide
 *	toolbars.  The host saves and restores that arrangement.
 * \par Example:
 * \code
 *	ToolBar* pcBar = new ToolBar( "standard", "Standard" );
 *	pcBar->AddAction( pcWindow->FindAction( "new" ), pcNewMenu );	// a split button
 *	pcBar->AddAction( pcWindow->FindAction( "open" ) );
 *	pcBar->AddSeparator();
 *	pcBar->AddWidget( new TextField( Rect(), "search", "" ), 160 );
 *	pcWindow->GetToolBars()->AddToolBar( pcBar );
 * \endcode
 * \sa os::ToolBarHost, os::Action, Window::GetToolBars()
 * \author	Henrik Isaksson (henrik@isaksson.tk); bands, overflow and actions by the Pyro team
 *****************************************************************************/
class ToolBar : public View
{
public:
	enum ToolBarObjectMode {
		TB_FIXED_WIDTH = 0,		/** Its preferred size */
		TB_FREE_WIDTH = 1,		/** Its preferred size, growing into space left over (by weight) */
		TB_FIXED_MINIMUM = 2	/** Its preferred size (as TB_FIXED_WIDTH) */
	};
	/** How action buttons show their action */
	enum ButtonStyle {
		BUTTONS_TEXT_UNDER_ICON,	///< Icon over the label (the default)
		BUTTONS_ICON_ONLY,			///< Icon alone, the label in the tooltip (a button without an icon keeps its label)
		BUTTONS_TEXT_BESIDE_ICON	///< Icon, then the label
	};
public:
	ToolBar( const Rect& cFrame, const String& cName,
			 uint32 nResizeMask = CF_FOLLOW_LEFT | CF_FOLLOW_TOP,
			 uint32 nFlags = WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE );
	/** For a os::ToolBarHost: cTitle is its name in the host's menu */
	ToolBar( const String& cName, const String& cTitle );
	virtual ~ToolBar();

	// Actions (as Qt's QToolBar::addAction()): the buttons follow them
	/** A button for pcAction, which the toolbar doesn't own */
	View* AddAction( Action* pcAction );
	/** A split button: pcAction, and an arrow that opens pcMenu (owned),
	 *  as "New" with its kinds of document */
	View* AddAction( Action* pcAction, Menu* pcMenu );
	/** A new action the toolbar owns: an icon (theme name or SVG path)
	 *  over the label, sending pcMsg (owned; may be NULL) to the window */
	Action* AddAction( const String& cLabel, const String& cIcon, Message* pcMsg );
	/** A new action the toolbar owns that calls fnHandler */
	Action* AddAction( const String& cLabel, const String& cIcon, std::function<void( Action& )> fnHandler );
	/** The actions of its buttons, in order */
	std::vector<Action*> GetActions() const;

	// Other items
	View* AddPopupMenu( const String& cName, const String& cText, Image* pcIcon, Menu* pcMenu );
	View* AddSeparator( const String& cName = "" );
	/** pcWidget (a text field, a dropdown), vWidth wide (0: its preferred
	 *  width); with TB_FREE_WIDTH it grows into space left over, and in a
	 *  ToolBarHost its toolbar takes the room up to the next one */
	View* AddWidget( View* pcWidget, float vWidth = 0.0f, ToolBarObjectMode eMode = TB_FIXED_WIDTH );
	View* AddChild( View* pcView, ToolBarObjectMode eMode, float vWeight = 100.0f );
	/** Whether an item grows into space left over (TB_FREE_WIDTH) */
	bool HasFreeWidthItems() const;
	/** Takes pcView out (not deleted) */
	void RemoveItem( View* pcView );
	int GetItemCount() const;
	View* GetItemAt( int nIndex ) const;
	/** The item with that view name, or NULL */
	View* FindItem( const String& cName ) const;

	/** Whether the user has hidden an item (the overflow menu's "Add or
	 *  remove buttons").  cName is the item's view's name: the action's
	 *  name for an action's button. */
	void SetItemShown( const String& cName, bool bShown );
	bool IsItemShown( const String& cName ) const;
	/** The items that don't fit, which the overflow menu holds */
	std::vector<View*> GetOverflowItems() const;

	// Look
	void SetTitle( const String& cTitle );
	String GetTitle() const;
	/** HORIZONTAL (a row) or VERTICAL (a column, for a left or right
	 *  edge); a host sets it */
	void SetOrientation( orientation eOrientation );
	orientation GetOrientation() const;
	/** A vertical toolbar shows icons only, unless BUTTONS_TEXT_BESIDE_ICON */
	void SetButtonStyle( ButtonStyle eStyle );
	ButtonStyle GetButtonStyle() const;
	/** The size icons are drawn at: 16 (the default), 24 for "Large
	 *  icons", or any other; vector icons stay sharp */
	void SetIconSize( float vSize );
	float GetIconSize() const;
	/** The grip the user drags it by (on in a host, unless it's locked) */
	void SetMovable( bool bMovable );
	bool IsMovable() const;
	/** The host it is in, or NULL */
	ToolBarHost* GetHost() const;

	/** false: every item shown, the size it wants; true: as long as it
	 *  can be */
	virtual Point GetPreferredSize( bool bLargest ) const;
	/** The grip and the chevron: the smallest it can be */
	Point GetMinimumSize() const;

	virtual void FrameSized( const Point& cDelta );
	virtual void Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );
	virtual void MouseDown( const Point& cPosition, uint32 nButtons );
	virtual void HandleMessage( Message* pcMessage );

private:
	virtual void __TB_reserved1__();
	virtual void __TB_reserved2__();
	virtual void __TB_reserved3__();
	virtual void __TB_reserved4__();
	virtual void __TB_reserved5__();

private:
	ToolBar& operator=( const ToolBar& );
	ToolBar( const ToolBar& );

	friend class ToolBarHost;
	void _Init();
	void _Layout();
	void _StyleItem( int nIndex );
	void _Changed();
	void _OpenOverflow();
	Menu* _MakeCustomiseMenu();
	void _SetHost( ToolBarHost* pcHost );

	class Private;
	Private *m;
};

}

#endif		// __F_GUI_TOOLBAR_H__
