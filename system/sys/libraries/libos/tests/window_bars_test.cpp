// A window's bars: the menu bar, toolbar and status bar around the content
// view, laid out as the window resizes and bars come and go; the standard
// menus and their commands

#include <gtest/gtest.h>
#include "test_util.h"

#include <gui/window.h>
#include <gui/menu.h>
#include <gui/checkmenu.h>
#include <gui/toolbar.h>
#include <gui/toolbarhost.h>
#include <gui/statusbar.h>
#include <gui/textfield.h>
#include <gui/action.h>
#include <gui/button.h>
#include <gui/actionlist.h>
#include <util/application.h>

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
		Rect cBar = pcWindow->GetToolBars()->GetFrame();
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
	pcWindow->AddStandardActions();
	pcWindow->BuildMenuBar();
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
	pcWindow->GetToolBar()->AddAction( "Open", "document-open", new Message( 1 ) );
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
	pcWindow->AddStandardActions( STD_VIEW_MENU );
	pcWindow->BuildMenuBar();
	float vHeight = pcWindow->GetContentView()->GetFrame().Height();

	// The View menu's items show the bars' state, and follow it
	Menu* pcView = pcWindow->GetMenuBar()->GetSubMenuAt( 0 );
	ASSERT_TRUE( pcView != NULL );
	CheckMenu* pcStatusItem = dynamic_cast<CheckMenu*>( pcView->GetItemAt( 1 ) );
	ASSERT_TRUE( pcStatusItem != NULL );
	EXPECT_TRUE( pcStatusItem->IsChecked() );
	Action* pcStatusAction = pcWindow->FindAction( "show_statusbar" );
	ASSERT_TRUE( pcStatusAction != NULL );
	EXPECT_TRUE( pcStatusAction->IsChecked() );

	Message cToggle( WM_TOGGLE_STATUSBAR );
	pcWindow->HandleMessage( &cToggle );
	EXPECT_FALSE( pcStatusAction->IsChecked() );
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

TEST( WindowBars, StandardActions )
{
	Window* pcWindow = new Window( Rect( 40, 40, 339, 239 ), "bars_test", "Bars" );
	pcWindow->Lock();
	pcWindow->AddStandardActions();
	// The application's own menus go between Edit and View
	pcWindow->AddAction( Action( "Format", "bigger", "_Bigger", 1 ) );
	pcWindow->BuildMenuBar();
	Menu* pcBar = pcWindow->GetMenuBar();
	ASSERT_EQ( 5, pcBar->GetItemCount() );
	EXPECT_EQ( String( "File" ), pcBar->GetItemAt( 0 )->GetLabel() );
	EXPECT_EQ( String( "Edit" ), pcBar->GetItemAt( 1 )->GetLabel() );
	EXPECT_EQ( String( "Format" ), pcBar->GetItemAt( 2 )->GetLabel() );
	EXPECT_EQ( String( "View" ), pcBar->GetItemAt( 3 )->GetLabel() );
	EXPECT_EQ( String( "Help" ), pcBar->GetItemAt( 4 )->GetLabel() );
	Menu* pcEdit = pcBar->GetSubMenuAt( 1 );
	ASSERT_TRUE( pcEdit != NULL );
	// Underscores aren't shown; separators where the list says
	EXPECT_EQ( String( "Bigger" ), pcBar->GetSubMenuAt( 2 )->GetItemAt( 0 )->GetLabel() );
	EXPECT_TRUE( dynamic_cast<MenuSeparator*>( pcEdit->GetItemAt( 2 ) ) != NULL );
	EXPECT_EQ( String( "CTRL+C" ), pcEdit->FindItem( "Copy" )->GetShortcut() );
	EXPECT_EQ( String( "CTRL+W" ), pcBar->GetSubMenuAt( 0 )->FindItem( "Close" )->GetShortcut() );
	pcWindow->Unlock();
	pcWindow->Terminate();
}

TEST( WindowBars, EditCommandsGoToTheFocusedView )
{
	Window* pcWindow = new Window( Rect( 40, 40, 339, 239 ), "bars_test", "Bars", WND_MENUBAR );
	pcWindow->Lock();
	pcWindow->AddStandardActions( STD_EDIT_MENU );
	pcWindow->BuildMenuBar();
	TextField* pcField = new TextField( Rect( 10, 10, 200, 30 ), "field", "hello" );
	pcWindow->AddChild( pcField );
	pcField->MakeFocus();

	// The Select All action's message, as its menu item sends it
	Message cSelectAll( WM_ACTION );
	cSelectAll.AddPointer( "action", pcWindow->FindAction( "select_all" ) );
	pcWindow->HandleMessage( &cSelectAll );
	// It posts its WM_EDIT to the window: do that one here
	Message cSelectAllEdit( WM_EDIT );
	cSelectAllEdit.AddInt32( "command", EDIT_SELECT_ALL );
	pcWindow->HandleMessage( &cSelectAllEdit );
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

// Actions: items made from one follow it
TEST( Actions, MenuItemsAndButtonsFollowTheirAction )
{
	Action cSave( "File", "save", "_Save", 100, "Save the document", "CTRL+S", "Save" );
	MenuItem* pcItem = cSave.AsMenuItem();
	Button* pcButton = cSave.AsButton();
	EXPECT_EQ( String( "Save" ), pcItem->GetLabel() );
	EXPECT_EQ( String( "CTRL+S" ), pcItem->GetShortcut() );
	EXPECT_TRUE( pcItem->IsEnabled() );
	EXPECT_TRUE( Contains( pcButton->GetToolTip(), "Save the document" ) );

	cSave.SetEnable( false ).SetLabel( "Save _All" );
	EXPECT_FALSE( pcItem->IsEnabled() );
	EXPECT_FALSE( pcButton->IsEnabled() );
	EXPECT_EQ( String( "Save All" ), pcItem->GetLabel() );
	// The button shows the short label
	EXPECT_EQ( String( "Save" ), pcButton->GetLabel() );

	Action cWrap( "View", "wrap", "Word wrap", 0 );
	cWrap.SetCheckable( true );
	CheckMenu* pcCheck = dynamic_cast<CheckMenu*>( cWrap.AsMenuItem() );
	ASSERT_TRUE( pcCheck != NULL );
	EXPECT_FALSE( pcCheck->IsChecked() );
	cWrap.SetChecked( true );
	EXPECT_TRUE( pcCheck->IsChecked() );

	// An item outliving its action is left alone
	{
		Action cGone( "File", "gone", 101 );
		delete cGone.AsMenuItem();
		pcItem = cGone.AsMenuItem();
	}
	delete pcItem;
	delete pcCheck;
	delete pcButton;
}

TEST( Actions, TriggerFlipsCallsAndSends )
{
	int nCalls = 0;
	Action cWrap( "View", "wrap", "Word wrap", 0 );
	cWrap.SetCheckable( true ).SetHandler( [&]( Action& a ) { ++nCalls; } );
	cWrap.Trigger();
	EXPECT_TRUE( cWrap.IsChecked() );
	EXPECT_EQ( 1, nCalls );
	cWrap.SetEnable( false );
	cWrap.Trigger();
	EXPECT_TRUE( cWrap.IsChecked() );
	EXPECT_EQ( 1, nCalls );

	// A copy has the settings but not the followers
	Action cCopy( cWrap );
	EXPECT_EQ( String( "wrap" ), cCopy.GetName() );
	EXPECT_FALSE( cCopy.IsEnabled() );
	EXPECT_TRUE( cCopy.IsChecked() );
}

TEST( Actions, ListCategoriesOrderAndFilters )
{
	ActionList cList;
	cList.AddAction( Action( "Edit", "copy", 1 ) );
	cList.AddAction( Action( "File", "open", 2 ) );
	cList.AddAction( Action( "Edit", "paste", 3 ) );
	cList.AddAction( Action( "Help", "about", 4 ) );
	cList.AddAction( Action( "Tools", "spell", 5 ) );

	std::list<String> cCategories = cList.GetCategories();
	ASSERT_EQ( 4u, cCategories.size() );
	EXPECT_EQ( String( "Edit" ), cCategories.front() );	// as first added

	cList.SetCategoryDisplayOrder( "File", "Edit", "*", "Help", NULL );
	cCategories = cList.GetCategories();
	std::vector<String> cOrder( cCategories.begin(), cCategories.end() );
	ASSERT_EQ( 4u, cOrder.size() );
	EXPECT_EQ( String( "File" ), cOrder[0] );
	EXPECT_EQ( String( "Edit" ), cOrder[1] );
	EXPECT_EQ( String( "Tools" ), cOrder[2] );
	EXPECT_EQ( String( "Help" ), cOrder[3] );

	ActionList cEdit = cList.FilterTo( "Edit", NULL );
	EXPECT_EQ( 2, cEdit.GetCount() );
	// Filters share the actions
	cEdit.FindAction( "copy" )->SetEnable( false );
	EXPECT_FALSE( cList.FindAction( "copy" )->IsEnabled() );
	EXPECT_EQ( 3, cList.FilterOut( "Edit", NULL ).GetCount() );
	EXPECT_TRUE( cList.FindAction( "Tools", "spell" ) != NULL );
	EXPECT_TRUE( cList.FindAction( "Help", "spell" ) == NULL );

	cList.SetCategoryDisplayName( "Tools", "_Tools" );
	cList.FindAction( "paste" )->SetVisible( false );
	Menu* pcBar = cList.AsMenu();
	ASSERT_EQ( 4, pcBar->GetItemCount() );
	EXPECT_EQ( String( "Tools" ), pcBar->GetItemAt( 2 )->GetLabel() );
	EXPECT_EQ( 1, pcBar->GetSubMenuAt( 1 )->GetItemCount() );	// paste is hidden
	delete pcBar;

	Menu* pcPopup = cList.AsPopupMenu();
	EXPECT_EQ( 4 + 3, pcPopup->GetItemCount() );	// four items, three separators
	delete pcPopup;
}

TEST( Actions, WindowTriggersRemakesAndGroups )
{
	Window* pcWindow = new Window( Rect( 40, 40, 339, 239 ), "actions_test", "Actions" );
	pcWindow->Start();	// Running, for the remake posted to it
	pcWindow->Lock();
	int nLeft = 0;
	pcWindow->AddAction( Action( "Format", "left", "_Left", 0 ).SetRadioGroup( "align" ).SetCheckable( true ).SetChecked( true )
		.SetHandler( [&]( Action& ) { ++nLeft; } ) );
	pcWindow->AddAction( Action( "Format", "right", "_Right", 0 ).SetRadioGroup( "align" ).SetCheckable( true ) );
	pcWindow->BuildMenuBar();
	pcWindow->BuildToolBar( pcWindow->GetActionList() );
	EXPECT_EQ( 1, pcWindow->GetMenuBar()->GetItemCount() );
	EXPECT_TRUE( pcWindow->FindView( "right" ) != NULL );

	// Triggering one of a group checks it and unchecks the rest
	Message cRight( WM_ACTION );
	cRight.AddPointer( "action", pcWindow->FindAction( "right" ) );
	pcWindow->DispatchMessage( &cRight, pcWindow );
	EXPECT_TRUE( pcWindow->FindAction( "right" )->IsChecked() );
	EXPECT_FALSE( pcWindow->FindAction( "left" )->IsChecked() );
	Message cLeft( WM_ACTION );
	cLeft.AddPointer( "action", pcWindow->FindAction( "left" ) );
	pcWindow->DispatchMessage( &cLeft, pcWindow );
	EXPECT_EQ( 1, nLeft );
	EXPECT_TRUE( pcWindow->FindAction( "left" )->IsChecked() );
	EXPECT_FALSE( pcWindow->FindAction( "right" )->IsChecked() );

	// A pointer the window doesn't have is ignored
	Action cStranger( "Format", "stranger", 0 );
	Message cBad( WM_ACTION );
	cBad.AddPointer( "action", &cStranger );
	pcWindow->DispatchMessage( &cBad, pcWindow );

	// Adding an action remakes the menu bar (from the window's thread)
	pcWindow->AddAction( Action( "Tools", "spell", "_Spelling", 0 ) );
	pcWindow->Unlock();
	for( int i = 0; i < 100; ++i )
	{
		pcWindow->Lock();
		int n = pcWindow->GetMenuBar()->GetItemCount();
		pcWindow->Unlock();
		if( n == 2 )
			break;
		snooze( 20000 );
	}
	pcWindow->Lock();
	EXPECT_EQ( 2, pcWindow->GetMenuBar()->GetItemCount() );
	// Removing one remakes them at once
	EXPECT_TRUE( pcWindow->RemoveAction( "right" ) );
	EXPECT_EQ( 1, pcWindow->GetMenuBar()->GetSubMenuAt( 0 )->GetItemCount() );
	EXPECT_TRUE( pcWindow->FindView( "right" ) == NULL );
	pcWindow->Unlock();
	pcWindow->Terminate();
}

// Menus and toolbars take actions, as Qt's do
TEST( Actions, MenusAndToolBarsAddActions )
{
	Window* pcWindow = new Window( Rect( 40, 40, 339, 239 ), "actions_test", "Actions" );
	pcWindow->Lock();
	Action& cSave = pcWindow->AddAction( Action( "File", "save", "_Save", 7 ).SetShortcut( "CTRL+S" ) );

	// One action in a menu and a toolbar: both follow it
	Menu* pcMenu = new Menu( Rect(), "File", ITEMS_IN_COLUMN );
	pcMenu->AddAction( &cSave );
	pcMenu->AddSeparator();
	int nCalls = 0;
	Action* pcOwned = pcMenu->AddAction( "Print", [&]( Action& ) { ++nCalls; }, "CTRL+P" );
	Action* pcPlain = pcMenu->AddAction( "Close", new Message( 8 ), "CTRL+W" );
	EXPECT_EQ( 4, pcMenu->GetItemCount() );
	std::vector<Action*> cActions = pcMenu->GetActions();
	ASSERT_EQ( 3u, cActions.size() );
	EXPECT_EQ( &cSave, cActions[0] );
	EXPECT_EQ( pcOwned, cActions[1] );
	EXPECT_EQ( String( "CTRL+W" ), pcPlain->GetShortcut() );
	EXPECT_EQ( 8, pcPlain->GetCode() );
	EXPECT_EQ( &cSave, pcMenu->GetItemAt( 0 )->GetAction() );

	ToolBar* pcBar = pcWindow->GetToolBar();
	pcBar->AddAction( &cSave );
	Action* pcNew = pcBar->AddAction( "New", "document-new", new Message( 9 ) );
	cActions = pcBar->GetActions();
	ASSERT_EQ( 2u, cActions.size() );
	EXPECT_EQ( &cSave, cActions[0] );
	EXPECT_EQ( pcNew, cActions[1] );

	cSave.SetEnable( false );
	EXPECT_FALSE( pcMenu->GetItemAt( 0 )->IsEnabled() );
	EXPECT_FALSE( dynamic_cast<Button*>( pcWindow->FindView( "save" ) )->IsEnabled() );

	// A WM_ACTION reaching the window runs the action
	Message cPrint( WM_ACTION );
	cPrint.AddPointer( "action", pcOwned );
	pcWindow->DispatchMessage( &cPrint, pcWindow );
	EXPECT_EQ( 1, nCalls );
	EXPECT_TRUE( Action::FromMessage( &cPrint ) == pcOwned );

	// Its actions go with the menu
	delete pcMenu;
	EXPECT_TRUE( Action::FromMessage( &cPrint ) == NULL );
	pcWindow->DispatchMessage( &cPrint, pcWindow );
	EXPECT_EQ( 1, nCalls );
	pcWindow->Unlock();
	pcWindow->Terminate();
}
