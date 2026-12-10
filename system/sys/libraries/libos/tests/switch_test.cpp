/*  os::Switch: clicks, keys and drags that flip it, the handlers, the
 *  disabled state, the thumb's slide, its sizes and the label's side.
 */

#include <gtest/gtest.h>

#include <gui/switch.h>
#include <graphics/controllook.h>

#include <vector>

using namespace os;

namespace
{
	Point centre( const Rect& r )
	{
		return Point( floor( ( r.left + r.right ) / 2.0f ), floor( ( r.top + r.bottom ) / 2.0f ) );
	}

	void click( Switch& s, const Point& p )
	{
		s.MouseMove( p, MOUSE_ENTERED, 0, NULL );
		s.MouseDown( p, 1 );
		s.MouseUp( p, 1, NULL );
	}

	void drag( Switch& s, float vFrom, float vTo, float y )
	{
		s.MouseMove( Point( vFrom, y ), MOUSE_ENTERED, 0, NULL );
		s.MouseDown( Point( vFrom, y ), 1 );
		for( float x = vFrom; vFrom < vTo ? x <= vTo : x >= vTo; x += vFrom < vTo ? 2.0f : -2.0f )
			s.MouseMove( Point( x, y ), MOUSE_INSIDE, 1, NULL );
		s.MouseUp( Point( vTo, y ), 1, NULL );
	}
}

TEST( SwitchTest, ClickFlipsAndCallsTheHandlers )
{
	Switch s( Rect( 0, 0, 199, 29 ), "s", "Wi-Fi" );
	std::vector<bool> cToggles;
	int nClicks = 0;
	s.on_toggled( [&]( bool b ) { cToggles.push_back( b ); } );
	const HandlerId nClick = s.on_click( [&]() { ++nClicks; } );
	EXPECT_FALSE( s.GetValue().AsBool() );
	EXPECT_FLOAT_EQ( 0.0f, s.GetThumbPosition() );

	click( s, centre( s.GetTrackRect() ) );
	EXPECT_TRUE( s.GetValue().AsBool() );
	EXPECT_FLOAT_EQ( 1.0f, s.GetThumbPosition() );	// No window: no slide
	click( s, Point( 150, 15 ) );						// On the label too
	EXPECT_FALSE( s.GetValue().AsBool() );
	EXPECT_EQ( ( std::vector<bool>{ true, false } ), cToggles );
	EXPECT_EQ( 2, nClicks );

	// SetValue() calls no handler
	s.SetValue( true );
	EXPECT_EQ( 2u, cToggles.size() );
	EXPECT_TRUE( s.GetLookState() & graphics::ControlLook::STATE_CHECKED );

	EXPECT_TRUE( s.remove_handler( nClick ) );
	click( s, Point( 150, 15 ) );
	EXPECT_EQ( 2, nClicks );
	EXPECT_EQ( 3u, cToggles.size() );
}

TEST( SwitchTest, SpaceAndReturnFlip )
{
	Switch s( Rect( 0, 0, 199, 29 ), "s", "Bluetooth" );
	int nClicks = 0;
	s.on_click( [&]() { ++nClicks; } );
	s.KeyDown( " ", " ", 0 );
	EXPECT_TRUE( s.GetLookState() & graphics::ControlLook::STATE_ACTIVE );
	EXPECT_FALSE( s.GetValue().AsBool() );	// On the key's release
	s.KeyUp( " ", " ", 0 );
	EXPECT_TRUE( s.GetValue().AsBool() );
	const char zEnter[2] = { VK_ENTER, 0 };
	s.KeyDown( zEnter, zEnter, 0 );
	s.KeyUp( zEnter, zEnter, 0 );
	EXPECT_FALSE( s.GetValue().AsBool() );
	EXPECT_EQ( 2, nClicks );
	s.KeyDown( "a", "a", 0 );
	s.KeyUp( "a", "a", 0 );
	EXPECT_FALSE( s.GetValue().AsBool() );
}

TEST( SwitchTest, DragPastTheMiddleFlips )
{
	Switch s( Rect( 0, 0, 199, 29 ), "s", "Dark mode" );
	std::vector<bool> cToggles;
	int nClicks = 0;
	s.on_toggled( [&]( bool b ) { cToggles.push_back( b ); } );
	s.on_click( [&]() { ++nClicks; } );
	const Rect t = s.GetTrackRect();
	const float y = centre( t ).y;
	const float vRun = t.Width() + 1.0f - ( t.Height() + 1.0f );

	// Not far enough: back where it was
	drag( s, t.left + 8, t.left + 8 + vRun * 0.3f, y );
	EXPECT_FALSE( s.GetValue().AsBool() );
	EXPECT_TRUE( cToggles.empty() );
	EXPECT_FLOAT_EQ( 0.0f, s.GetThumbPosition() );

	// Past the middle: on, without a click
	drag( s, t.left + 8, t.left + 8 + vRun * 0.7f, y );
	EXPECT_TRUE( s.GetValue().AsBool() );
	EXPECT_EQ( ( std::vector<bool>{ true } ), cToggles );
	EXPECT_EQ( 0, nClicks );
	EXPECT_FLOAT_EQ( 1.0f, s.GetThumbPosition() );

	// And back off
	drag( s, t.right - 8, t.right - 8 - vRun * 0.8f, y );
	EXPECT_FALSE( s.GetValue().AsBool() );
	EXPECT_EQ( 2u, cToggles.size() );
}

TEST( SwitchTest, ThumbFollowsADrag )
{
	Switch s( Rect( 0, 0, 199, 29 ), "s", "" );
	const Rect t = s.GetTrackRect();
	const float y = centre( t ).y;
	const float vRun = t.Width() + 1.0f - ( t.Height() + 1.0f );
	s.MouseMove( Point( t.left + 6, y ), MOUSE_ENTERED, 0, NULL );
	s.MouseDown( Point( t.left + 6, y ), 1 );
	s.MouseMove( Point( t.left + 6 + vRun / 4.0f, y ), MOUSE_INSIDE, 1, NULL );
	EXPECT_NEAR( 0.25f, s.GetThumbPosition(), 0.01f );
	s.MouseMove( Point( t.left + 6 + vRun * 2.0f, y ), MOUSE_INSIDE, 1, NULL );
	EXPECT_FLOAT_EQ( 1.0f, s.GetThumbPosition() );	// Kept on the track
	s.MouseUp( Point( t.left + 6 + vRun * 2.0f, y ), 1, NULL );
	EXPECT_TRUE( s.GetValue().AsBool() );
}

TEST( SwitchTest, NoWindowNoSlide )
{
	Switch s( Rect( 0, 0, 199, 29 ), "s", "" );
	s.SetValue( true );
	EXPECT_FLOAT_EQ( 1.0f, s.GetThumbPosition() );	// No window: at once
	s.SetValue( false );
	EXPECT_FLOAT_EQ( 0.0f, s.GetThumbPosition() );
	s.SetValue( true, false );
	EXPECT_FLOAT_EQ( 1.0f, s.GetThumbPosition() );
}

TEST( SwitchTest, DisabledIgnoresInput )
{
	Switch s( Rect( 0, 0, 199, 29 ), "s", "Airplane mode" );
	s.SetEnable( false );
	EXPECT_EQ( ( uint32 )graphics::ControlLook::STATE_DISABLED, s.GetLookState() );
	click( s, centre( s.GetTrackRect() ) );
	s.KeyDown( " ", " ", 0 );
	s.KeyUp( " ", " ", 0 );
	drag( s, 10, 60, 15 );
	EXPECT_FALSE( s.GetValue().AsBool() );
	s.SetValue( true );	// The program still can
	EXPECT_TRUE( s.GetValue().AsBool() );
	EXPECT_TRUE( s.GetLookState() & graphics::ControlLook::STATE_DISABLED );
}

TEST( SwitchTest, SizesAndLabelSide )
{
	Switch s( Rect( 0, 0, 199, 29 ), "s", "Label" );
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	const Point cRegular = pcLook->GetSwitchSize( &s, false );
	const Point cSmall = pcLook->GetSwitchSize( &s, true );
	EXPECT_GT( cRegular.x, cSmall.x );
	EXPECT_GT( cRegular.y, cSmall.y );
	EXPECT_FLOAT_EQ( cRegular.x - 1, s.GetTrackRect().Width() );
	const Point cPrefRegular = s.GetPreferredSize( false );
	s.SetSize( Switch::SIZE_SMALL );
	EXPECT_EQ( Switch::SIZE_SMALL, s.GetSize() );
	EXPECT_FLOAT_EQ( cSmall.x - 1, s.GetTrackRect().Width() );
	EXPECT_FLOAT_EQ( cSmall.y - 1, s.GetTrackRect().Height() );
	EXPECT_LT( s.GetPreferredSize( false ).x, cPrefRegular.x );

	// The label on the right puts the track at the left, and the other way
	EXPECT_LT( s.GetTrackRect().left, 10.0f );
	s.SetLabelPosition( Switch::LABEL_LEFT );
	EXPECT_GT( s.GetTrackRect().right, 190.0f );
	// Centred top to bottom
	const Rect t = s.GetTrackRect();
	EXPECT_NEAR( 14.5f, ( t.top + t.bottom ) / 2.0f, 1.0f );
	// A click on the label still flips it
	click( s, Point( 20, 15 ) );
	EXPECT_TRUE( s.GetValue().AsBool() );
}
