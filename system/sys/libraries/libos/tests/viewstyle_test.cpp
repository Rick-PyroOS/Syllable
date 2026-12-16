/*  Per-view style (gui/viewstyle.h): View's colours, radii and class, and
 *  the control look's lookup order (view, application style class, the
 *  look's own colour), state blending and radius maths.
 */

#include <gtest/gtest.h>

#include <gui/view.h>
#include <gui/viewstyle.h>
#include <graphics/controllook.h>
#include <graphics/colour.h>

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

using namespace os;

typedef graphics::ControlLook CL;
typedef graphics::Colour Colour;

namespace
{
	// Colour channels in 0..255, rounded, for exact compares
	int c8( double v ) { return int( v * 255.0 + 0.5 ); }

	::testing::AssertionResult IsColour( const Colour& c, int r, int g, int b )
	{
		if( c8( c.m_nRed ) == r && c8( c.m_nGreen ) == g && c8( c.m_nBlue ) == b )
			return ::testing::AssertionSuccess();
		return ::testing::AssertionFailure() << "( " << c8( c.m_nRed ) << ", " << c8( c.m_nGreen ) << ", " << c8( c.m_nBlue )
						     << " ) is not ( " << r << ", " << g << ", " << b << " )";
	}

	// An application style file, dropped after each test
	class ViewStyleTest : public ::testing::Test
	{
	protected:
		void TearDown()
		{
			CL::Get()->LoadStyle( "" );
			if( !m_cPath.empty() )
				unlink( m_cPath.c_str() );
		}
		void WriteStyle( const char* pzJSON )
		{
			char zPath[] = "/tmp/viewstyle-test-XXXXXX";
			const int nFile = mkstemp( zPath );
			ASSERT_GE( nFile, 0 );
			ASSERT_EQ( ssize_t( strlen( pzJSON ) ), write( nFile, pzJSON, strlen( pzJSON ) ) );
			close( nFile );
			m_cPath = zPath;
			ASSERT_TRUE( CL::Get()->LoadStyle( m_cPath ) );
		}
		std::string m_cPath;
	};
}

TEST_F( ViewStyleTest, RoleAndStateNames )
{
	EXPECT_STREQ( "text", style_role_name( STYLE_TEXT ) );
	EXPECT_STREQ( "hover_background", style_role_name( STYLE_HOVER_BACKGROUND ) );
	EXPECT_STREQ( "", style_role_name( STYLE_ROLE_COUNT ) );
	EXPECT_STREQ( "", style_state_suffix( STYLE_NORMAL ) );
	EXPECT_STREQ( "_pressed", style_state_suffix( STYLE_PRESSED ) );
	EXPECT_STREQ( "_focused", style_state_suffix( STYLE_FOCUSED ) );
}

TEST_F( ViewStyleTest, AViewWithoutStyleHasNone )
{
	View v( Rect( 0, 0, 9, 9 ), "v" );
	EXPECT_FALSE( v.HasStyle() );
	Color32_s s( 1, 2, 3 );
	EXPECT_FALSE( v.GetStyleColour( STYLE_TEXT, STYLE_NORMAL, &s ) );
	EXPECT_EQ( 1, s.red );
	EXPECT_EQ( RADIUS_THEME, v.GetCornerRadius() );
	EXPECT_TRUE( v.GetStyleClass().empty() );
	// Setting the defaults makes nothing
	v.SetCornerRadius( RADIUS_THEME );
	v.SetStyleClass( "" );
	EXPECT_FALSE( v.HasStyle() );
}

TEST_F( ViewStyleTest, ColoursAreKeptByRoleAndState )
{
	View v( Rect( 0, 0, 9, 9 ), "v" );
	v.SetStyleColour( STYLE_BACKGROUND, Color32_s( 10, 20, 30 ) );
	v.SetStyleColour( STYLE_BACKGROUND, Color32_s( 40, 50, 60 ), STYLE_HOVER );
	EXPECT_TRUE( v.HasStyle() );
	Color32_s s;
	ASSERT_TRUE( v.GetStyleColour( STYLE_BACKGROUND, STYLE_NORMAL, &s ) );
	EXPECT_EQ( 10, s.red );
	ASSERT_TRUE( v.GetStyleColour( STYLE_BACKGROUND, STYLE_HOVER, &s ) );
	EXPECT_EQ( 40, s.red );
	EXPECT_FALSE( v.GetStyleColour( STYLE_BACKGROUND, STYLE_PRESSED, &s ) );
	EXPECT_FALSE( v.GetStyleColour( STYLE_TEXT, STYLE_NORMAL, &s ) );

	v.ClearStyleColour( STYLE_BACKGROUND, STYLE_HOVER );
	EXPECT_FALSE( v.GetStyleColour( STYLE_BACKGROUND, STYLE_HOVER, &s ) );
	EXPECT_TRUE( v.GetStyleColour( STYLE_BACKGROUND, STYLE_NORMAL, &s ) );
	v.ClearStyle();
	EXPECT_FALSE( v.HasStyle() );
}

TEST_F( ViewStyleTest, RadiiAreKeptPerCornerAndCut )
{
	View v( Rect( 0, 0, 9, 9 ), "v" );
	v.SetCornerRadii( 1.0f, 2.0f, 3.0f, 100.0f );
	EXPECT_FLOAT_EQ( 1.0f, v.GetCornerRadius( CORNER_TOP_LEFT ) );
	EXPECT_FLOAT_EQ( 2.0f, v.GetCornerRadius( CORNER_TOP_RIGHT ) );
	EXPECT_FLOAT_EQ( 3.0f, v.GetCornerRadius( CORNER_BOTTOM_RIGHT ) );
	EXPECT_FLOAT_EQ( 64.0f, v.GetCornerRadius( CORNER_BOTTOM_LEFT ) );
	v.SetCornerRadius( RADIUS_PILL );
	EXPECT_EQ( RADIUS_PILL, v.GetCornerRadius( CORNER_BOTTOM_RIGHT ) );
	v.SetCornerRadius( -7.0f );	// nonsense: back to the theme's
	EXPECT_EQ( RADIUS_THEME, v.GetCornerRadius() );
}

TEST_F( ViewStyleTest, ResolveLeavesTheLooksColourWithoutAStyle )
{
	View v( Rect( 0, 0, 9, 9 ), "v" );
	Colour c( 0.2, 0.4, 0.6 );
	EXPECT_EQ( 0u, CL::Get()->ResolveColour( &v, STYLE_TEXT, CL::STATE_HOVER, c ) );
	EXPECT_TRUE( IsColour( c, 51, 102, 153 ) );
	EXPECT_EQ( 0u, CL::Get()->ResolveColour( NULL, STYLE_TEXT, 0, c ) );
}

TEST_F( ViewStyleTest, ResolveBlendsTheStatesInOrder )
{
	// Without a window the fader levels are the flags: 0 or 1
	View v( Rect( 0, 0, 9, 9 ), "v" );
	v.SetStyleColour( STYLE_BACKGROUND, Color32_s( 100, 0, 0 ) );
	v.SetStyleColour( STYLE_BACKGROUND, Color32_s( 0, 100, 0 ), STYLE_HOVER );
	v.SetStyleColour( STYLE_BACKGROUND, Color32_s( 0, 0, 100 ), STYLE_PRESSED );

	Colour c( 1.0, 1.0, 1.0 );
	EXPECT_EQ( uint32( CL::STYLED_NORMAL | CL::STYLED_HOVER | CL::STYLED_PRESSED ),
		   CL::Get()->ResolveColour( &v, STYLE_BACKGROUND, CL::STATE_NORMAL, c ) );
	EXPECT_TRUE( IsColour( c, 100, 0, 0 ) );

	c = Colour( 1.0, 1.0, 1.0 );
	CL::Get()->ResolveColour( &v, STYLE_BACKGROUND, CL::STATE_HOVER, c );
	EXPECT_TRUE( IsColour( c, 0, 100, 0 ) );

	// Pressed wins over hover
	c = Colour( 1.0, 1.0, 1.0 );
	CL::Get()->ResolveColour( &v, STYLE_BACKGROUND, CL::STATE_HOVER | CL::STATE_ACTIVE, c );
	EXPECT_TRUE( IsColour( c, 0, 0, 100 ) );

	// A state without a colour: the normal one (the look shades it)
	c = Colour( 1.0, 1.0, 1.0 );
	CL::Get()->ResolveColour( &v, STYLE_BACKGROUND, CL::STATE_CHECKED, c );
	EXPECT_TRUE( IsColour( c, 100, 0, 0 ) );
}

TEST_F( ViewStyleTest, AStateColourAloneKeepsTheLooksNormal )
{
	View v( Rect( 0, 0, 9, 9 ), "v" );
	v.SetStyleColour( STYLE_TEXT, Color32_s( 200, 0, 0 ), STYLE_HOVER );
	Colour c( 0.0, 0.0, 1.0 );
	EXPECT_EQ( uint32( CL::STYLED_HOVER ), CL::Get()->ResolveColour( &v, STYLE_TEXT, CL::STATE_NORMAL, c ) );
	EXPECT_TRUE( IsColour( c, 0, 0, 255 ) );
	CL::Get()->ResolveColour( &v, STYLE_TEXT, CL::STATE_HOVER, c );
	EXPECT_TRUE( IsColour( c, 200, 0, 0 ) );
}

TEST_F( ViewStyleTest, AClassComesFromTheApplicationsStyle )
{
	WriteStyle( "{ \"classes\": { \"vstest-close\": { \"background\": \"#102030\", \"background_hover\": \"#e8432e\", \"radius\": 7 } },"
		    "  \"modes\": { \"light\": { \"classes\": { \"vstest-mode\": { \"text\": \"#010203\" } } },"
		    "              \"dark\": { \"classes\": { \"vstest-mode\": { \"text\": \"#010203\" } } } } }" );

	View v( Rect( 0, 0, 39, 19 ), "v" );
	v.SetStyleClass( "vstest-close" );
	EXPECT_TRUE( v.HasStyle() );
	Colour c( 1.0, 1.0, 1.0 );
	CL::Get()->ResolveColour( &v, STYLE_BACKGROUND, CL::STATE_NORMAL, c );
	EXPECT_TRUE( IsColour( c, 0x10, 0x20, 0x30 ) );
	CL::Get()->ResolveColour( &v, STYLE_BACKGROUND, CL::STATE_HOVER, c );
	EXPECT_TRUE( IsColour( c, 0xe8, 0x43, 0x2e ) );

	// The view's own colour wins over its class's
	v.SetStyleColour( STYLE_BACKGROUND, Color32_s( 1, 1, 1 ) );
	c = Colour( 1.0, 1.0, 1.0 );
	CL::Get()->ResolveColour( &v, STYLE_BACKGROUND, CL::STATE_NORMAL, c );
	EXPECT_TRUE( IsColour( c, 1, 1, 1 ) );

	// The class's radius, until the view has its own
	float av[4];
	CL::Get()->GetCornerRadii( &v, v.GetBounds(), av );
	EXPECT_FLOAT_EQ( 7.0f, av[0] );
	EXPECT_FLOAT_EQ( 7.0f, av[3] );
	v.SetCornerRadii( 2.0f, RADIUS_THEME, RADIUS_THEME, RADIUS_THEME );
	CL::Get()->GetCornerRadii( &v, v.GetBounds(), av );
	EXPECT_FLOAT_EQ( 2.0f, av[0] );
	EXPECT_FLOAT_EQ( 7.0f, av[1] );

	// A class under the mode
	View m( Rect( 0, 0, 9, 9 ), "m" );
	m.SetStyleClass( "vstest-mode" );
	c = Colour( 1.0, 1.0, 1.0 );
	CL::Get()->ResolveColour( &m, STYLE_TEXT, CL::STATE_NORMAL, c );
	EXPECT_TRUE( IsColour( c, 1, 2, 3 ) );
}

TEST_F( ViewStyleTest, DroppingTheStyleDropsItsClasses )
{
	WriteStyle( "{ \"classes\": { \"vstest-gone\": { \"text\": \"#ff0000\" } } }" );
	View v( Rect( 0, 0, 9, 9 ), "v" );
	v.SetStyleClass( "vstest-gone" );
	Colour c( 0.0, 0.0, 0.0 );
	CL::Get()->ResolveColour( &v, STYLE_TEXT, 0, c );
	EXPECT_TRUE( IsColour( c, 255, 0, 0 ) );
	ASSERT_TRUE( CL::Get()->LoadStyle( "" ) );
	c = Colour( 0.0, 0.0, 0.0 );
	CL::Get()->ResolveColour( &v, STYLE_TEXT, 0, c );
	EXPECT_TRUE( IsColour( c, 0, 0, 0 ) );
	EXPECT_FALSE( CL::Get()->LoadStyle( "/no/such/style.json" ) );
}

TEST_F( ViewStyleTest, APillIsHalfTheShorterSide )
{
	View v( Rect( 0, 0, 79, 23 ), "v" );
	v.SetCornerRadius( RADIUS_PILL );
	float av[4];
	CL::Get()->GetCornerRadii( &v, Rect( 0, 0, 79, 23 ), av );
	for( int i = 0; i < 4; ++i )
		EXPECT_FLOAT_EQ( 12.0f, av[i] );
	CL::Get()->GetCornerRadii( &v, Rect( 0, 0, 9, 39 ), av );
	EXPECT_FLOAT_EQ( 5.0f, av[0] );
	v.SetCornerRadius( 0.0f );
	CL::Get()->GetCornerRadii( &v, Rect( 0, 0, 79, 23 ), av );
	EXPECT_FLOAT_EQ( 0.0f, av[2] );
}
