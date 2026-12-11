// DayView: overlapping events side by side, times to heights and back, the
// hours' labels, and the handlers a click or a key runs

#include <gtest/gtest.h>

#include <gui/dayview.h>
#include <gui/guidefines.h>

using namespace os;

namespace
{
DayView::Span span( int nId, double vStart, double vEnd )
{
	DayView::Span s = { nId, vStart, vEnd };
	return s;
}

DateTime at( int nHour, int nMinute, int nDay = 15 )
{
	DateTime c( 2026, 12, nDay );
	c.SetTime( nHour, nMinute, 0, 0 );
	return c;
}
}

TEST( DayViewPlace, ApartEventsTakeTheWholeWidth )
{
	std::vector<DayView::Span> cSpans;
	cSpans.push_back( span( 1, 60, 120 ) );
	cSpans.push_back( span( 2, 180, 240 ) );
	// Touching, end to start, isn't overlapping
	cSpans.push_back( span( 3, 240, 300 ) );
	std::vector<DayView::Column> cColumns = DayView::PlaceEvents( cSpans );
	ASSERT_EQ( 3u, cColumns.size() );
	for( int i = 0; i < 3; ++i )
	{
		EXPECT_EQ( i + 1, cColumns[i].nId );
		EXPECT_EQ( 0, cColumns[i].nColumn );
		EXPECT_EQ( 1, cColumns[i].nColumns );
	}
}

TEST( DayViewPlace, OverlappingEventsSitSideBySide )
{
	std::vector<DayView::Span> cSpans;
	cSpans.push_back( span( 1, 600, 690 ) );	// 10:00 - 11:30
	cSpans.push_back( span( 2, 630, 720 ) );	// 10:30 - 12:00
	cSpans.push_back( span( 3, 660, 705 ) );	// 11:00 - 11:45: all three at 11:00
	cSpans.push_back( span( 4, 720, 780 ) );	// 12:00 - 13:00: alone
	std::vector<DayView::Column> cColumns = DayView::PlaceEvents( cSpans );
	ASSERT_EQ( 4u, cColumns.size() );
	EXPECT_EQ( 0, cColumns[0].nColumn );
	EXPECT_EQ( 1, cColumns[1].nColumn );
	EXPECT_EQ( 2, cColumns[2].nColumn );
	for( int i = 0; i < 3; ++i )
		EXPECT_EQ( 3, cColumns[i].nColumns );
	EXPECT_EQ( 0, cColumns[3].nColumn );
	EXPECT_EQ( 1, cColumns[3].nColumns );
}

TEST( DayViewPlace, ColumnsAreReusedInAChain )
{
	// A overlaps B, B overlaps C, A ends before C: C takes A's column, and
	// all three share two columns
	std::vector<DayView::Span> cSpans;
	cSpans.push_back( span( 3, 120, 180 ) );	// C, given first: the order doesn't matter
	cSpans.push_back( span( 1, 0, 90 ) );		// A
	cSpans.push_back( span( 2, 60, 150 ) );	// B
	std::vector<DayView::Column> cColumns = DayView::PlaceEvents( cSpans );
	ASSERT_EQ( 3u, cColumns.size() );
	EXPECT_EQ( 3, cColumns[0].nId );
	EXPECT_EQ( 0, cColumns[0].nColumn );	// C
	EXPECT_EQ( 0, cColumns[1].nColumn );	// A
	EXPECT_EQ( 1, cColumns[2].nColumn );	// B
	for( int i = 0; i < 3; ++i )
		EXPECT_EQ( 2, cColumns[i].nColumns );
}

TEST( DayViewPlace, NoEvents )
{
	EXPECT_TRUE( DayView::PlaceEvents( std::vector<DayView::Span>() ).empty() );
}

TEST( DayViewMaths, TimeToHeightAndBack )
{
	EXPECT_FLOAT_EQ( 0.0f, DayView::MinutesToY( 0, 48.0f ) );
	EXPECT_FLOAT_EQ( 72.0f, DayView::MinutesToY( 90, 48.0f ) );
	EXPECT_FLOAT_EQ( 48.0f * 24.0f, DayView::MinutesToY( 24 * 60, 48.0f ) );

	EXPECT_DOUBLE_EQ( 90.0, DayView::YToMinutes( 72.0f, 48.0f, 0 ) );
	EXPECT_DOUBLE_EQ( 90.0, DayView::YToMinutes( 72.0f, 48.0f, 30 ) );
	// Snapped down to the slot
	EXPECT_DOUBLE_EQ( 60.0, DayView::YToMinutes( 70.0f, 48.0f, 30 ) );
	EXPECT_DOUBLE_EQ( 75.0, DayView::YToMinutes( 70.0f, 48.0f, 15 ) );
	// Kept in the day: the last slot starts a slot before midnight
	EXPECT_DOUBLE_EQ( 0.0, DayView::YToMinutes( -30.0f, 48.0f, 30 ) );
	EXPECT_DOUBLE_EQ( 24 * 60 - 30.0, DayView::YToMinutes( 5000.0f, 48.0f, 30 ) );

	// Round trips at every slot
	for( int nMinutes = 0; nMinutes < 24 * 60; nMinutes += 15 )
		EXPECT_DOUBLE_EQ( nMinutes, DayView::YToMinutes( DayView::MinutesToY( nMinutes, 40.0f ), 40.0f, 15 ) );
}

TEST( DayViewMaths, HourLabels )
{
	EXPECT_EQ( String( "00:00" ), DayView::HourLabel( 0, true ) );
	EXPECT_EQ( String( "09:00" ), DayView::HourLabel( 9, true ) );
	EXPECT_EQ( String( "13:00" ), DayView::HourLabel( 13, true ) );
	EXPECT_EQ( String( "12 AM" ), DayView::HourLabel( 0, false ) );
	EXPECT_EQ( String( "9 AM" ), DayView::HourLabel( 9, false ) );
	EXPECT_EQ( String( "12 PM" ), DayView::HourLabel( 12, false ) );
	EXPECT_EQ( String( "3 PM" ), DayView::HourLabel( 15, false ) );
}

TEST( DayView, EventsAddAndGo )
{
	DayView cDay( Rect( 0, 0, 399, 599 ), "day", at( 0, 0 ) );
	const int nA = cDay.AddEvent( at( 9, 0 ), at( 10, 0 ), "A", graphics::Colour( 0.2, 0.4, 0.9 ) );
	const int nB = cDay.AddEvent( at( 11, 0 ), at( 12, 0 ), "B", graphics::Colour( 0.2, 0.4, 0.9 ) );
	EXPECT_NE( nA, nB );
	EXPECT_EQ( 2, cDay.GetEventCount() );

	String cTitle;
	DateTime cStart, cEnd;
	ASSERT_TRUE( cDay.GetEvent( nB, &cTitle, &cStart, &cEnd ) );
	EXPECT_EQ( String( "B" ), cTitle );
	EXPECT_EQ( 11, cStart.GetHour() );
	EXPECT_EQ( 12, cEnd.GetHour() );

	cDay.SelectEvent( nA );
	EXPECT_EQ( nA, cDay.GetSelectedEvent() );
	EXPECT_TRUE( cDay.RemoveEvent( nA ) );
	EXPECT_EQ( -1, cDay.GetSelectedEvent() );	// Gone with it
	EXPECT_FALSE( cDay.RemoveEvent( nA ) );
	cDay.SelectEvent( 12345 );			// No such event
	EXPECT_EQ( -1, cDay.GetSelectedEvent() );
	cDay.ClearEvents();
	EXPECT_EQ( 0, cDay.GetEventCount() );
}

TEST( DayView, ClicksRunTheHandlers )
{
	// 48 px an hour, the top of the view at 08:00 (as it starts)
	DayView cDay( Rect( 0, 0, 399, 599 ), "day", at( 0, 0 ) );
	cDay.SetHourHeight( 48.0f );
	cDay.ScrollToTime( 8, 15 );	// Shows a quarter of the hour before: 08:00 at the top
	const int nEvent = cDay.AddEvent( at( 9, 0 ), at( 10, 0 ), "Meeting", graphics::Colour( 0.2, 0.4, 0.9 ) );
	// The same time on another day isn't in this one
	cDay.AddEvent( at( 13, 0, 16 ), at( 15, 0, 16 ), "Tomorrow", graphics::Colour( 0.2, 0.4, 0.9 ) );

	std::vector<int> cClicked, cDoubled;
	std::vector<DateTime> cSlots;
	cDay.on_event_clicked( [&]( int n ) { cClicked.push_back( n ); } );
	cDay.on_event_double_clicked( [&]( int n ) { cDoubled.push_back( n ); } );
	HandlerId nSlotId = cDay.on_slot_clicked( [&]( const DateTime& c ) { cSlots.push_back( c ); } );

	// 09:30 is 1.5 hours below the top
	cDay.MouseDown( Point( 200, 72 ), 1 );
	ASSERT_EQ( 1u, cClicked.size() );
	EXPECT_EQ( nEvent, cClicked[0] );
	EXPECT_EQ( nEvent, cDay.GetSelectedEvent() );
	EXPECT_TRUE( cDoubled.empty() );
	// Again at once: a double click (and a click, as the second one is)
	cDay.MouseDown( Point( 200, 72 ), 1 );
	EXPECT_EQ( 2u, cClicked.size() );
	ASSERT_EQ( 1u, cDoubled.size() );
	EXPECT_EQ( nEvent, cDoubled[0] );

	// 14:10, where only tomorrow has something: the slot at 14:00
	cDay.MouseDown( Point( 200, 48.0f * 6.0f + 8.0f ), 1 );
	ASSERT_EQ( 1u, cSlots.size() );
	EXPECT_EQ( 14, cSlots[0].GetHour() );
	EXPECT_EQ( 0, cSlots[0].GetMin() );
	EXPECT_EQ( 15, cSlots[0].GetDay() );
	EXPECT_EQ( -1, cDay.GetSelectedEvent() );

	// Quarter hours
	cDay.SetSlotMinutes( 15 );
	cDay.MouseDown( Point( 200, 48.0f * 6.0f + 20.0f ), 1 );
	ASSERT_EQ( 2u, cSlots.size() );
	EXPECT_EQ( 15, cSlots[1].GetMin() );

	// Disabled, clicks do nothing
	const size_t nClicks = cClicked.size();
	cDay.SetEnabled( false );
	cDay.MouseDown( Point( 200, 72 ), 1 );
	EXPECT_EQ( nClicks, cClicked.size() );
	cDay.SetEnabled( true );

	EXPECT_TRUE( cDay.remove_handler( nSlotId ) );
	cDay.MouseDown( Point( 200, 48.0f * 6.0f + 8.0f ), 1 );
	EXPECT_EQ( 2u, cSlots.size() );
}

TEST( DayView, KeysMoveThroughTheEvents )
{
	DayView cDay( Rect( 0, 0, 399, 599 ), "day", at( 0, 0 ) );
	const int nLate = cDay.AddEvent( at( 15, 0 ), at( 16, 0 ), "Late", graphics::Colour( 0.2, 0.4, 0.9 ) );
	const int nEarly = cDay.AddEvent( at( 9, 0 ), at( 10, 0 ), "Early", graphics::Colour( 0.2, 0.4, 0.9 ) );
	const int nAllDay = cDay.AddAllDayEvent( at( 0, 0 ), "Holiday", graphics::Colour( 0.9, 0.5, 0.2 ) );
	std::vector<int> cDoubled;
	cDay.on_event_double_clicked( [&]( int n ) { cDoubled.push_back( n ); } );

	const char azTab[] = { VK_TAB, 0 };
	const char azEnter[] = { VK_ENTER, 0 };
	const char azEscape[] = { VK_ESCAPE, 0 };
	// All day first, then in time order (not the order they were added)
	cDay.KeyDown( azTab, azTab, 0 );
	EXPECT_EQ( nAllDay, cDay.GetSelectedEvent() );
	cDay.KeyDown( azTab, azTab, 0 );
	EXPECT_EQ( nEarly, cDay.GetSelectedEvent() );
	cDay.KeyDown( azTab, azTab, 0 );
	EXPECT_EQ( nLate, cDay.GetSelectedEvent() );
	cDay.KeyDown( azTab, azTab, QUAL_SHIFT );
	EXPECT_EQ( nEarly, cDay.GetSelectedEvent() );

	// Return opens it, as a double click does
	cDay.KeyDown( azEnter, azEnter, 0 );
	ASSERT_EQ( 1u, cDoubled.size() );
	EXPECT_EQ( nEarly, cDoubled[0] );

	cDay.KeyDown( azEscape, azEscape, 0 );
	EXPECT_EQ( -1, cDay.GetSelectedEvent() );
}
