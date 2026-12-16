// A window's bars: the menu bar, toolbar and status bar around the content
// view, laid out as the window resizes and bars come and go; the standard
// menus and their commands

#include <gtest/gtest.h>

#include <gui/window.h>
#include <gui/menu.h>
#include <gui/checkmenu.h>
#include <gui/toolbar.h>
#include <gui/statusbar.h>
#include <gui/textfield.h>

using namespace os;

namespace {

// The bars, the content view and the window's bounds share edges
void expect_tiled( Window* pcWindow )
{
	Rect cBounds = pcWindow->GetBounds();
	View* pcContent = pcWindow->GetContentView();
	float vTop = cBounds.top;
	if( pcWindow->IsBarVisible( WND_MENUBAR ) )
	{
		Rect cBar = pcWindow->GetMenuBar()->GetFrame();
		EXPECT_FLOAT_EQ( vTop, cBar.top );
		EXPECT_FLOAT_EQ( cBounds.left, cBar.left );
		EXPECT_FLOAT_EQ( cBounds.right, cBar.right );
		vTop = cBar.bottom + 1.0f;
	}
	if( pcWindow->IsBarVisible( WND_TOOLBAR ) )
	{
		Rect cBar = pcWindow->GetToolBar()->GetFrame();
		EXPECT_FLOAT_EQ( vTop, cBar.top );
		EXPECT_FLOAT_EQ( cBounds.right, cBar.right );
		vTop = cBar.bottom + 1.0f;
	}
	float vBottom = cBounds.bottom;
	if( pcWindow->IsBarVisible( WND_STATUSBAR ) )
	{
		Rect cBar = pcWindow->GetStatusBar()->GetFrame();
		EXPECT_FLOAT_EQ( vBottom, cBar.bottom );
		EXPECT_FLOAT_EQ( cBounds.right, cBar.right );
		EXPECT_GE( cBar.Height(), 20.0f );
		vBottom = cBar.top - 1.0f;
	}
	EXPECT_FLOAT_EQ( vTop, pcContent->GetFrame().top );
	EXPECT_FLOAT_EQ( vBottom, pcContent->GetFrame().bottom );
	EXPECT_FLOAT_EQ( cBounds.right, pcContent->GetFrame().right );
}

}

TEST( WindowBars, BarsSurroundTheContentAndFollowTheWindow )
{
	Window* pcWindow = new Window( Rect( 40, 40, 339, 239 ), "bars_test", "Bars", WND_MENUBAR | WND_STATUSBAR );
	pcWindow->Lock();
	pcWindow->AddStandardMenus();
	EXPECT_TRUE( pcWindow->IsBarVisible( WND_MENUBAR ) );
	EXPECT_TRUE( pcWindow->IsBarVisible( WND_STATUSBAR ) );
	EXPECT_FALSE( pcWindow->IsBarVisible( WND_TOOLBAR ) );
	EXPECT_GT( pcWindow->GetMenuBar()->GetFrame().Height(), 10.0f );

	// AddChild() puts views in the content view, and they follow it
	View* pcView = new View( pcWindow->GetContentView()->GetBounds(), "fill", CF_FOLLOW_ALL );
	pcWindow->AddChild( pcView );
	EXPECT_EQ( pcWindow->GetContentView(), pcView->GetParent() );
	expect_tiled( pcWindow );

	pcWindow->ResizeBy( 60, 50 );
	expect_tiled( pcWindow );
	EXPECT_FLOAT_EQ( pcWindow->GetContentView()->GetBounds().Height(), pcView->GetFrame().Height() );
	EXPECT_FLOAT_EQ( pcWindow->GetContentView()->GetBounds().Width(), pcView->GetFrame().Width() );

	// A toolbar with a button goes under the menu bar
	pcWindow->GetToolBar()->AddButton( "open", "Open", NULL, new Message( 1 ) );
	pcWindow->SetBarsVisible( WND_TOOLBAR, true );
	EXPECT_TRUE( pcWindow->IsBarVisible( WND_TOOLBAR ) );
	expect_tiled( pcWindow );
	pcWindow->Unlock();
	pcWindow->Terminate();
}

TEST( WindowBars, HidingABarGivesItsRoomToTheContent )
{
	Window* pcWindow = new Window( Rect( 40, 40, 339, 239 ), "bars_test", "Bars", WND_BARS );
	pcWindow->Lock();
	pcWindow->AddStandardMenus( STD_VIEW_MENU );
	float vHeight = pcWindow->GetContentView()->GetFrame().Height();

	// The View menu's items show the bars' state, and follow it
	Menu* pcView = pcWindow->GetMenuBar()->GetSubMenuAt( 0 );
	ASSERT_TRUE( pcView != NULL );
	CheckMenu* pcStatusItem = dynamic_cast<CheckMenu*>( pcView->GetItemAt( 1 ) );
	ASSERT_TRUE( pcStatusItem != NULL );
	EXPECT_TRUE( pcStatusItem->IsChecked() );

	Message cToggle( WM_TOGGLE_STATUSBAR );
	pcWindow->HandleMessage( &cToggle );
	EXPECT_FALSE( pcWindow->IsBarVisible( WND_STATUSBAR ) );
	EXPECT_FALSE( pcWindow->GetStatusBar()->IsVisible() );
	EXPECT_FALSE( pcStatusItem->IsChecked() );
	EXPECT_GT( pcWindow->GetContentView()->GetFrame().Height(), vHeight );
	expect_tiled( pcWindow );

	pcWindow->SetBarsVisible( WND_STATUSBAR, true );
	EXPECT_TRUE( pcStatusItem->IsChecked() );
	EXPECT_FLOAT_EQ( vHeight, pcWindow->GetContentView()->GetFrame().Height() );
	pcWindow->Unlock();
	pcWindow->Terminate();
}

TEST( WindowBars, ViewsAddedBeforeTheBarsMoveIntoTheContent )
{
	Window* pcWindow = new Window( Rect( 40, 40, 339, 239 ), "bars_test", "Bars" );
	pcWindow->Lock();
	// No bars: the content view is the top view
	View* pcTop = pcWindow->GetContentView();
	View* pcView = new View( pcWindow->GetBounds(), "fill", CF_FOLLOW_ALL );
	pcWindow->AddChild( pcView );
	EXPECT_EQ( pcTop, pcView->GetParent() );

	pcWindow->GetMenuBar()->AddItem( new Menu( Rect(), "File", ITEMS_IN_COLUMN ) );
	EXPECT_NE( pcTop, pcWindow->GetContentView() );
	EXPECT_EQ( pcWindow->GetContentView(), pcView->GetParent() );
	pcWindow->SetMenuBar( pcWindow->GetMenuBar() );	// the same: nothing changes
	expect_tiled( pcWindow );
	EXPECT_FLOAT_EQ( pcWindow->GetContentView()->GetBounds().Height(), pcView->GetFrame().Height() );

	// Removing the menu bar
	pcWindow->SetMenuBar( NULL );
	EXPECT_FALSE( pcWindow->IsBarVisible( WND_MENUBAR ) );
	EXPECT_FLOAT_EQ( pcWindow->GetBounds().top, pcWindow->GetContentView()->GetFrame().top );
	pcWindow->Unlock();
	pcWindow->Terminate();
}

TEST( WindowBars, StandardMenus )
{
	Window* pcWindow = new Window( Rect( 40, 40, 339, 239 ), "bars_test", "Bars" );
	pcWindow->Lock();
	pcWindow->AddStandardMenus();
	Menu* pcBar = pcWindow->GetMenuBar();
	ASSERT_EQ( 4, pcBar->GetItemCount() );
	EXPECT_EQ( String( "File" ), pcBar->GetItemAt( 0 )->GetLabel() );
	EXPECT_EQ( String( "Edit" ), pcBar->GetItemAt( 1 )->GetLabel() );
	EXPECT_EQ( String( "View" ), pcBar->GetItemAt( 2 )->GetLabel() );
	EXPECT_EQ( String( "Help" ), pcBar->GetItemAt( 3 )->GetLabel() );
	Menu* pcEdit = pcBar->GetSubMenuAt( 1 );
	ASSERT_TRUE( pcEdit != NULL );
	EXPECT_EQ( String( "CTRL+C" ), pcEdit->FindItem( "Copy" )->GetShortcut() );
	EXPECT_EQ( String( "CTRL+W" ), pcBar->GetSubMenuAt( 0 )->FindItem( "Close" )->GetShortcut() );
	pcWindow->Unlock();
	pcWindow->Terminate();
}

TEST( WindowBars, EditCommandsGoToTheFocusedView )
{
	Window* pcWindow = new Window( Rect( 40, 40, 339, 239 ), "bars_test", "Bars", WND_MENUBAR );
	pcWindow->Lock();
	pcWindow->AddStandardMenus( STD_EDIT_MENU );
	TextField* pcField = new TextField( Rect( 10, 10, 200, 30 ), "field", "hello" );
	pcWindow->AddChild( pcField );
	pcField->MakeFocus();

	Message cSelectAll( WM_EDIT );
	cSelectAll.AddInt32( "command", EDIT_SELECT_ALL );
	pcWindow->HandleMessage( &cSelectAll );
	int nStart, nEnd;
	pcField->GetSelection( &nStart, &nEnd );
	EXPECT_EQ( 0, nStart );
	EXPECT_EQ( 5, nEnd );

	Message cDelete( WM_EDIT );
	cDelete.AddInt32( "command", EDIT_DELETE );
	pcWindow->HandleMessage( &cDelete );
	EXPECT_EQ( String( "" ), pcField->GetText() );

	Message cUndo( WM_EDIT );
	cUndo.AddInt32( "command", EDIT_UNDO );
	pcWindow->HandleMessage( &cUndo );
	EXPECT_EQ( String( "hello" ), pcField->GetText() );

	// A read-only field refuses Delete
	pcField->SetReadOnly( true );
	pcField->SelectAll();
	pcWindow->HandleMessage( &cDelete );
	EXPECT_EQ( String( "hello" ), pcField->GetText() );
	pcWindow->Unlock();
	pcWindow->Terminate();
}
