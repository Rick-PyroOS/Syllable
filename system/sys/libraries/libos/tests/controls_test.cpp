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
#include <gui/timefield.h>
#include <gui/dropdownmenu.h>
#include <gui/button.h>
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

TEST( TabView, LazyTabsAreMadeWhenFirstShown )
{
	TabView cTabs( Rect( 0, 0, 399, 299 ), "tabs" );
	int nMade = 0;
	std::vector<int> cLoaded;
	cTabs.on_tab_loaded( [&]( int n, View* pcView ) { cLoaded.push_back( n ); EXPECT_TRUE( pcView != NULL ); } );
	for( int i = 0; i < 3; ++i )
		cTabs.AppendLazyTab( String().Format( "Tab %d", i ), [&]() { ++nMade; return new View( Rect( 0, 0, 10, 10 ), "page" ); } );

	// Not in a window: nothing is made until a tab is shown
	EXPECT_EQ( 0, nMade );
	EXPECT_FALSE( cTabs.IsTabLoaded( 0 ) );
	EXPECT_TRUE( cTabs.GetTabView( 1 ) == NULL );

	cTabs.SetSelection( 1 );
	EXPECT_EQ( 1, nMade );
	EXPECT_TRUE( cTabs.IsTabLoaded( 1 ) );
	ASSERT_TRUE( cTabs.GetTabView( 1 ) != NULL );
	EXPECT_EQ( &cTabs, cTabs.GetTabView( 1 )->GetParent() );
	EXPECT_GT( cTabs.GetTabView( 1 )->GetFrame().Width(), 300.0f );

	// LoadTab() makes one without showing it, and only once
	View* pcTwo = cTabs.LoadTab( 2 );
	EXPECT_EQ( 2, nMade );
	EXPECT_EQ( pcTwo, cTabs.GetTabView( 2 ) );
	cTabs.SetSelection( 2 );
	cTabs.SetSelection( 1 );
	EXPECT_EQ( 2, nMade );
	ASSERT_EQ( 2u, cLoaded.size() );
	EXPECT_EQ( 1, cLoaded[0] );
	EXPECT_EQ( 2, cLoaded[1] );
	EXPECT_FALSE( cTabs.IsTabLoaded( 0 ) );
}

TEST( TabView, DeletingTheCurrentTabMakesTheNext )
{
	TabView cTabs( Rect( 0, 0, 399, 299 ), "tabs" );
	int nMade = 0;
	cTabs.AppendTab( "One", new View( Rect( 0, 0, 10, 10 ), "one" ) );
	cTabs.AppendLazyTab( "Two", [&]() { ++nMade; return new View( Rect( 0, 0, 10, 10 ), "two" ); } );
	delete cTabs.DeleteTab( 0 );
	EXPECT_EQ( 1, nMade );
	EXPECT_TRUE( cTabs.IsTabLoaded( 0 ) );
}

TEST( TabView, ArrowsScrollTabsThatDontFit )
{
	TabView cWide( Rect( 0, 0, 599, 299 ), "wide" );
	cWide.AppendTab( "One" );
	cWide.AppendTab( "Two" );
	EXPECT_FALSE( cWide.IsTabStripScrollable() );

	TabView cTabs( Rect( 0, 0, 239, 299 ), "tabs" );
	for( int i = 0; i < 8; ++i )
		cTabs.AppendTab( String().Format( "Tab number %d", i ) );
	ASSERT_TRUE( cTabs.IsTabStripScrollable() );
	EXPECT_EQ( 0.0f, cTabs.GetTabStrip()->GetFrame().left );

	cTabs.ScrollTabs( 1 );
	const float vAfterOne = cTabs.GetTabStrip()->GetFrame().left;
	EXPECT_LT( vAfterOne, 0.0f );
	cTabs.ScrollTabs( 1 );
	EXPECT_LT( cTabs.GetTabStrip()->GetFrame().left, vAfterOne );

	// Back to the start, and no further
	for( int i = 0; i < 10; ++i )
		cTabs.ScrollTabs( -1 );
	EXPECT_EQ( 0.0f, cTabs.GetTabStrip()->GetFrame().left );

	// The strip sits between the arrows
	EXPECT_GT( cTabs.GetTabStrip()->GetParent()->GetFrame().left, 20.0f );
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

TEST( TimeField, SetTimeWrapsAndDoesNotNotify )
{
	TimeField cField( Rect( 0, 0, 199, 29 ), "time" );
	int nCalls = 0;
	cField.on_time_changed( [&]( int, int, int ) { ++nCalls; } );
	cField.SetTime( 25, 61, -1 );
	EXPECT_EQ( 1, cField.GetHour() );
	EXPECT_EQ( 1, cField.GetMinute() );
	EXPECT_EQ( 59, cField.GetSecond() );
	EXPECT_EQ( 0, nCalls );
	cField.SetTime( 10, 0, 0, true );
	EXPECT_EQ( 1, nCalls );
}

TEST( TimeField, ArrowsStepTheCurrentSegment )
{
	TimeField cField( Rect( 0, 0, 199, 29 ), "time" );
	int nHour = -1, nMinute = -1;
	cField.on_time_changed( [&]( int h, int m, int ) { nHour = h; nMinute = m; } );
	cField.SetTime( 23, 59 );
	cField.KeyDown( "\x1e", "\x1e", 0 );	// Up: the hour wraps
	EXPECT_EQ( 0, nHour );
	cField.KeyDown( "\x1d", "\x1d", 0 );	// Right: to the minutes
	EXPECT_EQ( TimeField::SEGMENT_MINUTE, cField.GetSegment() );
	cField.KeyDown( "\x1f", "\x1f", 0 );	// Down
	EXPECT_EQ( 58, nMinute );
	EXPECT_EQ( 0, cField.GetHour() );		// Minutes don't carry into hours
}

TEST( TimeField, MinuteStepsLandOnTheStep )
{
	TimeField cField( Rect( 0, 0, 199, 29 ), "time" );
	cField.SetMinuteStep( 15 );
	cField.SetTime( 10, 7 );
	cField.SetSegment( TimeField::SEGMENT_MINUTE );
	cField.Step( 1 );
	EXPECT_EQ( 15, cField.GetMinute() );
	cField.Step( -1 );
	EXPECT_EQ( 0, cField.GetMinute() );
	cField.Step( -1 );
	EXPECT_EQ( 45, cField.GetMinute() );
}

TEST( TimeField, TypingFillsSegmentsInTurn )
{
	TimeField cField( Rect( 0, 0, 199, 29 ), "time" );
	cField.SetShowSeconds( true );
	cField.KeyDown( "0", "0", 0 );
	cField.KeyDown( "9", "9", 0 );	// 09: on to the minutes
	EXPECT_EQ( TimeField::SEGMENT_MINUTE, cField.GetSegment() );
	cField.KeyDown( "7", "7", 0 );	// 7 can't start a two digit minute: on
	EXPECT_EQ( TimeField::SEGMENT_SECOND, cField.GetSegment() );
	cField.KeyDown( "4", "4", 0 );
	cField.KeyDown( "2", "2", 0 );
	EXPECT_EQ( 9, cField.GetHour() );
	EXPECT_EQ( 7, cField.GetMinute() );
	EXPECT_EQ( 42, cField.GetSecond() );
}

TEST( TimeField, TwelveHourClockKeepsAmPm )
{
	TimeField cField( Rect( 0, 0, 199, 29 ), "time" );
	cField.Set24Hour( false );
	cField.SetTime( 15, 0 );			// 3 PM
	cField.KeyDown( "1", "1", 0 );
	cField.KeyDown( "1", "1", 0 );	// 11, still PM
	EXPECT_EQ( 23, cField.GetHour() );
	cField.KeyDown( "a", "a", 0 );	// AM
	EXPECT_EQ( 11, cField.GetHour() );
	EXPECT_TRUE( cField.GetSegmentFrame( TimeField::SEGMENT_AMPM ).IsValid() );
	EXPECT_FALSE( cField.GetSegmentFrame( TimeField::SEGMENT_SECOND ).IsValid() );
	EXPECT_LT( cField.GetSegmentFrame( TimeField::SEGMENT_HOUR ).right, cField.GetSegmentFrame( TimeField::SEGMENT_MINUTE ).left );
}

TEST( DropdownMenu, ItemsKeepIconsAndSubtitles )
{
	DropdownMenu cMenu( Rect( 0, 0, 199, 29 ), "menu" );
	Bitmap* pcIcon = reinterpret_cast<Bitmap*>( 0x1000 );	// Only stored, never drawn here
	cMenu.AppendItem( "Plain" );
	cMenu.AppendItem( "Fancy", pcIcon, "With a subtitle" );
	cMenu.InsertItem( 0, "First" );
	ASSERT_EQ( 3, cMenu.GetItemCount() );
	EXPECT_EQ( String( "Fancy" ), cMenu.GetItem( 2 ) );
	EXPECT_EQ( pcIcon, cMenu.GetItemData( 2 ).pcIcon );
	EXPECT_EQ( String( "With a subtitle" ), cMenu.GetItemData( 2 ).cSubtitle );
	EXPECT_TRUE( cMenu.GetItemData( 1 ).pcIcon == NULL );

	cMenu.DeleteItem( 0 );
	EXPECT_EQ( pcIcon, cMenu.GetItemData( 1 ).pcIcon );
	cMenu.SetItemIcon( 0, pcIcon );
	EXPECT_EQ( pcIcon, cMenu.GetItemData( 0 ).pcIcon );
	cMenu.Clear();
	EXPECT_EQ( 0, cMenu.GetItemCount() );
}

TEST( DropdownMenu, SectionHeadersCannotBeChosen )
{
	DropdownMenu cMenu( Rect( 0, 0, 199, 29 ), "menu" );
	ItemData sSection;
	sSection.eKind = ItemData::SECTION;
	sSection.cTitle = "Fruit";
	cMenu.AppendItem( sSection );
	cMenu.AppendItem( "Apples" );
	cMenu.SetSelection( 0, false );
	EXPECT_EQ( -1, cMenu.GetSelection() );
	cMenu.SetSelection( 1, false );
	EXPECT_EQ( 1, cMenu.GetSelection() );
}

TEST( DropdownMenu, SearchDelayDefaultsToProvider )
{
	DropdownMenu cMenu( Rect( 0, 0, 199, 29 ), "menu" );
	EXPECT_EQ( 0, cMenu.GetSearchDelay() );
	EXPECT_FALSE( cMenu.HasSearchProvider() );
	cMenu.SetSearchProvider( []( const String&, DropdownMenu::SearchReply fnReply ) { fnReply( std::vector<ItemData>() ); } );
	EXPECT_TRUE( cMenu.HasSearchProvider() );
	EXPECT_EQ( 150, cMenu.GetSearchDelay() );
	cMenu.SetSearchDelay( 40 );
	EXPECT_EQ( 40, cMenu.GetSearchDelay() );
}

TEST( Button, FrameStylesSetTheLookState )
{
	typedef graphics::ControlLook L;
	const uint32 nFrameBits = L::STATE_FRAME_RECESSED | L::STATE_FRAME_FLAT | L::STATE_NO_FRAME;
	Button cButton( Rect( 0, 0, 99, 29 ), "button", "Button", NULL );
	EXPECT_EQ( Button::FRAME_ROUNDED, cButton.GetFrameStyle() );
	EXPECT_EQ( 0u, cButton.GetLookState() & nFrameBits );
	cButton.SetFrameStyle( Button::FRAME_RECESSED );
	EXPECT_EQ( uint32( L::STATE_FRAME_RECESSED ), cButton.GetLookState() & nFrameBits );
	cButton.SetFrameStyle( Button::FRAME_FLAT );
	EXPECT_EQ( uint32( L::STATE_FRAME_FLAT ), cButton.GetLookState() & nFrameBits );
	cButton.SetFrameStyle( Button::FRAME_NONE );
	EXPECT_EQ( Button::FRAME_NONE, cButton.GetFrameStyle() );
	EXPECT_EQ( uint32( L::STATE_NO_FRAME ), cButton.GetLookState() & nFrameBits );
	// The style is kept apart from the frame
	cButton.SetStyle( Button::STYLE_ACCENT );
	EXPECT_EQ( Button::FRAME_NONE, cButton.GetFrameStyle() );
	EXPECT_TRUE( cButton.GetLookState() & L::STATE_ACCENT );
}
