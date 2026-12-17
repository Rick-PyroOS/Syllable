// TabView: tabs on each side, closing tabs and their hooks, close buttons,
// buttons on tabs and at the end of the strip.  Not in a window, so nothing
// animates: a closed tab's header goes at once.

#include <gtest/gtest.h>
#include <gui/tabview.h>
#include <gui/stringview.h>
#include <graphics/controllook.h>
#include <gui/window.h>
#include <gui/menu.h>
#include <gui/action.h>
#include <atheos/time.h>
#include <vector>

using namespace os;

namespace
{
// A page that says when it is deleted
class Page : public View
{
public:
	Page( bool* pbGone ) : View( Rect( 0, 0, 10, 10 ), "page" ), m_pbGone( pbGone ) {}
	~Page() { *m_pbGone = true; }
	bool* m_pbGone;
};

int children( View* pcView )
{
	int n = 0;
	while( pcView->GetChildAt( n ) != NULL )
		++n;
	return n;
}

Rect header( TabView& cTabs, int i )
{
	return cTabs.GetTab( i )->GetHeader()->GetFrame();
}
}

TEST( TabViewSides, LeftAndRightStackTheTabs )
{
	TabView cTabs( Rect( 0, 0, 499, 299 ), "tabs" );
	View* pcPage = new View( Rect( 0, 0, 10, 10 ), "page" );
	cTabs.AppendTab( "One", pcPage );
	cTabs.AppendTab( "Two" );
	cTabs.AppendTab( "Three" );
	cTabs.SetTabSide( ALIGN_LEFT );
	EXPECT_EQ( ALIGN_LEFT, cTabs.GetTabSide() );
	// One above another, as wide as each other
	EXPECT_LT( header( cTabs, 0 ).bottom, header( cTabs, 1 ).top );
	EXPECT_EQ( header( cTabs, 0 ).left, header( cTabs, 1 ).left );
	EXPECT_EQ( header( cTabs, 0 ).Width(), header( cTabs, 2 ).Width() );
	// The page is to the right of the strip
	const Rect cStrip = cTabs.GetTabStrip()->GetParent()->GetFrame();
	EXPECT_GT( pcPage->GetFrame().left, cStrip.right );
	EXPECT_GT( pcPage->GetFrame().Height(), 250.0f );

	cTabs.SetTabSide( ALIGN_RIGHT );
	EXPECT_LT( pcPage->GetFrame().right, cTabs.GetTabStrip()->GetParent()->GetFrame().left );
}

TEST( TabViewSides, BottomPutsThePageAbove )
{
	TabView cTabs( Rect( 0, 0, 399, 299 ), "tabs" );
	View* pcPage = new View( Rect( 0, 0, 10, 10 ), "page" );
	cTabs.AppendTab( "One", pcPage );
	cTabs.AppendTab( "Two" );
	cTabs.SetTabSide( ALIGN_BOTTOM );
	const float vBar = graphics::ControlLook::Get()->GetTabBarHeight( &cTabs );
	EXPECT_LT( pcPage->GetFrame().top, 10.0f );
	EXPECT_LT( pcPage->GetFrame().bottom, 299.0f - vBar );
	EXPECT_GT( cTabs.GetTabStrip()->GetParent()->GetFrame().top, pcPage->GetFrame().bottom );
	// Side by side still
	EXPECT_LT( header( cTabs, 0 ).right, header( cTabs, 1 ).left );
}

TEST( TabViewClose, HandlersCanKeepATabAndAreToldWhenItGoes )
{
	TabView cTabs( Rect( 0, 0, 399, 299 ), "tabs" );
	bool bGone = false;
	cTabs.AppendTab( "One" );
	cTabs.AppendTab( "Two", new Page( &bGone ) );
	cTabs.AppendTab( "Three" );
	bool bKeep = true;
	std::vector<int> cAsked;
	cTabs.on_tab_close_requested( [&]( int n ) { cAsked.push_back( n ); return !bKeep; } );
	std::vector<int> cClosed;
	View* pcClosedView = NULL;
	cTabs.on_tab_closed( [&]( int n, View* pcView ) { cClosed.push_back( n ); pcClosedView = pcView; } );

	EXPECT_FALSE( cTabs.CloseTab( 1 ) );
	EXPECT_EQ( 3, cTabs.GetTabCount() );
	ASSERT_EQ( 1u, cAsked.size() );
	EXPECT_EQ( 1, cAsked[0] );
	EXPECT_TRUE( cClosed.empty() );

	bKeep = false;
	EXPECT_TRUE( cTabs.CloseTab( 1 ) );
	EXPECT_EQ( 2, cTabs.GetTabCount() );
	EXPECT_EQ( String( "Three" ), cTabs.GetTabTitle( 1 ) );
	ASSERT_EQ( 1u, cClosed.size() );
	EXPECT_EQ( 1, cClosed[0] );
	EXPECT_TRUE( pcClosedView != NULL );
	// No one kept the view: it is deleted
	EXPECT_TRUE( bGone );
	// The header is gone from the strip too
	EXPECT_EQ( 2, children( cTabs.GetTabStrip() ) );
	EXPECT_FALSE( cTabs.CloseTab( 5 ) );
}

TEST( TabViewClose, AHandlerCanKeepTheView )
{
	TabView cTabs( Rect( 0, 0, 399, 299 ), "tabs" );
	bool bGone = false;
	cTabs.AppendTab( "One", new Page( &bGone ) );
	cTabs.AppendTab( "Two" );
	View cElsewhere( Rect( 0, 0, 99, 99 ), "elsewhere" );
	cTabs.on_tab_closed( [&]( int n, View* pcView ) { cElsewhere.AddChild( pcView ); } );
	EXPECT_TRUE( cTabs.CloseTab( 0 ) );
	EXPECT_FALSE( bGone );
	EXPECT_EQ( 1, children( &cElsewhere ) );
	EXPECT_EQ( 0u, cTabs.GetSelection() );
	EXPECT_EQ( String( "Two" ), cTabs.GetTabTitle( 0 ) );
}

TEST( TabViewClose, CloseButtonsFollowTheTabViewUnlessATabSays )
{
	TabView cTabs( Rect( 0, 0, 599, 299 ), "tabs" );
	cTabs.AppendTab( "The first tab" );
	cTabs.AppendTab( "The second tab" );
	const float vPlain = header( cTabs, 0 ).Width();
	EXPECT_FALSE( cTabs.GetTab( 0 )->IsClosable() );

	cTabs.SetTabsClosable( true );
	EXPECT_TRUE( cTabs.GetTab( 0 )->IsClosable() );
	EXPECT_GT( header( cTabs, 0 ).Width(), vPlain + 10.0f );	// Room for the button

	cTabs.GetTab( 1 )->SetClosable( false );
	EXPECT_FALSE( cTabs.GetTab( 1 )->IsClosable() );
	cTabs.GetTab( 1 )->SetClosableDefault();
	EXPECT_TRUE( cTabs.GetTab( 1 )->IsClosable() );

	cTabs.SetTabsClosable( false );
	EXPECT_EQ( vPlain, header( cTabs, 0 ).Width() );
}

TEST( TabViewButtons, ButtonsOnATabWidenItAndGo )
{
	TabView cTabs( Rect( 0, 0, 599, 299 ), "tabs" );
	cTabs.AppendTab( "The first tab" );	// Wider than the narrowest a tab gets
	const float vPlain = header( cTabs, 0 ).Width();
	View* pcButton = cTabs.GetTab( 0 )->AddButton( "", "Pin", []() {} );
	EXPECT_GT( header( cTabs, 0 ).Width(), vPlain + 10.0f );
	EXPECT_EQ( cTabs.GetTab( 0 )->GetHeader(), pcButton->GetParent() );
	cTabs.GetTab( 0 )->SetMenuButton( true );
	const float vBoth = header( cTabs, 0 ).Width();
	cTabs.GetTab( 0 )->RemoveButton( pcButton );
	EXPECT_LT( header( cTabs, 0 ).Width(), vBoth );
	cTabs.GetTab( 0 )->SetMenuButton( false );
	EXPECT_EQ( vPlain, header( cTabs, 0 ).Width() );
}

TEST( TabViewButtons, StripButtonsTakeTheEndOfTheStrip )
{
	TabView cTabs( Rect( 0, 0, 599, 299 ), "tabs" );
	cTabs.AppendTab( "One" );
	const float vRight = cTabs.GetTabStrip()->GetParent()->GetFrame().right;
	cTabs.SetNewTabButton( true );
	cTabs.SetTabListButton( true );
	View* pcMine = cTabs.AddStripButton( "", "Mine", []() {} );
	const float vNow = cTabs.GetTabStrip()->GetParent()->GetFrame().right;
	EXPECT_LT( vNow, vRight - 60.0f );
	// Yours first, at the end of the strip, after the tabs
	EXPECT_GT( pcMine->GetFrame().left, vNow );
	cTabs.RemoveStripButton( pcMine );
	cTabs.SetNewTabButton( false );
	cTabs.SetTabListButton( false );
	EXPECT_EQ( vRight, cTabs.GetTabStrip()->GetParent()->GetFrame().right );
}

// On screen, with motion: a tab closed with its header folding away, a new
// one opening out, then the tabs moved down the side
TEST( TabViewOnScreen, CloseOpenAndMoveToTheSide )
{
	Window* pcWindow = new Window( Rect( 20, 20, 619, 319 ), "tabview_test", "Tabs" );
	TabView* pcTabs = new TabView( Rect( 0, 0, 599, 299 ), "tabs", CF_FOLLOW_ALL );
	pcTabs->AppendTab( "General", new StringView( Rect(), "a", "A" ) );
	pcTabs->AppendTab( "Appearance", new StringView( Rect(), "b", "B" ) );
	pcTabs->AppendTab( "Advanced", new StringView( Rect(), "c", "C" ) );
	pcTabs->GetTab( 0 )->SetIcon( "document-new" );
	pcTabs->GetTab( 1 )->SetIcon( "document-open" );
	pcTabs->GetTab( 2 )->SetIcon( "document-save" );
	pcTabs->GetTab( 0 )->SetClosable( false );
	pcTabs->SetTabsClosable( true );
	pcTabs->SetNewTabButton( true );
	pcTabs->SetTabListButton( true );
	Menu* pcMenu = new Menu( Rect(), "tab_menu", ITEMS_IN_COLUMN );
	pcMenu->AddAction( "Nothing", []( Action& ) {} );
	pcTabs->GetTab( 2 )->SetMenu( pcMenu );
	pcTabs->GetTab( 2 )->SetMenuButton( true );
	pcTabs->GetTab( 1 )->AddButton( "edit-copy", "Copy", []() {} );
	pcWindow->AddChild( pcTabs );
	pcWindow->Show();

	pcWindow->Lock();
	EXPECT_TRUE( pcTabs->CloseTab( 1 ) );
	EXPECT_EQ( 2, pcTabs->GetTabCount() );
	pcWindow->Unlock();
	snooze( 800000 );	// The fold, drawn

	pcWindow->Lock();
	pcTabs->SetSelection( pcTabs->AppendTab( "New tab 1", new StringView( Rect(), "d", "D" ) ) );
	pcWindow->Unlock();
	snooze( 800000 );

	pcWindow->Lock();
	pcTabs->SetTabSide( ALIGN_LEFT );
	pcTabs->Invalidate( true );
	pcTabs->Sync();
	pcWindow->Unlock();
	snooze( 500000 );

	pcWindow->Lock();
	EXPECT_EQ( 3, pcTabs->GetTabCount() );
	EXPECT_GT( pcTabs->GetPreferredSize( false ).x, 100.0f );
	EXPECT_LT( header( *pcTabs, 0 ).bottom, header( *pcTabs, 1 ).top );
	EXPECT_EQ( 3, children( pcTabs->GetTabStrip() ) );
	pcWindow->Unlock();
	pcWindow->Terminate();
}
