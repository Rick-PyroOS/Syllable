/*  The tab view, date view, calendar view and scroll bar: their state and
 *  their lambda handlers, without a window.
 *
 *  Views need a Font, and a Font needs an os::Application, so these run
 *  under LibosGuiTests (gui_test_main.cpp), which needs the app server.
 */

#include <gtest/gtest.h>

#include <gui/tabview.h>
#include <gui/stringview.h>
#include <gui/dateview.h>
#include <gui/calendarview.h>
#include <gui/scrollbar.h>
#include <graphics/controllook.h>
#include <util/message.h>

#include <vector>

using namespace os;

TEST( TabView, HeadersCarryTheTitles )
{
	TabView cTabs( Rect( 0, 0, 399, 299 ), "tabs" );
	cTabs.AppendTab( "One" );
	cTabs.AppendTab( "Two" );
	ASSERT_EQ( 2, cTabs.GetTabCount() );
	EXPECT_EQ( String( "Two" ), cTabs.GetTab( 1 )->GetHeader()->GetLabelView()->GetString() );

	cTabs.SetTabTitle( 1, "Second" );
	EXPECT_EQ( String( "Second" ), cTabs.GetTabTitle( 1 ) );
	EXPECT_EQ( String( "Second" ), cTabs.GetTab( 1 )->GetHeader()->GetLabelView()->GetString() );
	EXPECT_TRUE( cTabs.GetTab( 2 ) == NULL );
}

TEST( TabView, HeadersAreInTheStrip )
{
	TabView cTabs( Rect( 0, 0, 399, 299 ), "tabs" );
	cTabs.AppendTab( "One" );
	cTabs.AppendTab( "Two" );
	EXPECT_EQ( cTabs.GetTabStrip(), cTabs.GetTab( 0 )->GetHeader()->GetParent() );
	EXPECT_EQ( cTabs.GetTabStrip(), cTabs.GetTab( 1 )->GetHeader()->GetParent() );
	// Side by side, in order
	EXPECT_LT( cTabs.GetTab( 0 )->GetHeader()->GetFrame().right, cTabs.GetTab( 1 )->GetHeader()->GetFrame().left );
}

TEST( TabView, SelectionHandlerRuns )
{
	TabView cTabs( Rect( 0, 0, 399, 299 ), "tabs" );
	cTabs.AppendTab( "One" );
	cTabs.AppendTab( "Two" );
	cTabs.AppendTab( "Three" );
	std::vector<int> cSeen;
	HandlerId nId = cTabs.on_selection_changed( [&]( int n ) { cSeen.push_back( n ); } );

	cTabs.SetSelection( 2 );
	cTabs.SetSelection( 1, false );		// No notification
	ASSERT_EQ( 1u, cSeen.size() );
	EXPECT_EQ( 2, cSeen[0] );
	EXPECT_EQ( 1u, cTabs.GetSelection() );

	EXPECT_TRUE( cTabs.remove_handler( nId ) );
	cTabs.SetSelection( 0 );
	EXPECT_EQ( 1u, cSeen.size() );
}

TEST( TabView, InsertBeforeTheSelectionKeepsIt )
{
	TabView cTabs( Rect( 0, 0, 399, 299 ), "tabs" );
	cTabs.AppendTab( "One" );
	cTabs.AppendTab( "Two" );
	cTabs.SetSelection( 1, false );
	cTabs.InsertTab( 0, "Zero" );
	EXPECT_EQ( 2u, cTabs.GetSelection() );
	EXPECT_EQ( String( "Two" ), cTabs.GetTabTitle( cTabs.GetSelection() ) );
}

TEST( TabView, DeleteBeforeTheSelectionKeepsIt )
{
	TabView cTabs( Rect( 0, 0, 399, 299 ), "tabs" );
	cTabs.AppendTab( "One" );
	cTabs.AppendTab( "Two" );
	cTabs.AppendTab( "Three" );
	cTabs.SetSelection( 2, false );
	cTabs.DeleteTab( 0 );
	EXPECT_EQ( 2, cTabs.GetTabCount() );
	EXPECT_EQ( String( "Three" ), cTabs.GetTabTitle( cTabs.GetSelection() ) );
}

TEST( TabView, PagesFillTheCard )
{
	TabView cTabs( Rect( 0, 0, 399, 299 ), "tabs" );
	View* pcPage = new View( Rect( 0, 0, 10, 10 ), "page" );
	cTabs.AppendTab( "One", pcPage );
	const Rect cFrame = pcPage->GetFrame();
	EXPECT_GT( cFrame.top, graphics::ControlLook::Get()->GetTabBarHeight( &cTabs ) );
	EXPECT_GT( cFrame.Width(), 300.0f );
	EXPECT_LT( cFrame.right, 399.0f );
}

// DateView's private message codes, in their order
enum { DV_MONTH_NEXT, DV_MONTH_PREV, DV_YEAR_NEXT, DV_YEAR_PREV };

TEST( DateView, StepsRollTheYear )
{
	DateView cView( DateTime( 2026, 12, 7 ) );
	int nYear = 0, nMonth = 0;
	cView.on_changed( [&]( int y, int m ) { nYear = y; nMonth = m; } );

	Message cNext( DV_MONTH_NEXT );
	cView.HandleMessage( &cNext );
	EXPECT_EQ( 2027, nYear );
	EXPECT_EQ( 1, nMonth );
	EXPECT_EQ( 2027, cView.GetYear() );
	EXPECT_EQ( 1, cView.GetMonth() );

	Message cPrev( DV_MONTH_PREV );
	cView.HandleMessage( &cPrev );
	cView.HandleMessage( &cPrev );
	EXPECT_EQ( 2026, cView.GetYear() );
	EXPECT_EQ( 11, cView.GetMonth() );

	Message cYear( DV_YEAR_PREV );
	cView.HandleMessage( &cYear );
	EXPECT_EQ( 2025, cView.GetYear() );
	EXPECT_EQ( 11, cView.GetMonth() );
}

TEST( CalendarView, ClickingADayChoosesIt )
{
	CalendarView cCalendar( Rect( 0, 0, 299, 299 ), "calendar", NULL, DateTime( 2026, 12, 7 ) );
	DateTime cGot;
	int nCalls = 0;
	cCalendar.on_date_invoked( [&]( const DateTime& d ) { cGot = d; ++nCalls; } );

	Message cMsg( M_CALENDAR_DATE_INVOKED );
	cMsg.AddInt32( "day", 15 );
	cCalendar.HandleMessage( &cMsg );

	EXPECT_EQ( 1, nCalls );
	EXPECT_EQ( 15, cGot.GetDay() );
	EXPECT_EQ( 12, cGot.GetMonth() );
	EXPECT_EQ( 2026, cGot.GetYear() );
	EXPECT_EQ( 15, cCalendar.GetDate().GetDay() );
}

TEST( CalendarView, SetDateDoesNotNotify )
{
	CalendarView cCalendar( Rect( 0, 0, 299, 299 ), "calendar", NULL, DateTime( 2026, 12, 7 ) );
	int nCalls = 0;
	cCalendar.on_date_invoked( [&]( const DateTime& ) { ++nCalls; } );
	cCalendar.SetDate( DateTime( 2024, 2, 29 ) );
	EXPECT_EQ( 0, nCalls );
	EXPECT_EQ( 29, cCalendar.GetDate().GetDay() );
	EXPECT_EQ( 2, cCalendar.GetDate().GetMonth() );
}

TEST( ScrollBar, ThicknessComesFromTheLook )
{
	ScrollBar cBar( Rect( 0, 0, 13, 199 ), "bar", NULL, 0, 100, VERTICAL );
	const float vSize = graphics::ControlLook::Get()->GetScrollBarSize( &cBar );
	EXPECT_EQ( vSize, cBar.GetPreferredSize( false ).x );
}
