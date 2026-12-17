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

#ifndef	__F_GUI_WINDOW_H__
#define	__F_GUI_WINDOW_H__

#include <gui/bitmap.h>
#include <gui/view.h>
#include <util/looper.h>
#include <graphics/graphics.h>
#include <vector>

class TopView;	// libos internal: the window's top view

namespace os
{
class Menu;
class ToolBar;
class ToolBarHost;
class JSON;
class Action;
class ActionList;
class StatusBar;
class Image;
class Bitmap;
class View;
class ShortcutKey;
struct WR_Render_s;

enum
{
    WND_NO_CLOSE_BUT    = 0x00000001,
    WND_NO_ZOOM_BUT     = 0x00000002,
    WND_NO_DEPTH_BUT    = 0x00000004,
    WND_NOT_MOVEABLE    = 0x00000008,
    WND_NOT_H_RESIZABLE = 0x00000010,
    WND_NOT_V_RESIZABLE = 0x00000020,
    WND_NOT_RESIZABLE   = 0x00000030,
    WND_NO_TITLE	= 0x00000040,
    WND_NO_BORDER	= 0x00000080,
    WND_FRONTMOST	= 0x00000100,
    WND_BACKMOST	= 0x00000200,
    WND_MODAL		= 0x00000400,
    WND_SYSTEM		= 0x00010000,
    WND_SINGLEBUFFER = 0x00020000,
    WND_INDEP_DESKTOP_FRAMES 	= 0x00040000,
    WND_NO_FOCUS	= 0x00080000,	// Never the focused window: a click leaves the focus where it was, and Alt-Tab skips it (toasts, the OSD)
    // The window's bars (libos only, not sent to the appserver): see
    // Window::GetMenuBar(), GetToolBar(), GetStatusBar()
    WND_MENUBAR		= 0x00100000,
    WND_TOOLBAR		= 0x00200000,
    WND_STATUSBAR	= 0x00400000,
    WND_BARS		= 0x00700000
};

/** The standard actions Window::AddStandardActions() adds, by menu. */
enum standard_menu
{
    STD_FILE_MENU	= 0x01,	///< Close, Quit
    STD_EDIT_MENU	= 0x02,	///< Undo, Redo, Cut, Copy, Paste, Delete, Select All: to the focused view
    STD_VIEW_MENU	= 0x04,	///< Toolbar and Status bar, shown or hidden
    STD_HELP_MENU	= 0x08,	///< About
    STD_ALL_MENUS	= 0x0f
};

/** The messages the standard actions send to their window.  The window
 *  does them itself (Window::HandleMessage()); a window that wants its
 *  own (a save prompt before Close, its own About box) handles the code
 *  first. */
enum standard_command
{
    WM_CLOSE = 0x7e570001,	///< Close the window (as its close button: OkToQuit())
    WM_QUIT_APP,			///< Quit the application
    WM_EDIT,				///< "command": an os::edit_command, for the focused view
    WM_TOGGLE_TOOLBAR,
    WM_TOGGLE_STATUSBAR,
    WM_ABOUT,				///< A simple About box: the application's name and icon
    WM_ACTION				///< From an os::Action's menu item, button or shortcut: "action" (pointer); the window triggers it
};

enum
{
    CURRENT_DESKTOP = 0,
    ALL_DESKTOPS	  = ~0
};

/** 
 * \ingroup gui
 * \par Description:
 *
 * \sa
 * \author	Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

class	Window : public Looper
{
public:
    Window( const Rect& cFrame, const String& cName, const String& cTitle,
	    uint32 nFlags = 0, uint32 nDesktopMask = CURRENT_DESKTOP );
    ~Window();

      // Hook functions
    virtual void	FrameMoved( const Point& cDelta );
    virtual void	FrameSized( const Point& cDelta );
    virtual void	ScreenModeChanged( const IPoint& cNewRes, color_space eColorSpace );
    virtual void	DesktopActivated( int nDesktop, bool bActive );
    
private:
    virtual void	__WI_reserved2__();
    virtual void	__WI_reserved3__();
    virtual void	__WI_reserved4__();
    virtual void	__WI_reserved5__();
    virtual void	__WI_reserved6__();
public:
    
    void		SetFlags( uint32 nFlags );
    uint32		GetFlags() const;

    void		SetSizeLimits( const Point& cMinSize, const Point& cMaxSize );
    void		SetAlignment( const IPoint& cSize = IPoint(1,1), const IPoint& cSizeOffset = IPoint(0,0),
				      const IPoint& cPos = IPoint(1,1), const IPoint& cPosOffset = IPoint(0,0) );
  
    /** With bars (any of WND_MENUBAR, WND_TOOLBAR, WND_STATUSBAR, or the
     *  first GetMenuBar(), GetToolBar() or GetStatusBar()), the view goes
     *  into the content view, under the bars: frame it from
     *  GetContentView()->GetBounds(). */
    void		AddChild( View* pcChild, bool bAssignTabOrder = false );
    void		RemoveChild( View* pcChild );

    void		MakeFocus( bool bFocus = true );
    void		Close() { Quit(); }
    void		Show( bool bMakeVisible = true );
    void		Hide() { Show( false ); }
    bool		IsVisible() const;
    void		Start();
    void		SetTitle( const String& cTitle );
    String		GetTitle( void ) const;
    void		SetIcon( Bitmap* pcIcon );
    /** An Image for the icon (title bar, Dock): an os::VectorImage is
     *  drawn sharp at the size the appserver keeps (48x48).  Not owned.
     *  A window with a title bar that sets no icon gets its
     *  application's (the registrar's, by the executable) when first
     *  shown. */
    void		SetIcon( Image* pcIcon );
    Bitmap*		GetIcon( void ) const;

    // The window's bars: a menu bar at the top, a toolbar under it, a
    // status bar at the bottom and the content view in what is left; laid
    // out by the window as it resizes and as bars come and go.
    /** The menu bar, made on the first call (or by WND_MENUBAR). */
    Menu*		GetMenuBar();
    /** Your own menu bar (an ITEMS_IN_ROW Menu; the window owns it); NULL
     *  removes and deletes the window's. */
    void		SetMenuBar( Menu* pcMenuBar );
    /** The main toolbar ("Standard"), made on the first call (or by
     *  WND_TOOLBAR), in the top GetToolBars(). */
    ToolBar*	GetToolBar();
    /** The toolbar bands along an edge (ALIGN_TOP: under the menu bar;
     *  ALIGN_BOTTOM: over the status bar; ALIGN_LEFT, ALIGN_RIGHT: beside
     *  the content), made on the first call.  The user can drag toolbars
     *  between them.  WND_TOOLBAR shows and hides them all. */
    ToolBarHost* GetToolBars( alignment eEdge = ALIGN_TOP );
    /** Every edge's arrangement (ToolBarHost::SaveLayout()), and which
     *  edge each toolbar is on */
    JSON		SaveToolBarLayout() const;
    status_t	RestoreToolBarLayout( const JSON& cLayout );
    /** The status bar, made on the first call (or by WND_STATUSBAR). */
    StatusBar*	GetStatusBar();
    /** The area under the bars, where AddChild() puts views; the window's
     *  top view when it has no bars. */
    View*		GetContentView();
      // The layout of the content view (gui/layout.h; os::LayoutBuilder
      // makes one): GetContentView()->SetLayout()
    void		SetLayout( Layout* pcLayout );
    Layout*		GetLayout();
    /** Show or hide bars: WND_MENUBAR, WND_TOOLBAR, WND_STATUSBAR. */
    void		SetBarsVisible( uint32 nBars, bool bVisible );
    bool		IsBarVisible( uint32 nBar ) const;
    // The window's actions (os::Action): what it can do, made into its
    // menu bar and toolbar, and what it tells others it can do
    // (accessibility, the Assistant).
    ActionList&	GetActionList();
    /** A copy of cAction, or pcAction (owned).  \return the window's */
    Action&		AddAction( const Action& cAction );
    Action&		AddAction( Action* pcAction );
    bool		RemoveAction( const String& cName );
    /** \return NULL if there is none */
    Action*		FindAction( const String& cName ) const;
    /** The usual actions (standard_menu bits), in categories File, Edit,
     *  View and Help, with the category order File, Edit, the
     *  application's, View, Help.  Names: "close", "quit", "undo", "redo",
     *  "cut", "copy", "paste", "delete", "select_all", "show_toolbar",
     *  "show_statusbar", "about".  Shortcuts: Ctrl+W, Ctrl+Q, Ctrl+Z,
     *  Ctrl+Shift+Z, Ctrl+X, Ctrl+C, Ctrl+V, Ctrl+A. */
    void		AddStandardActions( uint32 nMenus = STD_ALL_MENUS );
    /** Make the menu bar from the actions: a menu per category.  From then
     *  on it is remade when actions are added, removed, shown or hidden.
     *  F10, or Alt and a menu's letter, opens it. */
    void		BuildMenuBar();
    /** Make the toolbar from cActions (a part of GetActionList(), see
     *  ActionList::FilterTo()); remade as the menu bar is. */
    void		BuildToolBar( const ActionList& cActions );
    /** The standard commands (standard_command); the rest to Looper. */
    virtual void	HandleMessage( Message* pcMessage );



    void		Flush();
    void		Sync();

    View*		FindView( const String& cName ) const	{ return( dynamic_cast<View*>(FindHandler( cName )) );	}
    View*		FindView( const Point& cPos ) const;
    View*		GetFocusChild( void ) const			{ return( dynamic_cast<View*>(GetDefaultHandler()) );	}
    View*		SetFocusChild( View* pcChild );
    void		SetDefaultButton( View* pcView );
    View*		GetDefaultButton() const;

    void		SetDefaultWheelView( View* pcView );
  
    Rect		GetFrame() const;
    Rect		GetBounds() const;

    void		SetFrame( const Rect& cRect, bool bNotifyServer = true );
  
    void		MoveBy( const Point& cDelta );
    void		MoveBy( float vDeltaX, float vDeltaY );
    void		MoveTo( const Point& cPos );
    void		MoveTo( float x, float y );

    void		CenterInWindow( Window* pcWin );
	void		CenterInScreen();
	 
    void		ResizeBy( const Point& cDelta );
    void		ResizeBy( float vDeltaW, float vDeltaH );
    void		ResizeTo( const Point& cSize );
    void		ResizeTo( float w, float h );

    void 		SetShapeRegion( const Region& cReg );
    void		ClearShapeRegion();
    void		SetCornerRadius( int nRadius, uint32 nCorners = Region::CORNER_ALL );
    void		SetShapeMask( const Bitmap* pcMask );
  
    bool		IsActive() const;
    int			ToggleDepth();

	void		AddShortcut( const ShortcutKey& cKey, Message* pcMsg );
	void		AddShortcut( const ShortcutKey& cKey, View* pcView );
	void		RemoveShortcut( const ShortcutKey& cKey );

      //	From Looper:

    void		DispatchMessage( Message* pcMessage, Handler* pcHandler );

private:
    friend	class	View;
    friend	class	Bitmap;
    friend	class	MenuItem;
    friend	class	::TopView;
    friend	class	Menu;
    friend	class	ToolBarHost;
	friend  class	graphics::GraphicsView;

    Window& operator=( const Window& );
    Window( const Window& );
  
    Window( Bitmap* pcBitmap );
    void	_ViewDeleted( View* pcView );
    void	_Cleanup();
    void	_SetApplicationIcon();
    void	_MakeBars();
    void	_LayoutBars();
    bool	_IsToolBarHost( const ToolBarHost* pcHost ) const;
    ToolBarHost* _ToolBarHostAt( const Point& cScreenPos );
    std::vector<ToolBarHost*> _GetToolBarHosts() const;
    bool	_HandleMenuBarKey( const char* pzString, const char* pzRawString, uint32 nQualifiers );
    void	_MenuBarOpened( View* pcBar );
    void	_WatchActions();
    void	_RebuildActionBars();
    void	_RegisterActionShortcuts();
    void	_MenuBarClosed();
    View*	_GetFocusBeforeMenu() const;
    void*	_AllocRenderCmd( uint32 nCmd, const View* pcView, uint32 nSize );
    void	_PutRenderCmd();
    void	_HandleActivate( bool bIsActive, const Point& cMousePos );
    void	_CallMouseMoved( View* pcView, uint32 nButtons, int nWndTransit, Message* pcData, bool bUnderMouse );
    void	_MouseEvent( const Point& cNewPos, uint32 nButtons, Message* pcData, bool bReEntered );

    void	_DeleteViewFromServer( View* pcView );
    View*	_GetPrevTabView( View* pcCurrent );
    View*	_GetNextTabView( View* pcCurrent );

    View*	_GetTopView() const;
    Point	_GetMousePos() const;
    port_id	_GetAppserverPort() const;
    
	void	_HandleShortcuts( const char* pzString, const char* pzRawString, uint32 nQualifiers );

    class Private;
    Private* m;
};

} // end of namespace

#endif	// __F_GUI_WINDOW_H__

