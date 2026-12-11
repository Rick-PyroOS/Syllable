/*  os::StateFader: the levels a control look blends by, without a window
 *  (they jump: nothing to animate on), the look's lengths for the state
 *  fades, and the motion setting keeping them as fades when reduced.
 */

#include <gtest/gtest.h>

#include <gui/statefader.h>
#include <gui/animate.h>
#include <gui/button.h>
#include <gui/checkbox.h>
#include <graphics/controllook.h>

using namespace os;

typedef graphics::ControlLook CL;

namespace
{
	const bigtime_t MS = 1000;

	class StateFaderTest : public ::testing::Test
	{
	protected:
		void SetUp() { set_motion( motion::full ); }
		void TearDown() { set_motion( motion::full ); }
	};
}

TEST_F( StateFaderTest, WithoutAFaderTheLevelIsTheFlag )
{
	View v( Rect( 0, 0, 9, 9 ), "v" );
	EXPECT_FLOAT_EQ( 1.0f, StateFader::Level( &v, CL::STATE_HOVER, CL::STATE_HOVER ) );
	EXPECT_FLOAT_EQ( 0.0f, StateFader::Level( &v, CL::STATE_HOVER, CL::STATE_NORMAL ) );
	EXPECT_FLOAT_EQ( 1.0f, StateFader::Level( NULL, CL::STATE_CHECKED, CL::STATE_CHECKED ) );
	// Disabled: not hovered, whatever the flags say
	EXPECT_FLOAT_EQ( 0.0f, StateFader::Level( &v, CL::STATE_HOVER, CL::STATE_HOVER | CL::STATE_DISABLED ) );
}

TEST_F( StateFaderTest, WithoutAWindowLevelsJump )
{
	View v( Rect( 0, 0, 9, 9 ), "v" );
	StateFader f( &v );
	f.Update( CL::STATE_NORMAL );
	EXPECT_FLOAT_EQ( 0.0f, f.GetLevel( CL::STATE_HOVER ) );
	f.Update( CL::STATE_HOVER | CL::STATE_FOCUSED );
	EXPECT_FLOAT_EQ( 1.0f, f.GetLevel( CL::STATE_HOVER ) );
	EXPECT_FLOAT_EQ( 1.0f, f.GetLevel( CL::STATE_FOCUSED ) );
	EXPECT_FLOAT_EQ( 1.0f, StateFader::Level( &v, CL::STATE_HOVER, CL::STATE_HOVER ) );
	f.Update( CL::STATE_CHECKED );
	EXPECT_FLOAT_EQ( 0.0f, f.GetLevel( CL::STATE_HOVER ) );
	EXPECT_FLOAT_EQ( 1.0f, f.GetLevel( CL::STATE_CHECKED ) );
	f.Reset( CL::STATE_DISABLED );
	EXPECT_FLOAT_EQ( 1.0f, f.GetLevel( CL::STATE_DISABLED ) );
	EXPECT_FLOAT_EQ( 0.0f, f.GetLevel( CL::STATE_CHECKED ) );
}

TEST_F( StateFaderTest, APartWithItsOwnStateGetsItsFlags )
{
	// A view with a fader that draws a part in another state (a glyph that
	// is hovered while the view isn't) gets that part's flags
	View v( Rect( 0, 0, 9, 9 ), "v" );
	StateFader f( &v );
	f.Update( CL::STATE_NORMAL );
	EXPECT_FLOAT_EQ( 1.0f, StateFader::Level( &v, CL::STATE_HOVER, CL::STATE_HOVER ) );
	EXPECT_FLOAT_EQ( 0.0f, StateFader::Level( &v, CL::STATE_HOVER, CL::STATE_NORMAL ) );
}

TEST_F( StateFaderTest, GoneWithItsView )
{
	View v( Rect( 0, 0, 9, 9 ), "v" );
	{
		StateFader f( &v );
		f.Update( CL::STATE_NORMAL );
	}
	EXPECT_FLOAT_EQ( 1.0f, StateFader::Level( &v, CL::STATE_HOVER, CL::STATE_HOVER ) );
}

TEST_F( StateFaderTest, ControlsPaintWithTheirFlags )
{
	// Button and CheckBox keep a fader: out of a window their state shows
	// at once
	Button b( Rect( 0, 0, 79, 23 ), "b", "OK", NULL );
	b.MouseMove( Point( 5, 5 ), MOUSE_ENTERED, 0, NULL );
	EXPECT_TRUE( b.GetLookState() & CL::STATE_HOVER );
	EXPECT_FLOAT_EQ( 1.0f, StateFader::Level( &b, CL::STATE_HOVER, b.GetLookState() ) );
	CheckBox c( Rect( 0, 0, 99, 19 ), "c", "On", NULL );
	c.SetValue( true );
	EXPECT_FLOAT_EQ( 1.0f, StateFader::Level( &c, CL::STATE_CHECKED, c.GetLookState() ) );
}

TEST_F( StateFaderTest, TheLookTimesTheStateFades )
{
	CL* pcLook = CL::Get();
	const int nIn = pcLook->GetAnimationDuration( ANIM_HOVER_IN );
	const int nOut = pcLook->GetAnimationDuration( ANIM_HOVER_OUT );
	EXPECT_GT( nIn, 0 );
	EXPECT_LE( nIn, nOut );	// Out a little slower than in
	EXPECT_GT( pcLook->GetAnimationDuration( ANIM_FOCUS ), 0 );
	EXPECT_GT( pcLook->GetAnimationDuration( ANIM_CHECK ), 0 );
	EXPECT_LE( pcLook->GetAnimationDuration( ANIM_ENABLE ), 200 );
}

TEST_F( StateFaderTest, ReducedMotionKeepsStateFades )
{
	set_motion( motion::reduced );
	Animator cClock;
	float vHover = -1.0f;
	Animation a = animate( 0.0f, 1.0f, [&]( float x ) { vHover = x; } ).on( &cClock ).kind( ANIM_HOVER_IN ).over( 100 ).ease( ease::linear );
	EXPECT_EQ( 100, a.get_duration() );		// Shorter than REDUCED_FADE: kept
	cClock.Advance( 0 );
	cClock.Advance( 50 * MS );
	EXPECT_NEAR( 0.5f, vHover, 0.001f );
}

TEST_F( StateFaderTest, MotionOffEndsStateFadesAtOnce )
{
	set_motion( motion::off );
	float vHover = -1.0f;
	Animator cClock;
	Animation a = animate( 0.0f, 1.0f, [&]( float x ) { vHover = x; } ).on( &cClock ).kind( ANIM_HOVER_IN ).over( 100 );
	EXPECT_FLOAT_EQ( 1.0f, vHover );
	EXPECT_FALSE( a.is_running() );
}
