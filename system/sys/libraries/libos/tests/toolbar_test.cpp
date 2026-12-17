// Toolbar bands: a toolbar's overflow and hidden items, a host's rows,
// moves, wrapping and saved layout, and a window's toolbar edges

#include <gtest/gtest.h>
#include "test_util.h"

#include <gui/window.h>
#include <gui/toolbar.h>
#include <gui/toolbarhost.h>
#include <gui/action.h>
#include <gui/menu.h>
#include <util/json.h>
#include <util/application.h>

using namespace os;

namespace {

ToolBar* make_bar( const char* pzName, int nButtons )
{
	ToolBar* pcBar = new ToolBar( pzName, pzName );
	for( int i = 0; i < nButtons; ++i )
		pcBar->AddAction( String().Format( "%s %d", pzName, i ), "document-new", new Message( 100 + i ) );
	return pcBar;
}

}

TEST( ToolBars, ItemsThatDontFitOverflow )
{
	ToolBar* pcBar = make_bar( "edit", 6 );
	pcBar->AddSeparator();
	pcBar->AddAction( "Last", "edit-find", new Message( 1 ) );
	Point cWant = pcBar->GetPreferredSize( false );
	EXPECT_GT( cWant.x, pcBar->GetMinimumSize().x );

	pcBar->SetFrame( Rect( 0, 0, cWant.x - 1.0f, cWant.y - 1.0f ) );
	EXPECT_EQ( 0u, pcBar->GetOverflowItems().size() );
	EXPECT_EQ( 7u, pcBar->GetActions().size() );
	EXPECT_EQ( String( "edit 0" ), pcBar->GetActions()[0]->GetName() );

	// Half as wide: the last ones go in the overflow menu, in order
	pcBar->SetFrame( Rect( 0, 0, floor( cWant.x / 2.0f ), cWant.y - 1.0f ) );
	std::vector<View*> cOver = pcBar->GetOverflowItems();
	ASSERT_GT( cOver.size(), 0u );
	EXPECT_EQ( pcBar->FindItem( "Last" ), cOver.back() );

	// Hidden by the user: not shown, not in the overflow, and less wide
	pcBar->SetItemShown( "Last", false );
	EXPECT_FALSE( pcBar->IsItemShown( "Last" ) );
	cOver = pcBar->GetOverflowItems();
	EXPECT_TRUE( std::find( cOver.begin(), cOver.end(), pcBar->FindItem( "Last" ) ) == cOver.end() );
	EXPECT_LT( pcBar->GetPreferredSize( false ).x, cWant.x );
	delete pcBar;
}

TEST( ToolBars, VerticalToolBarsAreColumns )
{
	ToolBar* pcBar = make_bar( "tools", 3 );
	Point cRow = pcBar->GetPreferredSize( false );
	pcBar->SetOrientation( VERTICAL );
	Point cColumn = pcBar->GetPreferredSize( false );
	EXPECT_GT( cRow.x, cRow.y );
	EXPECT_GT( cColumn.y, cColumn.x );
	delete pcBar;
}

TEST( ToolBars, HostRowsMovesAndLayout )
{
	ToolBarHost* pcHost = new ToolBarHost( Rect( 0, 0, 799, 39 ), "host" );
	ToolBar* pcA = make_bar( "a", 3 );
	ToolBar* pcB = make_bar( "b", 2 );
	ToolBar* pcC = make_bar( "c", 2 );
	pcHost->AddToolBar( pcA );
	pcHost->AddToolBar( pcB );
	pcHost->AddToolBar( pcC, 1 );
	EXPECT_EQ( 2, pcHost->GetRowCount() );
	EXPECT_EQ( 3, pcHost->GetToolBarCount() );
	EXPECT_EQ( 0, pcHost->GetRowOf( pcB ) );
	EXPECT_EQ( 1, pcHost->GetRowOf( pcC ) );
	EXPECT_EQ( pcHost, pcA->GetHost() );
	EXPECT_TRUE( pcA->IsMovable() );

	// Two rows are thicker than one; a narrow host wraps
	const float vTwoRows = pcHost->GetThickness( 800 );
	pcHost->MoveToolBar( pcC, 0, 500 );
	EXPECT_EQ( 1, pcHost->GetRowCount() );
	const float vOneRow = pcHost->GetThickness( 800 );
	EXPECT_LT( vOneRow, vTwoRows );
	EXPECT_GT( pcHost->GetThickness( 60 ), vOneRow );

	// Laid out where they were put, in order
	pcHost->SetFrame( Rect( 0, 0, 799, vOneRow - 1.0f ) );
	EXPECT_LT( pcA->GetFrame().right, pcB->GetFrame().left );
	EXPECT_FLOAT_EQ( 500.0f, pcC->GetFrame().left );

	// Hiding one; locking takes the grips away
	pcHost->SetToolBarShown( pcB, false );
	EXPECT_FALSE( pcHost->IsToolBarShown( pcB ) );
	pcHost->SetLocked( true );
	EXPECT_FALSE( pcA->IsMovable() );
	pcHost->SetLocked( false );

	// A new row at the end; the layout callback
	int nChanges = 0;
	pcHost->on_layout_changed( [&]() { ++nChanges; } );
	pcHost->MoveToolBar( pcA, pcHost->GetRowCount() );
	EXPECT_EQ( 2, pcHost->GetRowCount() );
	EXPECT_EQ( 1, pcHost->GetRowOf( pcA ) );
	EXPECT_GT( nChanges, 0 );
	delete pcHost;
}

TEST( ToolBars, LayoutIsSavedAndRestored )
{
	ToolBarHost* pcHost = new ToolBarHost( Rect( 0, 0, 799, 39 ), "host" );
	pcHost->AddToolBar( make_bar( "a", 3 ) );
	pcHost->AddToolBar( make_bar( "b", 2 ) );
	pcHost->AddToolBar( make_bar( "c", 2 ), 1 );
	pcHost->MoveToolBar( pcHost->FindToolBar( "a" ), 1, 300 );
	pcHost->SetToolBarShown( pcHost->FindToolBar( "b" ), false );
	pcHost->FindToolBar( "c" )->SetItemShown( "c 1", false );
	pcHost->SetIconSize( 24 );
	pcHost->SetLabelsShown( false );
	JSON cLayout = pcHost->SaveLayout();

	// A fresh host with the same toolbars, as an app starts
	ToolBarHost* pcAgain = new ToolBarHost( Rect( 0, 0, 799, 39 ), "again" );
	pcAgain->AddToolBar( make_bar( "a", 3 ) );
	pcAgain->AddToolBar( make_bar( "b", 2 ) );
	pcAgain->AddToolBar( make_bar( "c", 2 ) );
	ASSERT_EQ( 0, pcAgain->RestoreLayout( JSON( cLayout ) ) );
	EXPECT_EQ( 2, pcAgain->GetRowCount() );
	EXPECT_EQ( pcHost->GetRowOf( pcHost->FindToolBar( "a" ) ), pcAgain->GetRowOf( pcAgain->FindToolBar( "a" ) ) );
	EXPECT_EQ( pcHost->GetRowOf( pcHost->FindToolBar( "c" ) ), pcAgain->GetRowOf( pcAgain->FindToolBar( "c" ) ) );
	EXPECT_FALSE( pcAgain->IsToolBarShown( pcAgain->FindToolBar( "b" ) ) );
	EXPECT_FALSE( pcAgain->FindToolBar( "c" )->IsItemShown( "c 1" ) );
	EXPECT_TRUE( pcAgain->FindToolBar( "c" )->IsItemShown( "c 0" ) );
	EXPECT_FLOAT_EQ( 24.0f, pcAgain->GetIconSize() );
	EXPECT_FALSE( pcAgain->AreLabelsShown() );
	EXPECT_EQ( ToolBar::BUTTONS_ICON_ONLY, pcAgain->FindToolBar( "a" )->GetButtonStyle() );
	delete pcHost;
	delete pcAgain;
}

TEST( ToolBars, WindowEdges )
{
	Window* pcWindow = new Window( Rect( 40, 40, 639, 439 ), "toolbars_test", "Toolbars", WND_MENUBAR );
	pcWindow->Lock();
	ToolBar* pcMain = pcWindow->GetToolBar();
	pcMain->AddAction( "Open", "document-open", new Message( 1 ) );
	EXPECT_EQ( pcWindow->GetToolBars(), pcMain->GetHost() );
	ToolBar* pcSide = make_bar( "side", 3 );
	pcWindow->GetToolBars()->AddToolBar( pcSide, 1 );
	const float vTop = pcWindow->GetContentView()->GetFrame().top;

	// To the left edge: a column, and the content moves over
	pcWindow->GetToolBars()->RemoveToolBar( pcSide );
	pcWindow->GetToolBars( ALIGN_LEFT )->AddToolBar( pcSide );
	EXPECT_EQ( VERTICAL, pcSide->GetOrientation() );
	EXPECT_EQ( VERTICAL, pcWindow->GetToolBars( ALIGN_LEFT )->GetOrientation() );
	EXPECT_GT( pcWindow->GetContentView()->GetFrame().left, 0.0f );
	EXPECT_LT( pcWindow->GetContentView()->GetFrame().top, vTop );

	// Saved and restored across edges
	JSON cLayout = pcWindow->SaveToolBarLayout();
	pcWindow->GetToolBars( ALIGN_LEFT )->RemoveToolBar( pcSide );
	pcWindow->GetToolBars()->AddToolBar( pcSide, 1 );
	EXPECT_EQ( HORIZONTAL, pcSide->GetOrientation() );
	ASSERT_EQ( 0, pcWindow->RestoreToolBarLayout( cLayout ) );
	EXPECT_EQ( pcWindow->GetToolBars( ALIGN_LEFT ), pcSide->GetHost() );

	// Hidden with the toolbar bit, all edges
	pcWindow->SetBarsVisible( WND_TOOLBAR, false );
	EXPECT_FLOAT_EQ( 0.0f, pcWindow->GetContentView()->GetFrame().left );
	pcWindow->Unlock();
	pcWindow->Terminate();
}
