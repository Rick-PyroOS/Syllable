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

#ifndef	__F_GUI_TABVIEW_H__
#define	__F_GUI_TABVIEW_H__

#include <atheos/types.h>

#include <gui/view.h>
#include <gui/font.h>
#include <util/invoker.h>
#include <util/callbacklist.h>
#include <gui/layoutview.h>

#include <vector>
#include <string>
#include <functional>

namespace os
{
#if 0	// Fool Emacs auto-indent
}
#endif

class TabView;
class TabViewTab;
class StringView;
class Image;
class Menu;

/** One tab's header in a TabView's strip.
 * \ingroup gui
 * \par Description:
 *	A LayoutView, so a header can hold more than its label.  Its tab's
 *	icon (TabViewTab::SetIcon()), buttons (TabViewTab::AddButton()), menu
 *	arrow and close button go in it; GetContentNode() is its root node, to
 *	add views of your own.  Call TabView::InvalidateTabLayout() after
 *	changing it.
 *
 *	The header draws its tab with the control look (rounded, with the
 *	current tab raised) and selects its tab when clicked.  Clicks on child
 *	views that don't use them reach the header too.
 *****************************************************************************/
class TabHeader : public LayoutView
{
public:
	TabHeader( TabViewTab* pcTab );
	virtual ~TabHeader();

	TabViewTab*	GetTab() const;
	StringView*	GetLabelView() const;
	HLayoutNode* GetContentNode() const;
	/** The ControlLook state the header draws with. */
	uint32		GetLookState() const;

	virtual Point	GetPreferredSize( bool bLargest ) const;
	virtual void	MouseMove( const Point& cNewPos, int nCode, uint32 nButtons, Message* pcData );
	virtual void	MouseDown( const Point& cPosition, uint32 nButtons );
	virtual void	MouseUp( const Point& cPosition, uint32 nButtons, Message* pcData );
	virtual void	Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );

	/** Put the icon, label and buttons in again (TabViewTab calls it). */
	void		Rebuild();

private:
	TabHeader& operator=( const TabHeader& );
	TabHeader( const TabHeader& );

	class Private;
	Private* m;
};

class TabViewTab {
public:
	TabViewTab( const String& cTitle, View* pcView = NULL );
	virtual ~TabViewTab();
	
	void SetView( View* pcView );
	View* GetView() const;
	virtual void SetLabel( const String& cLabel );
	const String& GetLabel() const;
	virtual void SetOwner( TabView* pcTabView );
	TabView* GetOwner() const;

	/** The header in the tab strip.  The tab owns it. */
	TabHeader* GetHeader() const;

	/** Make the view only when the tab is first shown: fnFactory runs then,
	 *  once, and its view becomes the tab's (see TabView::AppendLazyTab()). */
	void SetViewFactory( std::function<View*()> fnFactory );
	/** True while the tab's view is still to be made by its factory. */
	bool HasViewFactory() const;
	
	/** The header's preferred size. */
	virtual Point GetSize() const;

	/** An icon before the label: a theme icon's name ("text-x-generic")
	 *  or an SVG file's path; "" for none. */
	void SetIcon( const String& cIcon );
	/** An image as the icon (owned), drawn 16 x 16; NULL for none. */
	void SetImage( Image* pcImage );
	Image* GetImage() const;

	/** The tab's menu (owned): a right click on the tab opens it, and so
	 *  does the arrow SetMenuButton() shows.  Its items' messages go to
	 *  their targets as usual.  NULL for none. */
	void SetMenu( Menu* pcMenu );
	Menu* GetMenu() const;
	/** Show a small arrow on the tab that opens its menu. */
	void SetMenuButton( bool bShow );

	/** A small button on the tab, after its label: an icon (theme name or
	 *  SVG path) and a tool tip.  fnClicked runs when it is clicked.
	 * \return The button. */
	View* AddButton( const String& cIcon, const String& cTip, std::function<void()> fnClicked );
	/** The same with an image (owned) */
	View* AddButton( Image* pcImage, const String& cTip, std::function<void()> fnClicked );
	/** Take a button added with AddButton() off the tab, and delete it. */
	void RemoveButton( View* pcButton );

	/** Give the tab a close button, or take it away, whatever the tab
	 *  view's SetTabsClosable() says. */
	void SetClosable( bool bClosable );
	/** Back to the tab view's SetTabsClosable(). */
	void SetClosableDefault();
	/** True when the tab has a close button. */
	bool IsClosable() const;
	
	/** Not called any more: the header (GetHeader()) draws the tab. */
	virtual void Paint( View* pcView, const Rect& cBounds, int nIndex );

private:
    virtual void	__TABT_reserved1__();
    virtual void	__TABT_reserved2__();
    virtual void	__TABT_reserved3__();
    virtual void	__TABT_reserved4__();
    virtual void	__TABT_reserved5__();

private:
    TabViewTab& operator=( const TabViewTab& );
    TabViewTab( const TabViewTab& );
	friend class TabView;
	friend class TabHeader;

	class Private;
	Private* m;
};


/** Pages of views, with a strip of tabs to flip between them.
 * \ingroup gui
 * \par Description:
 *	The tabs sit in a rounded strip along the top (or the bottom, left or
 *	right: SetTabSide()); the current one is a raised, rounded card, which
 *	slides to the tab chosen.  Each tab's header is a TabHeader, with an
 *	optional icon, menu, buttons and close button (see TabViewTab).  The
 *	strip itself is a LayoutView too (GetTabStrip()).  When the tabs don't
 *	fit, the mouse wheel or a drag scrolls the strip.  The end of the
 *	strip can hold a new-tab button, a button with a menu of every tab,
 *	and buttons of your own (AddStripButton()).
 *
 *	The selection is reported through the Invoker message ("selection")
 *	and on_selection_changed().
 * \par Closing tabs
 *	Tabs with a close button (SetTabsClosable(), TabViewTab::SetClosable())
 *	close with it, or a middle click; CloseTab() does the same from code.
 *	on_tab_close_requested() handlers can keep the tab open.  Once closed
 *	the tab is gone from the list at once, its header folds away, and
 *	on_tab_closed() handlers get its view: the tab view deletes the view
 *	after them unless one of them gave it a new parent.  DeleteTab() takes
 *	a tab out with no questions and no animation, as it always has.
 * \par Motion
 *	New tabs open out, closed tabs fold away, and the card slides between
 *	tabs, as the motion setting allows (os::get_motion()).
 *****************************************************************************/
class TabView : public View, public Invoker
{
public:
	typedef std::function<void( int )> SelectionHandler;
	/** Makes a lazy tab's view (AppendLazyTab()). */
	typedef std::function<View*()> ViewFactory;
	/** Called with a lazy tab's index and its new view, just after the view is made. */
	typedef std::function<void( int, View* )> TabLoadedHandler;
	/** Asked before a tab closes, with its index: false keeps it open. */
	typedef std::function<bool( int )> CloseRequestHandler;
	/** Told a tab has closed: the index it had, and its view (or NULL). */
	typedef std::function<void( int, View* )> TabClosedHandler;
	/** A right click on a tab: its index, and where, on the screen. */
	typedef std::function<void( int, const Point& )> TabMenuHandler;

    TabView( const Rect& cFrame, const String& cTitle,
	     uint32 nResizeMask = CF_FOLLOW_LEFT | CF_FOLLOW_TOP,
	     uint32 nFlags = WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE );

	~TabView();

    int			AppendTab( const String& cTitle, View* pcView = NULL );
    int			InsertTab( uint nIndex, const String& cTitle, View* pcView = NULL );
    int			AppendTab( TabViewTab* pcTab, View* pcView = NULL );
    int			InsertTab( uint nIndex, TabViewTab* pcTab, View* pcView = NULL );
	/** Add a tab whose view is made the first time the tab is shown.
	 * \par Description:
	 *	fnFactory runs once, when the tab is first selected (or when the
	 *	tab view is attached, for the tab that is current then), and the
	 *	view it returns is added like a view given to AppendTab().  Until
	 *	then GetTabView() returns NULL for the tab.  The factory may return
	 *	NULL, for a tab with no view.
	 * \return The zero based index of the new tab.
	 * \sa LoadTab(), IsTabLoaded(), on_tab_loaded() */
    int			AppendLazyTab( const String& cTitle, ViewFactory fnFactory );
    int			InsertLazyTab( uint nIndex, const String& cTitle, ViewFactory fnFactory );
	/** False while a lazy tab's view is still to be made. */
    bool		IsTabLoaded( uint nIndex ) const;
	/** Make a lazy tab's view now, without selecting the tab.
	 * \return The tab's view (NULL for a tab with no view). */
    View*		LoadTab( uint nIndex );
	/** Call fnHandler each time a lazy tab's view is made.
	 * \return An id for remove_handler(). */
	HandlerId	on_tab_loaded( TabLoadedHandler fnHandler );

    View*		DeleteTab( uint nIndex );
    View*		GetTabView( uint nIndex ) const;
    TabViewTab*	GetTab( uint nIndex ) const;
    int			GetTabCount() const;

    int			SetTabTitle( uint nIndex, const String& cTitle );
    const String&	GetTabTitle( uint nIndex ) const;

    uint		GetSelection() const;
    void		SetSelection( uint nIndex, bool bNotify = true );

	/** The LayoutView the headers sit in. */
	LayoutView*	GetTabStrip() const;
	/** Lay the headers out again, after changing what one holds. */
	void		InvalidateTabLayout();
	/** Scroll the strip to show the tab before (-1) or after (+1) the ones
	 *  in view whole, as the strip's arrow buttons do. */
	void		ScrollTabs( int nDirection );
	/** True when the tabs are too wide for the strip, so the arrows show. */
	bool		IsTabStripScrollable() const;

	/** Which side of the page the tabs are on: ALIGN_TOP (the default),
	 *  ALIGN_BOTTOM, ALIGN_LEFT or ALIGN_RIGHT.  On the left and right the
	 *  tabs are one above another, as wide as the widest. */
	void		SetTabSide( alignment eSide );
	alignment	GetTabSide() const;

	/** Give every tab a close button (unless the tab says otherwise:
	 *  TabViewTab::SetClosable()).  Off by default. */
	void		SetTabsClosable( bool bClosable );
	bool		GetTabsClosable() const;
	/** Close a tab as its close button does: ask the on_tab_close_requested()
	 *  handlers, take the tab out, fold its header away and call the
	 *  on_tab_closed() handlers.
	 * \return False if a handler kept the tab open (or there is no such tab). */
	bool		CloseTab( uint nIndex );
	/** Call fnHandler before a tab closes; returning false keeps it open. */
	HandlerId	on_tab_close_requested( CloseRequestHandler fnHandler );
	/** Call fnHandler when a tab has closed, with its index and view. */
	HandlerId	on_tab_closed( TabClosedHandler fnHandler );
	/** Call fnHandler on a right click on a tab (after the tab's own menu,
	 *  if it has one, is opened). */
	HandlerId	on_tab_menu( TabMenuHandler fnHandler );

	/** A "+" button at the end of the strip; on_new_tab() handlers run
	 *  when it is clicked. */
	void		SetNewTabButton( bool bShow );
	HandlerId	on_new_tab( std::function<void()> fnHandler );
	/** A button at the end of the strip with a menu of every tab, to go
	 *  straight to one. */
	void		SetTabListButton( bool bShow );
	/** A button of your own at the end of the strip, before the new-tab and
	 *  list buttons: an icon (theme name or SVG path; "" for a plain
	 *  button), a tool tip, and what it does.
	 * \return The button, for RemoveStripButton(). */
	View*		AddStripButton( const String& cIcon, const String& cTip, std::function<void()> fnClicked );
	void		RemoveStripButton( View* pcButton );

	/** Call fnHandler with the new selection when the user picks a tab, or
	 *  SetSelection() is called with bNotify. */
	HandlerId	on_selection_changed( SelectionHandler fnHandler );
	/** Remove a handler added with on_selection_changed() or one of View's on_*(). */
	bool		remove_handler( HandlerId nId );

    virtual void	FrameSized( const Point& cDelta );
    virtual void	MouseMove( const Point& cNewPos, int nCode, uint32 nButtons, Message* pcData );
    virtual void	MouseDown( const Point& cPosition, uint32 nButtons );
    virtual void	MouseUp( const Point& cPosition, uint32 nButtons, Message* pcData );
    virtual void	KeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers );
    virtual void	WheelMoved( const Point& cDelta );
    virtual void	Activated( bool bIsActive );
    virtual void	HandleMessage( Message* pcMessage );

    virtual Point	GetPreferredSize( bool bLargest ) const;
    virtual void	Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );
    virtual void	AllAttached();


private:
    virtual void	__TABV_reserved1__();
    virtual void	__TABV_reserved2__();
    virtual void	__TABV_reserved3__();
    virtual void	__TABV_reserved4__();
    virtual void	__TABV_reserved5__();

private:
    TabView& operator=( const TabView& );
    TabView( const TabView& );

	friend class TabHeader;
	friend class TabViewTab;

	void _ShowCurrent( bool bNotify );
	View* _RemoveTab( uint nIndex, bool bDelete );
	void _CloseLater( TabViewTab* pcTab );
	void _OpenTabMenu( TabViewTab* pcTab, const Point& cScreenPos );
	void _BuildPending();
	void _BuildWhenDrawn( TabViewTab* pcTab );

    class Private;
    
    Private *m;
};

}

#endif //__F_GUI_TABVIEW_H__
