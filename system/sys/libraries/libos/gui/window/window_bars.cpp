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
#include <gui/statusbar.h>
#include <gui/requesters.h>

#include "window_private.h"

using namespace os;

namespace {

// Posted by a menu bar as it closes (from a menu's own thread): the
// focus goes back to where it was
enum { WM_MENUBAR_CLOSED = 0x7e570100 };

const float MIN_STATUSBAR_HEIGHT = 22.0f;

CheckMenu* find_check_item( Menu* pcMenu, int nCode )
{
	if( pcMenu == NULL )
		return( NULL );
	for( int i = 0; i < pcMenu->GetItemCount(); ++i )
	{
		MenuItem* pcItem = pcMenu->GetItemAt( i );
		if( pcItem == NULL )
			continue;
		if( pcItem->GetSubMenu() != NULL )
		{
			CheckMenu* pcFound = find_check_item( pcItem->GetSubMenu(), nCode );
			if( pcFound != NULL )
				return( pcFound );
		}
		else if( pcItem->GetMessage() != NULL && pcItem->GetMessage()->GetCode() == nCode )
			return( dynamic_cast<CheckMenu*>( pcItem ) );
	}
	return( NULL );
}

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
	if( m->m_pcToolBar != NULL )
	{
		bool bShow = !( m->m_nBarsHidden & WND_TOOLBAR );
		if( bShow )
		{
			float vHeight = m->m_pcToolBar->GetPreferredSize( false ).y;
			m->m_pcToolBar->SetFrame( Rect( cBounds.left, vTop, cBounds.right, vTop + vHeight - 1.0f ) );
			vTop += vHeight;
		}
		if( m->m_pcToolBar->IsVisible() != bShow )
			m->m_pcToolBar->Show( bShow );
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

	Rect cContent( cBounds.left, vTop, cBounds.right, std::max( vTop, vBottom ) );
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
		_MakeBars();
		m->m_pcToolBar = new ToolBar( Rect( 0, 0, 1, 1 ), "window_toolbar", CF_FOLLOW_NONE );
		m->m_pcTopView->AddChild( m->m_pcToolBar );
		_LayoutBars();
	}
	return( m->m_pcToolBar );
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

void Window::SetBarsVisible( uint32 nBars, bool bVisible )
{
	nBars &= WND_BARS;
	if( bVisible )
		m->m_nBarsHidden &= ~nBars;
	else
		m->m_nBarsHidden |= nBars;
	_LayoutBars();

	CheckMenu* pcItem;
	if( ( nBars & WND_TOOLBAR ) && ( pcItem = find_check_item( m->m_pcMenuBar, WM_TOGGLE_TOOLBAR ) ) != NULL )
		pcItem->SetChecked( bVisible );
	if( ( nBars & WND_STATUSBAR ) && ( pcItem = find_check_item( m->m_pcMenuBar, WM_TOGGLE_STATUSBAR ) ) != NULL )
		pcItem->SetChecked( bVisible );
}

bool Window::IsBarVisible( uint32 nBar ) const
{
	switch( nBar )
	{
		case WND_MENUBAR:
			return( m->m_pcMenuBar != NULL && !( m->m_nBarsHidden & WND_MENUBAR ) );
		case WND_TOOLBAR:
			return( m->m_pcToolBar != NULL && !( m->m_nBarsHidden & WND_TOOLBAR ) );
		case WND_STATUSBAR:
			return( m->m_pcStatusBar != NULL && !( m->m_nBarsHidden & WND_STATUSBAR ) );
	}
	return( false );
}

void Window::AddStandardMenus( uint32 nMenus )
{
	Menu* pcBar = GetMenuBar();

	if( nMenus & STD_FILE_MENU )
	{
		Menu* pcFile = new Menu( Rect(), "File", ITEMS_IN_COLUMN );
		pcFile->AddItem( "Close", new Message( WM_CLOSE ), "CTRL+W" );
		pcFile->AddItem( new MenuSeparator() );
		pcFile->AddItem( "Quit", new Message( WM_QUIT_APP ), "CTRL+Q" );
		pcFile->SetTargetForItems( this );
		pcBar->AddItem( pcFile );
	}
	if( nMenus & STD_EDIT_MENU )
	{
		static const struct { const char* pzLabel; edit_command eCommand; const char* pzShortcut; bool bSeparator; } asItems[] = {
			{ "Undo", EDIT_UNDO, "CTRL+Z", false },
			{ "Redo", EDIT_REDO, "CTRL+SHIFT+Z", true },
			{ "Cut", EDIT_CUT, "CTRL+X", false },
			{ "Copy", EDIT_COPY, "CTRL+C", false },
			{ "Paste", EDIT_PASTE, "CTRL+V", false },
			{ "Delete", EDIT_DELETE, "", true },
			{ "Select All", EDIT_SELECT_ALL, "CTRL+A", false },
		};
		Menu* pcEdit = new Menu( Rect(), "Edit", ITEMS_IN_COLUMN );
		for( uint i = 0; i < sizeof( asItems ) / sizeof( asItems[0] ); ++i )
		{
			Message* pcMsg = new Message( WM_EDIT );
			pcMsg->AddInt32( "command", asItems[i].eCommand );
			pcEdit->AddItem( asItems[i].pzLabel, pcMsg, asItems[i].pzShortcut );
			if( asItems[i].bSeparator )
				pcEdit->AddItem( new MenuSeparator() );
		}
		pcEdit->SetTargetForItems( this );
		pcBar->AddItem( pcEdit );
	}
	if( nMenus & STD_VIEW_MENU )
	{
		Menu* pcView = new Menu( Rect(), "View", ITEMS_IN_COLUMN );
		pcView->AddItem( new CheckMenu( "Toolbar", new Message( WM_TOGGLE_TOOLBAR ), IsBarVisible( WND_TOOLBAR ) ) );
		pcView->AddItem( new CheckMenu( "Status bar", new Message( WM_TOGGLE_STATUSBAR ), IsBarVisible( WND_STATUSBAR ) ) );
		pcView->SetTargetForItems( this );
		pcBar->AddItem( pcView );
	}
	if( nMenus & STD_HELP_MENU )
	{
		Menu* pcHelp = new Menu( Rect(), "Help", ITEMS_IN_COLUMN );
		pcHelp->AddItem( String( "About " ) + program_name(), new Message( WM_ABOUT ) );
		pcHelp->SetTargetForItems( this );
		pcBar->AddItem( pcHelp );
	}
	_LayoutBars();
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
			SetBarsVisible( WND_TOOLBAR, !IsBarVisible( WND_TOOLBAR ) );
			break;
		case WM_TOGGLE_STATUSBAR:
			SetBarsVisible( WND_STATUSBAR, !IsBarVisible( WND_STATUSBAR ) );
			break;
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
