/*  libos - the window's bars: a menu bar, a toolbar and a status bar
 *  around a content view, the standard menus and the keys that open the
 *  menu bar.
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#include <ctype.h>
#include <string.h>
#include <algorithm>
#include <vector>
#include <atheos/image.h>
#include <util/application.h>
#include <util/message.h>
#include <gui/window.h>
#include <gui/view.h>
#include <gui/menu.h>
#include <gui/checkmenu.h>
#include <gui/toolbar.h>
#include <gui/toolbarhost.h>
#include <util/json.h>
#include <gui/statusbar.h>
#include <gui/requesters.h>
#include <gui/action.h>
#include <gui/actionlist.h>
#include <util/shortcutkey.h>

#include "window_private.h"

using namespace os;

namespace {

// Posted by a menu bar as it closes (from a menu's own thread): the
// focus goes back to where it was
enum { WM_MENUBAR_CLOSED = 0x7e570100, WM_ACTIONS_CHANGED };

const float MIN_STATUSBAR_HEIGHT = 22.0f;

// The letter that opens a menu bar item with Alt: the one after an
// underscore, or the first
int menu_letter( const String& cLabel )
{
	const char* pz = cLabel.c_str();
	const char* pzUnder = strchr( pz, '_' );
	if( pzUnder != NULL && pzUnder[1] != '\0' )
		return( tolower( ( unsigned char )pzUnder[1] ) );
	while( *pz != '\0' && !isalnum( ( unsigned char )*pz ) )
		++pz;
	return( tolower( ( unsigned char )*pz ) );
}

String program_name()
{
	image_info sInfo;
	if( get_image_info( get_image_id(), -1, &sInfo ) == 0 )
		return( String( sInfo.ii_name ) );
	return( String( "Application" ) );
}

}

/** Make the content view once, and move the views already in the window
 *  into it (with their frames; their resize flags keep them in it as the
 *  bars take room). */
void Window::_MakeBars()
{
	if( m->m_pcContentView != NULL )
		return;
	View* pcTop = m->m_pcTopView;
	std::vector<View*> cOld;
	for( int i = 0; pcTop->GetChildAt( i ) != NULL; ++i )
		cOld.push_back( pcTop->GetChildAt( i ) );

	m->m_pcContentView = new View( pcTop->GetBounds(), "window_content", CF_FOLLOW_NONE, WID_CLEAR_BACKGROUND );
	pcTop->AddChild( m->m_pcContentView );
	for( uint i = 0; i < cOld.size(); ++i )
	{
		pcTop->RemoveChild( cOld[i] );
		m->m_pcContentView->AddChild( cOld[i] );
	}
}

/** Place the bars and the content view in the window's bounds. */
void Window::_LayoutBars()
{
	if( m->m_pcContentView == NULL || m->m_bLayingOutBars )
		return;
	m->m_bLayingOutBars = true;

	Rect cBounds = m->m_pcTopView->GetBounds();
	float vTop = cBounds.top;
	float vBottom = cBounds.bottom;

	if( m->m_pcMenuBar != NULL )
	{
		bool bShow = !( m->m_nBarsHidden & WND_MENUBAR );
		if( bShow )
		{
			float vHeight = m->m_pcMenuBar->GetPreferredSize( false ).y;
			m->m_pcMenuBar->SetFrame( Rect( cBounds.left, vTop, cBounds.right, vTop + vHeight - 1.0f ) );
			vTop += vHeight;
		}
		if( m->m_pcMenuBar->IsVisible() != bShow )
			m->m_pcMenuBar->Show( bShow );
	}
	if( m->m_pcStatusBar != NULL )
	{
		bool bShow = !( m->m_nBarsHidden & WND_STATUSBAR );
		if( bShow )
		{
			float vHeight = std::max( MIN_STATUSBAR_HEIGHT, m->m_pcStatusBar->GetPreferredSize( false ).y );
			m->m_pcStatusBar->SetFrame( Rect( cBounds.left, vBottom - vHeight + 1.0f, cBounds.right, vBottom ) );
			vBottom -= vHeight;
		}
		if( m->m_pcStatusBar->IsVisible() != bShow )
			m->m_pcStatusBar->Show( bShow );
	}

	// Toolbar bands: across the top and bottom, then down the sides
	const bool bToolBars = !( m->m_nBarsHidden & WND_TOOLBAR );
	float vLeft = cBounds.left, vRight = cBounds.right;
	static const alignment aeEdges[] = { ALIGN_TOP, ALIGN_BOTTOM, ALIGN_LEFT, ALIGN_RIGHT };
	for( int e = 0; e < 4; ++e )
	{
		ToolBarHost* pcHost = m->m_apcToolBarHosts[aeEdges[e]];
		if( pcHost == NULL )
			continue;
		const bool bAcross = aeEdges[e] == ALIGN_TOP || aeEdges[e] == ALIGN_BOTTOM;
		const float vThick = bToolBars ? pcHost->GetThickness( bAcross ? vRight - vLeft + 1.0f : std::max( 0.0f, vBottom - vTop + 1.0f ) ) : 0.0f;
		const bool bShow = vThick > 0.0f;
		if( bShow )
		{
			Rect cFrame;
			switch( aeEdges[e] )
			{
				case ALIGN_TOP:		cFrame = Rect( vLeft, vTop, vRight, vTop + vThick - 1.0f ); vTop += vThick; break;
				case ALIGN_BOTTOM:	cFrame = Rect( vLeft, vBottom - vThick + 1.0f, vRight, vBottom ); vBottom -= vThick; break;
				case ALIGN_LEFT:	cFrame = Rect( vLeft, vTop, vLeft + vThick - 1.0f, std::max( vTop, vBottom ) ); vLeft += vThick; break;
				default:			cFrame = Rect( vRight - vThick + 1.0f, vTop, vRight, std::max( vTop, vBottom ) ); vRight -= vThick; break;
			}
			if( pcHost->GetFrame() != cFrame )
				pcHost->SetFrame( cFrame );
		}
		if( bShow == m->m_abHostHidden[aeEdges[e]] )
		{
			pcHost->Show( bShow );
			m->m_abHostHidden[aeEdges[e]] = !bShow;
		}
	}

	Rect cContent( vLeft, vTop, std::max( vLeft, vRight ), std::max( vTop, vBottom ) );
	if( m->m_pcContentView->GetFrame() != cContent )
	{
		// The content view's children follow it (their CF_ flags) as it
		// changes size: View::SetFrame() calls their FrameSized()
		m->m_pcContentView->SetFrame( cContent );
	}
	m->m_bLayingOutBars = false;
}

Menu* Window::GetMenuBar()
{
	if( m->m_pcMenuBar == NULL )
		SetMenuBar( new Menu( Rect( 0, 0, 1, 1 ), "window_menubar", ITEMS_IN_ROW, CF_FOLLOW_NONE ) );
	return( m->m_pcMenuBar );
}

void Window::SetMenuBar( Menu* pcMenuBar )
{
	if( pcMenuBar == m->m_pcMenuBar )
		return;
	_MakeBars();
	if( m->m_pcMenuBar != NULL )
	{
		m->m_pcTopView->RemoveChild( m->m_pcMenuBar );
		delete m->m_pcMenuBar;
		m->m_pcMenuBar = NULL;
	}
	m->m_pcMenuBar = pcMenuBar;
	if( pcMenuBar != NULL )
	{
		pcMenuBar->SetResizeMask( CF_FOLLOW_NONE );
		m->m_pcTopView->AddChild( pcMenuBar );
	}
	_LayoutBars();
}

ToolBar* Window::GetToolBar()
{
	if( m->m_pcToolBar == NULL )
	{
		m->m_pcToolBar = new ToolBar( "window_toolbar", "Standard" );
		GetToolBars()->AddToolBar( m->m_pcToolBar, 0 );
	}
	return( m->m_pcToolBar );
}

ToolBarHost* Window::GetToolBars( alignment eEdge )
{
	if( eEdge > ALIGN_BOTTOM )
		eEdge = ALIGN_TOP;
	if( m->m_apcToolBarHosts[eEdge] == NULL )
	{
		_MakeBars();
		static const char* const apzNames[] = { "window_toolbars_left", "window_toolbars_right", "window_toolbars", "window_toolbars_bottom" };
		ToolBarHost* pcHost = new ToolBarHost( Rect( 0, 0, 1, 1 ), apzNames[eEdge], eEdge == ALIGN_LEFT || eEdge == ALIGN_RIGHT ? VERTICAL : HORIZONTAL, CF_FOLLOW_NONE );
		m->m_apcToolBarHosts[eEdge] = pcHost;
		m->m_pcTopView->AddChild( pcHost );
		// Its icons and labels as the others'
		for( int i = 0; i < 4; ++i )
			if( m->m_apcToolBarHosts[i] != NULL && i != eEdge )
			{
				pcHost->SetIconSize( m->m_apcToolBarHosts[i]->GetIconSize() );
				pcHost->SetLabelsShown( m->m_apcToolBarHosts[i]->AreLabelsShown() );
				pcHost->SetLocked( m->m_apcToolBarHosts[i]->IsLocked() );
				break;
			}
		_LayoutBars();
	}
	return( m->m_apcToolBarHosts[eEdge] );
}

bool Window::_IsToolBarHost( const ToolBarHost* pcHost ) const
{
	for( int i = 0; i < 4; ++i )
		if( m->m_apcToolBarHosts[i] == pcHost )
			return( true );
	return( false );
}

std::vector<ToolBarHost*> Window::_GetToolBarHosts() const
{
	std::vector<ToolBarHost*> cHosts;
	static const alignment aeOrder[] = { ALIGN_TOP, ALIGN_LEFT, ALIGN_RIGHT, ALIGN_BOTTOM };
	for( int i = 0; i < 4; ++i )
		if( m->m_apcToolBarHosts[aeOrder[i]] != NULL )
			cHosts.push_back( m->m_apcToolBarHosts[aeOrder[i]] );
	return( cHosts );
}

// The host a toolbar dragged to cScreenPos goes in: one it is over, or
// the one along the edge of the content it is near (made if need be)
ToolBarHost* Window::_ToolBarHostAt( const Point& cScreenPos )
{
	for( int i = 0; i < 4; ++i )
	{
		ToolBarHost* pcHost = m->m_apcToolBarHosts[i];
		if( pcHost == NULL || m->m_abHostHidden[i] )
			continue;
		Rect cNear = pcHost->GetBounds();
		cNear.Resize( -8.0f, -8.0f, 8.0f, 8.0f );
		if( cNear.DoIntersect( pcHost->ConvertFromScreen( cScreenPos ) ) )
			return( pcHost );
	}
	if( m->m_pcContentView == NULL )
		return( NULL );
	const Point cPos = m->m_pcContentView->ConvertFromScreen( cScreenPos );
	const Rect cContent = m->m_pcContentView->GetBounds();
	if( !cContent.DoIntersect( cPos ) )
		return( NULL );
	const float vEdge = 24.0f;
	if( cPos.x < cContent.left + vEdge )
		return( GetToolBars( ALIGN_LEFT ) );
	if( cPos.x > cContent.right - vEdge )
		return( GetToolBars( ALIGN_RIGHT ) );
	if( cPos.y > cContent.bottom - vEdge )
		return( GetToolBars( ALIGN_BOTTOM ) );
	if( cPos.y < cContent.top + vEdge )
		return( GetToolBars( ALIGN_TOP ) );
	return( NULL );
}

static const char* const g_apzEdgeKeys[] = { "left", "right", "top", "bottom" };

JSON Window::SaveToolBarLayout() const
{
	JSON cLayout;
	for( int i = 0; i < 4; ++i )
		if( m->m_apcToolBarHosts[i] != NULL )
		{
			JSON cEdge = cLayout.SetObject( g_apzEdgeKeys[i] );
			m->m_apcToolBarHosts[i]->_SaveInto( cEdge );
		}
	return( cLayout );
}

status_t Window::RestoreToolBarLayout( const JSON& cLayout )
{
	if( !cLayout.IsObject() )
		return( -1 );
	// Each toolbar to the edge it was on
	for( int e = 0; e < 4; ++e )
	{
		if( !cLayout.HasValue( g_apzEdgeKeys[e] ) )
			continue;
		JSON cEdge = cLayout.GetObject( g_apzEdgeKeys[e] );
		for( int n = 0; n < cEdge.GetCount( "toolbars" ); ++n )
		{
			String cName = cEdge.GetObject( "toolbars", n ).GetString( "name" );
			for( int h = 0; h < 4; ++h )
			{
				ToolBarHost* pcFrom = m->m_apcToolBarHosts[h];
				ToolBar* pcBar = pcFrom != NULL ? pcFrom->FindToolBar( cName ) : NULL;
				if( pcBar != NULL && h != e )
				{
					pcFrom->RemoveToolBar( pcBar );
					GetToolBars( alignment( e ) )->AddToolBar( pcBar, -1 );
				}
			}
		}
	}
	for( int e = 0; e < 4; ++e )
		if( cLayout.HasValue( g_apzEdgeKeys[e] ) && m->m_apcToolBarHosts[e] != NULL )
			m->m_apcToolBarHosts[e]->RestoreLayout( cLayout.GetObject( g_apzEdgeKeys[e] ) );
	_LayoutBars();
	return( 0 );
}

StatusBar* Window::GetStatusBar()
{
	if( m->m_pcStatusBar == NULL )
	{
		_MakeBars();
		m->m_pcStatusBar = new StatusBar( Rect( 0, 0, 1, 1 ), "window_statusbar", CF_FOLLOW_NONE );
		m->m_pcTopView->AddChild( m->m_pcStatusBar );
		_LayoutBars();
	}
	return( m->m_pcStatusBar );
}

View* Window::GetContentView()
{
	return( m->m_pcContentView != NULL ? m->m_pcContentView : m->m_pcTopView );
}

void Window::SetLayout( Layout* pcLayout )
{
	GetContentView()->SetLayout( pcLayout );
}

Layout* Window::GetLayout()
{
	return GetContentView()->GetLayout();
}

void Window::SetBarsVisible( uint32 nBars, bool bVisible )
{
	nBars &= WND_BARS;
	if( bVisible )
		m->m_nBarsHidden &= ~nBars;
	else
		m->m_nBarsHidden |= nBars;
	_LayoutBars();

	Action* pcAction;
	if( ( nBars & WND_TOOLBAR ) && ( pcAction = FindAction( "show_toolbar" ) ) != NULL )
		pcAction->SetChecked( bVisible );
	if( ( nBars & WND_STATUSBAR ) && ( pcAction = FindAction( "show_statusbar" ) ) != NULL )
		pcAction->SetChecked( bVisible );
}

bool Window::IsBarVisible( uint32 nBar ) const
{
	switch( nBar )
	{
		case WND_MENUBAR:
			return( m->m_pcMenuBar != NULL && !( m->m_nBarsHidden & WND_MENUBAR ) );
		case WND_TOOLBAR:
			return( _GetToolBarHosts().size() > 0 && !( m->m_nBarsHidden & WND_TOOLBAR ) );
		case WND_STATUSBAR:
			return( m->m_pcStatusBar != NULL && !( m->m_nBarsHidden & WND_STATUSBAR ) );
	}
	return( false );
}

void Window::AddStandardActions( uint32 nMenus )
{
	ActionList& cList = m->m_cActions;

	if( nMenus & STD_FILE_MENU )
	{
		AddAction( Action( "File", "close", "_Close", WM_CLOSE ).SetShortcut( "CTRL+W" ).SetIcon( "window-close" ) );
		AddAction( Action( "File", "quit", "_Quit", WM_QUIT_APP ).SetShortcut( "CTRL+Q" ).SetIcon( "application-exit" ) );
		cList.SetSeparatorBefore( "File", "quit", NULL );
	}
	if( nMenus & STD_EDIT_MENU )
	{
		static const struct { const char* pzName; const char* pzLabel; edit_command eCommand; const char* pzShortcut; const char* pzIcon; } asItems[] = {
			{ "undo", "_Undo", EDIT_UNDO, "CTRL+Z", "edit-undo" },
			{ "redo", "_Redo", EDIT_REDO, "CTRL+SHIFT+Z", "edit-redo" },
			{ "cut", "Cu_t", EDIT_CUT, "CTRL+X", "edit-cut" },
			{ "copy", "_Copy", EDIT_COPY, "CTRL+C", "edit-copy" },
			{ "paste", "_Paste", EDIT_PASTE, "CTRL+V", "edit-paste" },
			{ "delete", "_Delete", EDIT_DELETE, "", "edit-delete" },
			{ "select_all", "Select _All", EDIT_SELECT_ALL, "CTRL+A", "edit-select-all" },
		};
		for( uint i = 0; i < sizeof( asItems ) / sizeof( asItems[0] ); ++i )
		{
			Message* pcMsg = new Message( WM_EDIT );
			pcMsg->AddInt32( "command", asItems[i].eCommand );
			AddAction( Action( "Edit", asItems[i].pzName, asItems[i].pzLabel, pcMsg )
				.SetShortcut( asItems[i].pzShortcut ).SetIcon( asItems[i].pzIcon ) );
		}
		cList.SetSeparatorBefore( "Edit", "cut", "select_all", NULL );
	}
	if( nMenus & STD_VIEW_MENU )
	{
		AddAction( Action( "View", "show_toolbar", "_Toolbar", WM_TOGGLE_TOOLBAR ).SetCheckable( true ).SetChecked( IsBarVisible( WND_TOOLBAR ) ) );
		AddAction( Action( "View", "show_statusbar", "_Status bar", WM_TOGGLE_STATUSBAR ).SetCheckable( true ).SetChecked( IsBarVisible( WND_STATUSBAR ) ) );
	}
	if( nMenus & STD_HELP_MENU )
		AddAction( Action( "Help", "about", String( "_About " ) + program_name(), WM_ABOUT ).SetIcon( "help-about" ) );

	if( cList.GetCategoryDisplayOrder().empty() )
	{
		std::list<String> cOrder;
		cOrder.push_back( "File" );
		cOrder.push_back( "Edit" );
		cOrder.push_back( "*" );
		cOrder.push_back( "View" );
		cOrder.push_back( "Help" );
		cList.SetCategoryDisplayOrder( cOrder );
	}
}

ActionList& Window::GetActionList()
{
	return( m->m_cActions );
}

Action& Window::AddAction( const Action& cAction )
{
	return( AddAction( new Action( cAction ) ) );
}

Action& Window::AddAction( Action* pcAction )
{
	Action& cAction = m->m_cActions.AddAction( pcAction );
	_WatchActions();
	_RebuildActionBars();
	return( cAction );
}

bool Window::RemoveAction( const String& cName )
{
	Action* pcAction = m->m_cActions.FindAction( cName );
	if( pcAction == NULL )
		return( false );
	std::map<Action*, int>::iterator i = m->m_cActionWatches.find( pcAction );
	if( i != m->m_cActionWatches.end() )
	{
		pcAction->RemoveChangeHandler( i->second );
		m->m_cActionWatches.erase( i );
	}
	if( !m->m_cActions.RemoveAction( cName ) )
		return( false );
	// The bars' items may point at it: remake them now
	Message cRebuildNow( WM_ACTIONS_CHANGED );
	m->m_bActionsChangePosted = true;
	HandleMessage( &cRebuildNow );
	return( true );
}

Action* Window::FindAction( const String& cName ) const
{
	return( m->m_cActions.FindAction( cName ) );
}

/** Follow the window's actions: a change that alters the bars' shape
 *  remakes them (once, posted) */
void Window::_WatchActions()
{
	for( int i = 0; i < m->m_cActions.GetCount(); ++i )
	{
		Action* pcAction = m->m_cActions.GetActionAt( i );
		if( m->m_cActionWatches.find( pcAction ) != m->m_cActionWatches.end() )
			continue;
		m->m_cActionWatches[pcAction] = pcAction->AddChangeHandler( [this]( Action& a, uint32 nChanged ) {
			if( nChanged & Action::CHANGED_DESTROYED )
			{
				m->m_cActionWatches.erase( &a );
				return;
			}
			if( nChanged & ( Action::CHANGED_VISIBLE | Action::CHANGED_OTHER | Action::CHANGED_SHORTCUT ) )
				_RebuildActionBars();
		} );
	}
}

/** Remake the bars that were made from actions, once, from the window's
 *  thread (a change may come while a menu is open) */
void Window::_RebuildActionBars()
{
	if( !m->m_bMenuBarFromActions && m->m_pcToolBarActions == NULL )
	{
		_RegisterActionShortcuts();
		return;
	}
	if( m->m_bActionsChangePosted )
		return;
	m->m_bActionsChangePosted = true;
	PostMessage( WM_ACTIONS_CHANGED, this );
}

/** Each action's shortcut sends its WM_ACTION, menu or not */
void Window::_RegisterActionShortcuts()
{
	for( int i = 0; i < m->m_cActions.GetCount(); ++i )
	{
		Action* pcAction = m->m_cActions.GetActionAt( i );
		if( pcAction->GetShortcut() == "" )
			continue;
		Message* pcMsg = new Message( WM_ACTION );
		pcMsg->AddPointer( "action", pcAction );
		pcMsg->AddString( "name", pcAction->GetName() );
		AddShortcut( ShortcutKey( pcAction->GetShortcut() ), pcMsg );
	}
}

void Window::BuildMenuBar()
{
	m->m_bMenuBarFromActions = true;
	Menu* pcBar = new Menu( Rect( 0, 0, 1, 1 ), "window_menubar", ITEMS_IN_ROW, CF_FOLLOW_NONE );
	m->m_cActions.AsMenu( pcBar );
	pcBar->SetTargetForItems( this );
	for( int i = 0; i < pcBar->GetItemCount(); ++i )
		if( pcBar->GetSubMenuAt( i ) != NULL )
			pcBar->GetSubMenuAt( i )->SetTargetForItems( this );
	SetMenuBar( pcBar );
	_WatchActions();
	_RegisterActionShortcuts();
}

void Window::BuildToolBar( const ActionList& cActions )
{
	if( m->m_pcToolBarActions != &cActions )
	{
		ActionList* pcCopy = new ActionList( cActions );
		delete m->m_pcToolBarActions;
		m->m_pcToolBarActions = pcCopy;
	}
	_MakeBars();
	ToolBar* pcOld = m->m_pcToolBar;
	ToolBar* pcNew = new ToolBar( "window_toolbar", "Standard" );
	m->m_pcToolBar = m->m_pcToolBarActions->AsToolBar( pcNew );
	if( pcOld != NULL && pcOld->GetHost() != NULL )
	{
		// Where the old one was, with the items the user hid
		for( int i = 0; i < pcOld->GetItemCount(); ++i )
			if( !pcOld->IsItemShown( pcOld->GetItemAt( i )->GetName() ) )
				pcNew->SetItemShown( pcOld->GetItemAt( i )->GetName(), false );
		pcOld->GetHost()->ReplaceToolBar( pcOld, pcNew );
		delete pcOld;
	}
	else
	{
		delete pcOld;
		GetToolBars()->AddToolBar( pcNew, 0 );
	}
	_LayoutBars();
	_WatchActions();
	_RegisterActionShortcuts();
}

void Window::HandleMessage( Message* pcMessage )
{
	switch( pcMessage->GetCode() )
	{
		case WM_CLOSE:
			PostMessage( M_QUIT );
			break;
		case WM_QUIT_APP:
			Application::GetInstance()->PostMessage( M_QUIT );
			break;
		case WM_ACTIONS_CHANGED:
		{
			m->m_bActionsChangePosted = false;
			if( m->m_bMenuBarFromActions )
				BuildMenuBar();
			if( m->m_pcToolBarActions != NULL )
			{
				// Drop actions the window no longer has
				ActionList cKeep = *m->m_pcToolBarActions;
				for( int i = cKeep.GetCount() - 1; i >= 0; --i )
					if( !m->m_cActions.Contains( cKeep.GetActionAt( i ) ) )
						cKeep.RemoveAction( cKeep.GetActionAt( i )->GetName() );
				*m->m_pcToolBarActions = cKeep;
				BuildToolBar( *m->m_pcToolBarActions );
			}
			break;
		}
		case WM_MENUBAR_CLOSED:
		{
			View* pcFocus = m->m_pcFocusBeforeMenu;
			m->m_pcFocusBeforeMenu = NULL;
			if( pcFocus != NULL && dynamic_cast<Menu*>( GetFocusChild() ) != NULL )
				pcFocus->MakeFocus( true );
			break;
		}
		case WM_EDIT:
		{
			int32 nCommand;
			if( pcMessage->FindInt32( "command", &nCommand ) != 0 )
				break;
			for( View* pcView = _GetFocusBeforeMenu(); pcView != NULL && pcView != m->m_pcTopView; pcView = pcView->GetParent() )
			{
				if( pcView->DoEditCommand( ( edit_command )nCommand ) )
					break;
			}
			break;
		}
		case WM_TOGGLE_TOOLBAR:
		case WM_TOGGLE_STATUSBAR:
		{
			// From the View action: "checked" is its new state
			uint32 nBar = pcMessage->GetCode() == WM_TOGGLE_TOOLBAR ? WND_TOOLBAR : WND_STATUSBAR;
			bool bShow;
			if( pcMessage->FindBool( "checked", &bShow ) != 0 )
				bShow = !IsBarVisible( nBar );
			SetBarsVisible( nBar, bShow );
			break;
		}
		case WM_ABOUT:
		{
			String cName = program_name();
			Alert* pcAlert = new Alert( String( "About " ) + cName, cName, Alert::ALERT_INFO, 0, "OK", NULL );
			pcAlert->CenterInWindow( this );
			pcAlert->Go( NULL );
			break;
		}
		default:
			Looper::HandleMessage( pcMessage );
			break;
	}
}

/** F10 opens the menu bar's first menu; Alt and a letter the menu whose
 *  label has it underlined (after '_'), or starts with it.
 * \return true if the key opened a menu */
bool Window::_HandleMenuBarKey( const char* pzString, const char* pzRawString, uint32 nQualifiers )
{
	Menu* pcBar = m->m_pcMenuBar;
	if( pcBar == NULL || !pcBar->IsVisible() || pcBar->GetItemCount() == 0 || !pcBar->IsEnabled() )
		return( false );

	if( pzString[0] == VK_FUNCTION_KEY && GetCurrentMessage() != NULL )
	{
		int32 nKey;
		if( GetCurrentMessage()->FindInt32( "_raw_key", &nKey ) == 0 && nKey == 11 && ( nQualifiers & ( QUAL_CTRL | QUAL_ALT | QUAL_SHIFT ) ) == 0 )	// F10
		{
			pcBar->OpenItem( 0 );
			return( true );
		}
		return( false );
	}
	if( ( nQualifiers & QUAL_ALT ) && !( nQualifiers & QUAL_CTRL ) && pzRawString != NULL &&
	    isalnum( ( unsigned char )pzRawString[0] ) && pzRawString[1] == '\0' )
	{
		int nLetter = tolower( ( unsigned char )pzRawString[0] );
		for( int i = 0; i < pcBar->GetItemCount(); ++i )
		{
			MenuItem* pcItem = pcBar->GetItemAt( i );
			if( pcItem != NULL && pcItem->IsEnabled() && menu_letter( pcItem->GetLabel() ) == nLetter )
			{
				pcBar->OpenItem( i );
				return( true );
			}
		}
	}
	return( false );
}

/** A menu bar is taking the focus (a click, F10): remember who had it. */
void Window::_MenuBarOpened( View* pcBar )
{
	View* pcFocus = GetFocusChild();
	if( pcFocus != NULL && pcFocus != pcBar && dynamic_cast<Menu*>( pcFocus ) == NULL )
		m->m_pcFocusBeforeMenu = pcFocus;
}

/** A menu bar closed; called from any thread. */
void Window::_MenuBarClosed()
{
	PostMessage( WM_MENUBAR_CLOSED, this );
}

/** The focused view, or the one that had the focus before a menu bar took
 *  it: where a menu's command is meant to go. */
View* Window::_GetFocusBeforeMenu() const
{
	View* pcFocus = GetFocusChild();
	if( m->m_pcFocusBeforeMenu != NULL && ( pcFocus == NULL || dynamic_cast<Menu*>( pcFocus ) != NULL ) )
		return( m->m_pcFocusBeforeMenu );
	return( pcFocus );
}
