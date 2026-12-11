/*  os::animate: the easing curves, values over time on a simulated clock,
 *  delays, repeats and yoyo, sequences and parallels, cancel, finish and
 *  pause, views that go away, the presets, and the motion setting (off:
 *  end values at once, with no tick; reduced: fades only).
 */

#include <gtest/gtest.h>

#include <gui/animate.h>
#include <gui/view.h>
#include <gui/switch.h>
#include <gui/toast.h>
#include <gui/osd.h>
#include <graphics/colour.h>

#include <vector>

using namespace os;

namespace
{
	const bigtime_t MS = 1000;

	// Every test starts with everything moving, and leaves it so
	class AnimateTest : public ::testing::Test
	{
	protected:
		void SetUp() { set_motion( motion::full ); }
		void TearDown() { set_motion( motion::full ); }
	};

	typedef AnimateTest MotionTest;
}

TEST_F( AnimateTest, EasingEndpoints )
{
	for( int e = 0; e < ease::count; ++e )
	{
		EXPECT_FLOAT_EQ( 0.0f, ease::apply( ease::type( e ), 0.0f ) ) << e;
		EXPECT_FLOAT_EQ( 1.0f, ease::apply( ease::type( e ), 1.0f ) ) << e;
	}
	EXPECT_FLOAT_EQ( 0.5f, ease::apply( ease::linear, 0.5f ) );
	EXPECT_FLOAT_EQ( 0.25f, ease::apply( ease::in_quad, 0.5f ) );
	EXPECT_FLOAT_EQ( 0.875f, ease::apply( ease::out_cubic, 0.5f ) );
	EXPECT_NEAR( 0.5f, ease::apply( ease::in_out_sine, 0.5f ), 1e-5f );
	EXPECT_LT( ease::apply( ease::in_back, 0.2f ), 0.0f );		// Back: a little behind first
	EXPECT_GT( ease::apply( ease::out_back, 0.6f ), 1.0f );		// and past at the end
	EXPECT_FLOAT_EQ( 0.0f, ease::apply( ease::step, 0.99f ) );
}

TEST_F( AnimateTest, ValueOverTime )
{
	Animator cClock;
	float v = -1.0f;
	int nDone = 0;
	Animation a = animate( 0.0f, 100.0f, [&]( float x ) { v = x; } ).on( &cClock ).over( 100 ).ease( ease::linear ).then( [&] { ++nDone; } );
	EXPECT_TRUE( a.is_running() );
	EXPECT_EQ( 100, a.get_duration() );
	EXPECT_FLOAT_EQ( -1.0f, v );		// Nothing before the first tick
	cClock.Advance( 1000 * MS );		// Its time starts here
	EXPECT_FLOAT_EQ( 0.0f, v );
	cClock.Advance( 1050 * MS );
	EXPECT_NEAR( 50.0f, v, 0.01f );
	EXPECT_EQ( 0, nDone );
	cClock.Advance( 1200 * MS );		// Past the end: the end, once
	EXPECT_FLOAT_EQ( 100.0f, v );
	EXPECT_EQ( 1, nDone );
	EXPECT_FALSE( a.is_running() );
	EXPECT_EQ( 0, cClock.GetCount() );
	EXPECT_FALSE( cClock.IsBusy() );
	cClock.Advance( 1300 * MS );
	EXPECT_EQ( 1, nDone );
}

TEST_F( AnimateTest, ValueTypes )
{
	Animator cClock;
	Point p;
	Rect r;
	graphics::Colour c;
	double d = 0.0;
	animate( Point( 0, 0 ), Point( 10, 20 ), [&]( const Point& x ) { p = x; } ).on( &cClock ).over( 100 ).ease( ease::linear );
	animate( Rect( 0, 0, 10, 10 ), Rect( 10, 20, 30, 40 ), [&]( const Rect& x ) { r = x; } ).on( &cClock ).over( 100 ).ease( ease::linear );
	animate( graphics::Colour( 0, 0, 0, 1 ), graphics::Colour( 1, 0.5, 0, 0 ), [&]( const graphics::Colour& x ) { c = x; } ).on( &cClock ).over( 100 ).ease( ease::linear );
	animate( 0.0, 1.0, [&]( double x ) { d = x; } ).on( &cClock ).over( 100 ).ease( ease::linear );
	cClock.Advance( 0 );
	cClock.Advance( 50 * MS );
	EXPECT_NEAR( 5.0f, p.x, 0.01f );
	EXPECT_NEAR( 10.0f, p.y, 0.01f );
	EXPECT_NEAR( 5.0f, r.left, 0.01f );
	EXPECT_NEAR( 25.0f, r.bottom, 0.01f );
	EXPECT_NEAR( 0.5, c.m_nRed, 0.001 );
	EXPECT_NEAR( 0.25, c.m_nGreen, 0.001 );
	EXPECT_NEAR( 0.5, c.m_nAlpha, 0.001 );
	EXPECT_NEAR( 0.5, d, 0.001 );
	cClock.Advance( 100 * MS );
	EXPECT_FLOAT_EQ( 20.0f, p.y );
	EXPECT_FLOAT_EQ( 40.0f, r.bottom );
	EXPECT_DOUBLE_EQ( 0.0, c.m_nAlpha );
}

TEST_F( AnimateTest, Delay )
{
	Animator cClock;
	float v = -1.0f;
	Animation a = animate( 0.0f, 1.0f, [&]( float x ) { v = x; } ).on( &cClock ).over( 100 ).ease( ease::linear ).delay( 50 );
	EXPECT_EQ( 150, a.get_duration() );
	cClock.Advance( 0 );
	cClock.Advance( 40 * MS );
	EXPECT_FLOAT_EQ( -1.0f, v );		// Still waiting
	cClock.Advance( 100 * MS );
	EXPECT_NEAR( 0.5f, v, 0.001f );
	cClock.Advance( 150 * MS );
	EXPECT_FLOAT_EQ( 1.0f, v );
}

TEST_F( AnimateTest, RepeatAndYoyo )
{
	Animator cClock;
	float v = -1.0f;
	Animation a = animate( 0.0f, 1.0f, [&]( float x ) { v = x; } ).on( &cClock ).over( 100 ).ease( ease::linear ).repeat( 3 ).yoyo();
	EXPECT_EQ( 300, a.get_duration() );
	cClock.Advance( 0 );
	cClock.Advance( 50 * MS );
	EXPECT_NEAR( 0.5f, v, 0.001f );
	cClock.Advance( 125 * MS );		// The second run goes back
	EXPECT_NEAR( 0.75f, v, 0.001f );
	cClock.Advance( 250 * MS );		// The third forward again
	EXPECT_NEAR( 0.5f, v, 0.001f );
	cClock.Advance( 400 * MS );
	EXPECT_FLOAT_EQ( 1.0f, v );		// Three runs: it ends at the end
	EXPECT_FALSE( a.is_running() );

	// An even number there and back ends where it began
	float w = -1.0f;
	animate( 0.0f, 1.0f, [&]( float x ) { w = x; } ).on( &cClock ).over( 100 ).repeat( 2 ).yoyo();
	cClock.Advance( 500 * MS );
	cClock.Advance( 800 * MS );
	EXPECT_FLOAT_EQ( 0.0f, w );

	// Without yoyo each run starts again
	float u = -1.0f;
	Animation b = animate( 0.0f, 1.0f, [&]( float x ) { u = x; } ).on( &cClock ).over( 100 ).ease( ease::linear ).repeat( Animation::FOREVER );
	EXPECT_EQ( -1, b.get_duration() );
	cClock.Advance( 1000 * MS );
	cClock.Advance( 1530 * MS );
	EXPECT_NEAR( 0.3f, u, 0.001f );
	EXPECT_TRUE( b.is_running() );
	b.cancel();
	EXPECT_FALSE( cClock.IsBusy() );
}

TEST_F( AnimateTest, SequenceTiming )
{
	Animator cClock;
	float a = -1.0f, b = -1.0f;
	std::vector<char> cOrder;
	Animation s = sequence( {
		animate( 0.0f, 1.0f, [&]( float x ) { a = x; } ).on( &cClock ).over( 100 ).ease( ease::linear ).then( [&] { cOrder.push_back( 'a' ); } ),
		animate( 0.0f, 1.0f, [&]( float x ) { b = x; } ).on( &cClock ).over( 50 ).ease( ease::linear ).then( [&] { cOrder.push_back( 'b' ); } )
	} ).then( [&] { cOrder.push_back( 's' ); } );
	EXPECT_EQ( 150, s.get_duration() );
	EXPECT_EQ( 1, cClock.GetCount() );	// The parts run as the sequence
	cClock.Advance( 0 );
	cClock.Advance( 60 * MS );
	EXPECT_NEAR( 0.6f, a, 0.001f );
	EXPECT_FLOAT_EQ( -1.0f, b );		// Not its turn
	cClock.Advance( 120 * MS );
	EXPECT_FLOAT_EQ( 1.0f, a );
	EXPECT_NEAR( 0.4f, b, 0.001f );
	cClock.Advance( 160 * MS );
	EXPECT_FLOAT_EQ( 1.0f, b );
	ASSERT_EQ( 3u, cOrder.size() );
	EXPECT_EQ( 'a', cOrder[0] );
	EXPECT_EQ( 'b', cOrder[1] );
	EXPECT_EQ( 's', cOrder[2] );
}

TEST_F( AnimateTest, ParallelTiming )
{
	Animator cClock;
	float a = -1.0f, b = -1.0f;
	int nDone = 0;
	Animation p = parallel( {
		animate( 0.0f, 1.0f, [&]( float x ) { a = x; } ).on( &cClock ).over( 100 ).ease( ease::linear ),
		animate( 0.0f, 1.0f, [&]( float x ) { b = x; } ).on( &cClock ).over( 40 ).ease( ease::linear ).delay( 20 )
	} ).then( [&] { ++nDone; } );
	EXPECT_EQ( 100, p.get_duration() );
	cClock.Advance( 0 );
	cClock.Advance( 40 * MS );
	EXPECT_NEAR( 0.4f, a, 0.001f );
	EXPECT_NEAR( 0.5f, b, 0.001f );
	cClock.Advance( 70 * MS );
	EXPECT_FLOAT_EQ( 1.0f, b );		// The shorter is done
	EXPECT_EQ( 0, nDone );
	cClock.Advance( 100 * MS );
	EXPECT_FLOAT_EQ( 1.0f, a );
	EXPECT_EQ( 1, nDone );				// With the longest
}

TEST_F( AnimateTest, CancelFinishPause )
{
	Animator cClock;
	float v = -1.0f;
	int nDone = 0;
	Animation a = animate( 0.0f, 1.0f, [&]( float x ) { v = x; } ).on( &cClock ).over( 100 ).ease( ease::linear ).then( [&] { ++nDone; } );
	cClock.Advance( 0 );
	cClock.Advance( 30 * MS );
	a.cancel();
	cClock.Advance( 200 * MS );
	EXPECT_NEAR( 0.3f, v, 0.001f );		// Left where it was
	EXPECT_EQ( 0, nDone );
	EXPECT_FALSE( a.is_running() );

	Animation b = animate( 0.0f, 1.0f, [&]( float x ) { v = x; } ).on( &cClock ).over( 100 ).then( [&] { ++nDone; } );
	b.finish();
	EXPECT_FLOAT_EQ( 1.0f, v );			// Its end at once
	EXPECT_EQ( 1, nDone );

	Animation c = animate( 0.0f, 1.0f, [&]( float x ) { v = x; } ).on( &cClock ).over( 100 ).ease( ease::linear );
	cClock.Advance( 300 * MS );
	cClock.Advance( 320 * MS );
	c.pause();
	EXPECT_TRUE( c.is_paused() );
	cClock.Advance( 900 * MS );
	EXPECT_NEAR( 0.2f, v, 0.001f );		// Paused
	c.resume();
	cClock.Advance( 950 * MS );
	EXPECT_NEAR( 0.7f, v, 0.001f );		// The pause didn't count
}

TEST_F( AnimateTest, CancelledWhenTheViewGoes )
{
	Animator cClock;
	float v = -1.0f;
	View* pcView = new View( Rect( 0, 0, 50, 50 ), "v" );
	Animation a = animate( 0.0f, 1.0f, [&]( float x ) { v = x; } ).on( &cClock ).owner( pcView ).over( 100 );
	cClock.Advance( 0 );
	EXPECT_EQ( 1, cClock.GetCount() );
	delete pcView;
	EXPECT_EQ( 0, cClock.GetCount() );
	EXPECT_FALSE( a.is_running() );
	v = -2.0f;
	cClock.Advance( 50 * MS );
	EXPECT_FLOAT_EQ( -2.0f, v );		// Nothing more
}

TEST_F( AnimateTest, PresetsWithoutAWindowJump )
{
	// A view not in a window has no clock: a preset is its end at once
	View cView( Rect( 10, 10, 59, 39 ), "v" );
	int nDone = 0;
	animate( &cView ).move_to( Point( 100, 200 ) ).then( [&] { ++nDone; } );
	EXPECT_FLOAT_EQ( 100.0f, cView.GetFrame().left );
	EXPECT_FLOAT_EQ( 200.0f, cView.GetFrame().top );
	EXPECT_EQ( 1, nDone );
	animate( &cView ).resize_to( Rect( 0, 0, 19, 9 ) );
	EXPECT_FLOAT_EQ( 19.0f, cView.GetFrame().right );
	animate( &cView ).shake();		// Moves and comes back
	EXPECT_FLOAT_EQ( 0.0f, cView.GetFrame().left );
	animate( &cView ).fade_out();
	EXPECT_FALSE( cView.IsVisible() );
	animate( &cView ).fade_in();
	EXPECT_TRUE( cView.IsVisible() );
	double vCount = 0.0;
	animate( &cView ).count_to( 42.0, [&]( double x ) { vCount = x; } );
	EXPECT_DOUBLE_EQ( 42.0, vCount );
}

TEST_F( MotionTest, OffLandsOnTheEndWithNoTick )
{
	set_motion( motion::off );
	EXPECT_FALSE( animations_enabled() );
	Animator cClock;
	float v = -1.0f;
	int nDone = 0;
	Animation a = animate( 0.0f, 100.0f, [&]( float x ) { v = x; } ).on( &cClock ).over( 300 ).delay( 100 ).then( [&] { ++nDone; } );
	EXPECT_FLOAT_EQ( 100.0f, v );		// No Advance() at all
	EXPECT_EQ( 1, nDone );
	EXPECT_EQ( 0, cClock.GetCount() );
	EXPECT_FALSE( cClock.IsBusy() );
	EXPECT_FALSE( a.is_running() );

	// A bare one: the end as the statement ends
	float w = -1.0f;
	animate( 0.0f, 5.0f, [&]( float x ) { w = x; } );
	EXPECT_FLOAT_EQ( 5.0f, w );

	// Sequences too, in order
	std::vector<int> cOrder;
	sequence( { animate( 0.0f, 1.0f, [&]( float ) { cOrder.push_back( 1 ); } ).on( &cClock ),
	            animate( 0.0f, 1.0f, [&]( float ) { cOrder.push_back( 2 ); } ).on( &cClock ) } ).then( [&] { cOrder.push_back( 3 ); } );
	ASSERT_EQ( 3u, cOrder.size() );
	EXPECT_EQ( 1, cOrder[0] );
	EXPECT_EQ( 3, cOrder[2] );
	EXPECT_EQ( 0, cClock.GetCount() );

	// force() still animates
	float f = -1.0f;
	animate( 0.0f, 1.0f, [&]( float x ) { f = x; } ).on( &cClock ).force().over( 100 ).ease( ease::linear );
	EXPECT_EQ( 1, cClock.GetCount() );
	cClock.Advance( 0 );
	cClock.Advance( 50 * MS );
	EXPECT_NEAR( 0.5f, f, 0.001f );
}

TEST_F( MotionTest, ReducedRunsShortFadesOnly )
{
	set_motion( motion::reduced );
	Animator cClock;
	float vFade = -1.0f, vMove = -1.0f;
	Animation a = animate( 0.0f, 1.0f, [&]( float x ) { vFade = x; } ).on( &cClock ).kind( ANIM_FADE ).over( 400 ).ease( ease::linear );
	Animation b = animate( 0.0f, 1.0f, [&]( float x ) { vMove = x; } ).on( &cClock ).kind( ANIM_MOVE ).over( 400 );
	EXPECT_EQ( REDUCED_FADE, a.get_duration() );
	EXPECT_EQ( 0, b.get_duration() );
	cClock.Advance( 0 );
	EXPECT_FLOAT_EQ( 1.0f, vMove );		// Jumped
	cClock.Advance( 60 * MS );
	EXPECT_NEAR( 0.5f, vFade, 0.001f );	// Fading, in REDUCED_FADE
	cClock.Advance( REDUCED_FADE * MS );
	EXPECT_FLOAT_EQ( 1.0f, vFade );
}

TEST_F( MotionTest, ControlsFollowTheSetting )
{
	set_motion( motion::off );

	// A toast is in at once, and its fade out is over at once too
	ToastStack cStack( false );
	ToastInfo s;
	s.cTitle = "Hello";
	s.nTimeout = 0;
	const int nId = cStack.Show( s );
	EXPECT_FLOAT_EQ( 1.0f, cStack.GetOpacity( nId ) );
	cStack.Dismiss( nId );
	EXPECT_FALSE( cStack.GetFrame( nId ).IsValid() );

	// The OSD the same
	OSD cOSD( false );
	OSDInfo o;
	o.cTitle = "Volume";
	cOSD.Show( o );
	EXPECT_FLOAT_EQ( 1.0f, cOSD.GetOpacity() );
	cOSD.Hide();
	EXPECT_FLOAT_EQ( 0.0f, cOSD.GetOpacity() );

	// And a switch's thumb
	Switch cSwitch( Rect( 0, 0, 99, 29 ), "s", "" );
	cSwitch.SetValue( true );
	EXPECT_FLOAT_EQ( 1.0f, cSwitch.GetThumbPosition() );
}
