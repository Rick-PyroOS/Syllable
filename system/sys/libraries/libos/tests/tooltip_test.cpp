// Tooltips: where a tip goes (ToolTip::Place(), no window needed), and the
// shared tip window and View's tooltip settings

#include <gtest/gtest.h>

#include <gui/view.h>
#include <gui/window.h>
#include <gui/tooltip.h>

using namespace os;

namespace
{
const Rect SCREEN( 0, 0, 1023, 767 );
const Point SIZE( 100, 30 );		// The tip
const float MARGIN = 12.0f;		// The arrow's margin

ToolTip::Placement place( const Rect& cAnchor, tooltip_placement eWanted, tooltip_style eStyle = TIP_STYLE_PLAIN,
			  const Point& cPointer = Point( 0, 0 ) )
{
	return ToolTip::Place( cAnchor, cPointer, SIZE, eWanted, eStyle, SCREEN, 4.0f, MARGIN );
}
}

TEST( ToolTipPlace, EachSideCentredOnTheView )
{
	const Rect cView( 400, 300, 459, 323 );	// 60 x 24, centre (430, 312)
	ToolTip::Placement s = place( cView, TIP_ABOVE );
	EXPECT_EQ( TIP_ABOVE, s.eSide );
	EXPECT_FLOAT_EQ( 380, s.cFrame.left );	// 430 - 50
	EXPECT_FLOAT_EQ( 300 - 4 - 30, s.cFrame.top );
	EXPECT_FLOAT_EQ( 100, s.cFrame.Width() + 1 );
	EXPECT_FLOAT_EQ( 30, s.cFrame.Height() + 1 );

	s = place( cView, TIP_BELOW );
	EXPECT_EQ( TIP_BELOW, s.eSide );
	EXPECT_FLOAT_EQ( 380, s.cFrame.left );
	EXPECT_FLOAT_EQ( 324 + 4, s.cFrame.top );

	s = place( cView, TIP_LEFT );
	EXPECT_EQ( TIP_LEFT, s.eSide );
	EXPECT_FLOAT_EQ( 400 - 4 - 100, s.cFrame.left );
	EXPECT_FLOAT_EQ( 297, s.cFrame.top );	// 312 - 15

	s = place( cView, TIP_RIGHT );
	EXPECT_EQ( TIP_RIGHT, s.eSide );
	EXPECT_FLOAT_EQ( 460 + 4, s.cFrame.left );
	EXPECT_FLOAT_EQ( 297, s.cFrame.top );
}

TEST( ToolTipPlace, FlipsWhereTheScreenHasNoRoom )
{
	// At the top of the screen: above goes below
	ToolTip::Placement s = place( Rect( 400, 2, 459, 25 ), TIP_ABOVE );
	EXPECT_EQ( TIP_BELOW, s.eSide );
	EXPECT_FLOAT_EQ( 30, s.cFrame.top );
	// At the bottom: below goes above
	s = place( Rect( 400, 740, 459, 763 ), TIP_BELOW );
	EXPECT_EQ( TIP_ABOVE, s.eSide );
	EXPECT_FLOAT_EQ( 740 - 4 - 30, s.cFrame.top );
	// At the left edge: left goes right
	s = place( Rect( 10, 300, 69, 323 ), TIP_LEFT );
	EXPECT_EQ( TIP_RIGHT, s.eSide );
	EXPECT_FLOAT_EQ( 74, s.cFrame.left );
	// At the right edge: right goes left
	s = place( Rect( 960, 300, 1019, 323 ), TIP_RIGHT );
	EXPECT_EQ( TIP_LEFT, s.eSide );
	EXPECT_FLOAT_EQ( 960 - 4 - 100, s.cFrame.left );
}

TEST( ToolTipPlace, StaysWhereThereIsRoom )
{
	// Room above, even near the left edge: no flip, only moved in
	ToolTip::Placement s = place( Rect( 0, 300, 19, 323 ), TIP_ABOVE );
	EXPECT_EQ( TIP_ABOVE, s.eSide );
	EXPECT_FLOAT_EQ( 0, s.cFrame.left );	// Clamped from -40
}

TEST( ToolTipPlace, ClampedInsideTheScreen )
{
	// Below a view in the bottom right corner: flipped above, and moved left
	ToolTip::Placement s = place( Rect( 1000, 740, 1023, 763 ), TIP_BELOW );
	EXPECT_EQ( TIP_ABOVE, s.eSide );
	EXPECT_FLOAT_EQ( 1023 - 99, s.cFrame.left );
	EXPECT_LE( s.cFrame.right, SCREEN.right );
	// A view as tall as the screen: no room on either side across; inside anyway
	s = place( Rect( 500, 0, 520, 767 ), TIP_ABOVE );
	EXPECT_GE( s.cFrame.top, SCREEN.top );
	EXPECT_LE( s.cFrame.bottom, SCREEN.bottom );
}

TEST( ToolTipPlace, AtThePointer )
{
	// Plain: from the pointer rightwards, below its image
	ToolTip::Placement s = place( Rect(), TIP_AT_POINTER, TIP_STYLE_PLAIN, Point( 300, 200 ) );
	EXPECT_EQ( TIP_BELOW, s.eSide );
	EXPECT_FLOAT_EQ( 300, s.cFrame.left );
	EXPECT_FLOAT_EQ( 200 + ToolTip::POINTER_HEIGHT, s.cFrame.top );
	// Arrow: centred on the pointer, the arrow at it
	s = place( Rect(), TIP_AT_POINTER, TIP_STYLE_ARROW, Point( 300, 200 ) );
	EXPECT_FLOAT_EQ( 250, s.cFrame.left );
	EXPECT_FLOAT_EQ( 50, s.vArrowPos );
	// At the bottom of the screen: above the pointer
	s = place( Rect(), TIP_AT_POINTER, TIP_STYLE_PLAIN, Point( 300, 760 ) );
	EXPECT_EQ( TIP_ABOVE, s.eSide );
	EXPECT_FLOAT_EQ( 760 - 4 - 30, s.cFrame.top );
}

TEST( ToolTipPlace, ArrowPointsAtTheViewClearOfTheCorners )
{
	// Centred: the arrow in the middle
	ToolTip::Placement s = place( Rect( 400, 300, 459, 323 ), TIP_BELOW, TIP_STYLE_ARROW );
	EXPECT_FLOAT_EQ( 50, s.vArrowPos );
	// Moved in from the left edge: the arrow still at the view's centre (10)
	// but kept MARGIN from the end
	s = place( Rect( 0, 300, 19, 323 ), TIP_BELOW, TIP_STYLE_ARROW );
	EXPECT_FLOAT_EQ( 0, s.cFrame.left );
	EXPECT_FLOAT_EQ( MARGIN, s.vArrowPos );
	// A small view at the right edge: arrow far right, kept from the end
	s = place( Rect( 1004, 300, 1023, 323 ), TIP_BELOW, TIP_STYLE_ARROW );
	EXPECT_FLOAT_EQ( 924, s.cFrame.left );
	EXPECT_FLOAT_EQ( 100 - MARGIN, s.vArrowPos );
	// Left or right of the view: along the side, at its middle
	s = place( Rect( 400, 300, 459, 323 ), TIP_RIGHT, TIP_STYLE_ARROW );
	EXPECT_FLOAT_EQ( 15, s.vArrowPos );
}

TEST( ToolTipView, SettingsAndText )
{
	View cView( Rect( 0, 0, 9, 9 ), "v" );
	EXPECT_EQ( TIP_AT_POINTER, cView.GetToolTipPlacement() );
	EXPECT_EQ( TIP_STYLE_PLAIN, cView.GetToolTipStyle() );
	cView.SetToolTip( "first" );
	cView.SetToolTip( "second", TIP_ABOVE );	// Replaces it (no window per tip)
	EXPECT_EQ( String( "second" ), cView.GetToolTip() );
	EXPECT_EQ( TIP_ABOVE, cView.GetToolTipPlacement() );
	cView.SetToolTipStyle( TIP_STYLE_ARROW );
	EXPECT_EQ( TIP_STYLE_ARROW, cView.GetToolTipStyle() );
	cView.SetToolTip( []() { return ( View* )NULL; }, TIP_RIGHT );
	EXPECT_EQ( String(), cView.GetToolTip() );
	EXPECT_EQ( TIP_RIGHT, cView.GetToolTipPlacement() );
}

TEST( ToolTipWindow, OneSharedWindowShowsAndHides )
{
	View cA( Rect( 0, 0, 9, 9 ), "a" ), cB( Rect( 0, 0, 9, 9 ), "b" );
	int nMade = 0;
	ToolTipFactory fn = [&nMade]() { ++nMade; return ( View* )new ToolTipView( Rect(), "t", "Tip" ); };
	ToolTip::Show( &cA, fn, TIP_BELOW, TIP_STYLE_ARROW, Rect( 100, 100, 159, 123 ), Point( 0, 0 ) );
	Window* pcWnd = ToolTip::GetWindow();
	ASSERT_TRUE( pcWnd != NULL );
	EXPECT_TRUE( ToolTip::IsShown( &cA ) );
	EXPECT_FALSE( ToolTip::IsShown( &cB ) );
	// B's tip replaces A's, in the same window
	ToolTip::Show( &cB, fn, TIP_ABOVE, TIP_STYLE_PLAIN, Rect( 300, 300, 359, 323 ), Point( 0, 0 ) );
	EXPECT_EQ( pcWnd, ToolTip::GetWindow() );
	EXPECT_TRUE( ToolTip::IsShown( &cB ) );
	EXPECT_EQ( 2, nMade );
	// Hiding A's does nothing now; B's hides it
	ToolTip::Hide( &cA );
	EXPECT_TRUE( ToolTip::IsShown( &cB ) );
	ToolTip::Hide( &cB );
	EXPECT_FALSE( ToolTip::IsShown() );
	// A factory with nothing to show shows nothing
	ToolTip::Show( &cA, []() { return ( View* )NULL; }, TIP_BELOW, TIP_STYLE_PLAIN, Rect( 0, 0, 9, 9 ), Point( 0, 0 ) );
	EXPECT_FALSE( ToolTip::IsShown() );
}
