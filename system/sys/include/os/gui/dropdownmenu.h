/*  libsyllable.so - the highlevel API library for Syllable
 *  Copyright (C) 1999 - 2001 Kurt Skauen
 *  Copyright (C) 2003 Syllable Team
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

#ifndef __F_GUI_DROPDOWNMENU_H__
#define __F_GUI_DROPDOWNMENU_H__

#include <gui/view.h>
#include <gui/font.h>
#include <util/invoker.h>
#include <gui/scrollbar.h>

#include <vector>
#include <string>
#include <functional>
#include <gui/itemmodel.h>

namespace os
{
#if 0	// Fool Emacs auto-indent
}
#endif

/** A dropdown: a field with a list to pick from.
 * \ingroup gui
 * \par Description:
 *	Editable by default (a text field with an arrow, a combo box);
 *	SetReadOnly() makes it a choice of the items only, opened by a click
 *	anywhere on it.  The list opens under the field in a popup drawn by
 *	the graphics::ControlLook, an ItemList; a long list (more than seven
 *	items, see SetSearchMode()) gets a search field over it that filters
 *	the items fuzzily as you type, best matches first.  Typing is
 *	debounced (SetSearchDelay()): the list filters once typing pauses.
 * \par
 *	Items can carry an icon and a subtitle (AppendItem( cTitle, pcIcon,
 *	cSubtitle )).  An icon can be an os::VectorImage, or a theme icon
 *	name or SVG path (AppendItem( "Save", "document-save" )): it stays
 *	sharp, and a one-colour one is drawn in the text's colour (white on
 *	the selected row).  A search provider (SetSearchProvider()) replaces the
 *	built-in filter: it gets each query and answers with the items to
 *	show, at once (synchronous) or later from any thread (asynchronous).
 *	The list shows "Searching..." until it answers, and "No results" for
 *	an empty answer; an answer to an older query is dropped.
 * \par
 *	The keyboard: Down, Enter or Space opens the list; in it, Up and Down
 *	move, Enter or a click chooses, Escape closes.  The wheel steps
 *	through the items without opening the list.
 * \par
 *	Choosing sends the selection message with "selection" (int32) and
 *	"final" (true; false for the intermediate messages while moving
 *	through the list, with SetSendIntermediateMsg()), and calls
 *	on_selection_changed().  Editing sends the edit message with "final".
 *****************************************************************************/
class DropdownMenu : public View, public Invoker
{
public:
	/** When the list gets a search field */
	enum SearchMode
	{
		SEARCH_AUTO,	///< For more than seven items (the default)
		SEARCH_ALWAYS,
		SEARCH_NEVER
	};
	typedef std::function<void( int nSelection, bool bFinal )> SelectionHandler;
	/** Answers a search: the items to show, best first.  Call it once,
	 *  from any thread; a later query makes an earlier answer stale, and a
	 *  stale answer is dropped. */
	typedef std::function<void( const std::vector<ItemData>& cResults )> SearchReply;
	/** Searches for cQuery ("" when the list opens) and calls fnReply,
	 *  now or later. */
	typedef std::function<void( const String& cQuery, SearchReply fnReply )> SearchProvider;

    DropdownMenu( const Rect& cFrame, const String& cName, uint32 nResizeMask = CF_FOLLOW_LEFT | CF_FOLLOW_TOP,
		  uint32 nFlags = WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE );
    ~DropdownMenu();

    void	SetEnable( bool bEnable = true );
    bool	IsEnabled() const;
    void	SetReadOnly( bool bFlag = true );
    bool	GetReadOnly() const;
	void	SetSearchMode( SearchMode eMode );
	SearchMode GetSearchMode() const;
	/** How long typing must pause before the list is filtered (or the
	 *  provider asked), in milliseconds.  0 filters on every key.  The
	 *  default is 150 with a search provider, else 0. */
	void	SetSearchDelay( int nMilliseconds );
	int		GetSearchDelay() const;
	/** Search with fnProvider in place of the built-in fuzzy filter.  The
	 *  items become what the last search answered.  The list always gets a
	 *  search field.  NULL goes back to the built-in filter. */
	void	SetSearchProvider( SearchProvider fnProvider );
	bool	HasSearchProvider() const;

    void	AppendItem( const String& cString );
    void	InsertItem( int nPosition, const String& cString );
	/** An item with an icon (not owned: keep it while the dropdown shows
	 *  it) and an optional second line. */
	void	AppendItem( const String& cTitle, Bitmap* pcIcon, const String& cSubtitle = "" );
	void	InsertItem( int nPosition, const String& cTitle, Bitmap* pcIcon, const String& cSubtitle = "" );
	/** An item with an Image for its icon, owned by the dropdown (deleted
	 *  with the item, or with the dropdown). */
	void	AppendItem( const String& cTitle, Image* pcIcon, const String& cSubtitle = "" );
	void	InsertItem( int nPosition, const String& cTitle, Image* pcIcon, const String& cSubtitle = "" );
	/** An item with an SVG icon: a theme icon name ("document-save") or a
	 *  path (with a '/') to an SVG file, as os::VectorImage. */
	void	AppendItem( const String& cTitle, const String& cIcon, const String& cSubtitle = "" );
	void	InsertItem( int nPosition, const String& cTitle, const String& cIcon, const String& cSubtitle = "" );
	/** Add a full row: title, subtitle, icon, accessory text, a shortcut,
	 *  or a section header (ItemData::SECTION, not selectable). */
	void	AppendItem( const ItemData& sItem );
	/** Everything an item shows */
	const ItemData& GetItemData( int nItem ) const;
	void	SetItemIcon( int nItem, Bitmap* pcIcon );
	/** Owned, as AppendItem( cTitle, Image* ); NULL removes the icon. */
	void	SetItemIcon( int nItem, Image* pcIcon );
	/** A theme icon name or an SVG path; "" removes the icon. */
	void	SetItemIcon( int nItem, const String& cIcon );
    bool	DeleteItem( int nPosition );
    int		GetItemCount() const;
    void	Clear();
    const String& GetItem( int nItem ) const;
    int		GetSelection() const;
    void	SetSelection( int nItem, bool bNotify = true );
    const String&	GetCurrentString() const;
    void		SetCurrentString( const String& cString );
    void 	SetMinPreferredSize( int nWidthChars );
    int		GetMinPreferredSize() const;
    void 	SetMaxPreferredSize( int nWidthChars );
    int		GetMaxPreferredSize() const;
    void	SetSelectionMessage( Message* pcMsg );
    Message*	GetSelectionMessage() const;
    void	SetSendIntermediateMsg( bool bFlag );
    bool	GetSendIntermediateMsg() const;
    void	SetEditMessage( Message* pcMsg );
    Message*	GetEditMessage() const;

	HandlerId on_selection_changed( SelectionHandler fnHandler );
	bool remove_handler( HandlerId nId );

	/** Open the list (as a click on the arrow does) */
    void	OpenMenu();
	bool	IsMenuOpen() const;
	/** The state the look draws the field with; for tests */
	uint32	GetLookState() const;

    virtual void	HandleMessage( Message* pcMessage );
    virtual void	Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );
    virtual Point	GetPreferredSize( bool bLargest ) const;
    virtual void	FrameSized( const Point& cDelta );
    virtual void	MouseMove( const Point& cNewPos, int nCode, uint32 nButtons, Message* pcData );
    virtual void	MouseDown( const Point& cPosition, uint32 nButtons );
    virtual void	KeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers );
    virtual void	AllAttached();
	virtual void Activated( bool bIsActive );
	virtual void SetTabOrder( int nOrder = NEXT_TAB_ORDER );
	virtual int GetTabOrder() const;
	virtual void WheelMoved( const Point& cDelta );
	virtual void FontChanged( Font* pcNewFont );

private:
	DropdownMenu( const DropdownMenu& );
	DropdownMenu& operator=( const DropdownMenu& );

	class DropdownView;
    friend class DropdownView;
    enum { ID_MENU_CLOSED = 1, ID_CHOSEN = 2 };

	void	_Chosen( int nItem, bool bFinal );
	void	_EditChanged( bool bFinal );
	void	_SetText( const String& cText );
	void	_CloseMenu();
	Rect	_ArrowRect() const;

	class Private;
	Private* m;
};

}

#endif // __F_GUI_DROPDOWNMENU_H__
