// Layout nodes: children with no weight, spacing between children, the
// control look's borders and spacing; and a text layout keeping its own font
// when a Graphics draws it; views made with an empty frame, and kept text
// measures

#include <gtest/gtest.h>
#include <math.h>

#include <gui/layoutview.h>
#include <graphics/controllook.h>
#include <graphics/textlayout.h>
#include <graphics/gfont.h>
#include <graphics/textmetrics.h>
#include <gui/view.h>

using namespace os;

namespace
{
// A root of three spacers, each 20 high and as tall as it may grow up to vMax
VLayoutNode* three_rows( float vWeight, float vMax = 20.0f )
{
	VLayoutNode* pcRoot = new VLayoutNode( "root" );
	for( int i = 0; i < 3; ++i )
		pcRoot->AddChild( new VLayoutSpacer( String( "row" ) + char( '0' + i ), 20.0f, vMax, NULL, vWeight ) );
	return pcRoot;
}

Rect child_frame( LayoutNode* pcRoot, int i )
{
	return pcRoot->GetChildList()[i]->GetFrame();
}

bool finite_rect( const Rect& r )
{
	return isfinite( r.left ) && isfinite( r.top ) && isfinite( r.right ) && isfinite( r.bottom );
}
}

TEST( LayoutNode, NoWeightGivesNoNaN )
{
	// Every child has weight 0 and room to grow: the total weight is 0
	VLayoutNode* pcRoot = three_rows( 0.0f, 100.0f );
	pcRoot->SetFrame( Rect( 0, 0, 99, 299 ) );
	for( int i = 0; i < 3; ++i )
	{
		const Rect r = child_frame( pcRoot, i );
		EXPECT_TRUE( finite_rect( r ) ) << "row " << i;
		EXPECT_FLOAT_EQ( 20.0f, r.Height() + 1.0f ) << "row " << i;	// their smallest
	}
	// In order, top to bottom, inside the frame
	EXPECT_LT( child_frame( pcRoot, 0 ).bottom, child_frame( pcRoot, 1 ).top );
	EXPECT_LT( child_frame( pcRoot, 1 ).bottom, child_frame( pcRoot, 2 ).top );
	EXPECT_LE( child_frame( pcRoot, 2 ).bottom, 299.0f );
	delete pcRoot;
}

TEST( LayoutNode, NoSpacingByDefault )
{
	VLayoutNode* pcRoot = three_rows( 1.0f );
	EXPECT_FLOAT_EQ( 0.0f, pcRoot->GetSpacing() );
	EXPECT_FLOAT_EQ( 60.0f, pcRoot->GetPreferredSize( false ).y );
	pcRoot->SetFrame( Rect( 0, 0, 99, 59 ) );
	EXPECT_FLOAT_EQ( 0.0f, child_frame( pcRoot, 0 ).top );
	EXPECT_FLOAT_EQ( 20.0f, child_frame( pcRoot, 1 ).top );
	EXPECT_FLOAT_EQ( 40.0f, child_frame( pcRoot, 2 ).top );
	delete pcRoot;
}

TEST( LayoutNode, FixedSpacing )
{
	VLayoutNode* pcRoot = three_rows( 1.0f );
	pcRoot->SetSpacing( 5.0f );
	EXPECT_FLOAT_EQ( 5.0f, pcRoot->GetSpacing() );
	EXPECT_FLOAT_EQ( 70.0f, pcRoot->GetPreferredSize( false ).y );	// 3 x 20 and 2 gaps
	pcRoot->SetFrame( Rect( 0, 0, 99, 69 ) );
	EXPECT_FLOAT_EQ( 0.0f, child_frame( pcRoot, 0 ).top );
	EXPECT_FLOAT_EQ( 25.0f, child_frame( pcRoot, 1 ).top );
	EXPECT_FLOAT_EQ( 50.0f, child_frame( pcRoot, 2 ).top );
	delete pcRoot;
}

TEST( LayoutNode, HorizontalSpacing )
{
	HLayoutNode* pcRoot = new HLayoutNode( "root" );
	for( int i = 0; i < 3; ++i )
		pcRoot->AddChild( new HLayoutSpacer( String( "col" ) + char( '0' + i ), 30.0f, 30.0f ) );
	pcRoot->SetSpacing( 4.0f );
	EXPECT_FLOAT_EQ( 98.0f, pcRoot->GetPreferredSize( false ).x );	// 3 x 30 and 2 gaps
	pcRoot->SetFrame( Rect( 0, 0, 97, 19 ) );
	EXPECT_FLOAT_EQ( 0.0f, child_frame( pcRoot, 0 ).left );
	EXPECT_FLOAT_EQ( 34.0f, child_frame( pcRoot, 1 ).left );
	EXPECT_FLOAT_EQ( 68.0f, child_frame( pcRoot, 2 ).left );
	delete pcRoot;
}

TEST( LayoutNode, LookSpacingAndBorders )
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	VLayoutNode* pcRoot = three_rows( 1.0f );

	pcRoot->SetSpacing( LayoutNode::LOOK_SPACING );
	EXPECT_FLOAT_EQ( pcLook->GetLayoutSpacing( NULL ), pcRoot->GetSpacing() );

	pcRoot->SetLookBorders();
	const Rect cLook = pcLook->GetLayoutBorders( NULL );
	const Rect cBorders = pcRoot->GetBorders();
	EXPECT_FLOAT_EQ( cLook.left, cBorders.left );
	EXPECT_FLOAT_EQ( cLook.top, cBorders.top );
	EXPECT_FLOAT_EQ( 60.0f + 2.0f * pcRoot->GetSpacing() + cLook.top + cLook.bottom, pcRoot->GetPreferredSize( false ).y );

	// Fixed borders again
	pcRoot->SetBorders( Rect( 1, 2, 3, 4 ) );
	EXPECT_FLOAT_EQ( 2.0f, pcRoot->GetBorders().top );
	delete pcRoot;
}

TEST( TextLayoutFont, OwnFontIsKept )
{
	graphics::TextLayout cLayout;
	EXPECT_FALSE( cLayout.HasFont() );

	graphics::GFont cOther;
	cOther.SetWeight( graphics::FONT_WEIGHT_SEMIBOLD );
	cLayout.SetDefaultFont( cOther );	// what a Graphics does
	EXPECT_FALSE( cLayout.HasFont() );
	EXPECT_EQ( cOther.GetDescription(), cLayout.GetFontDescription() );

	graphics::GFont cOwn;
	cOwn.SetSize( cOwn.GetSize() / 2 );
	cLayout.SetFont( cOwn );
	EXPECT_TRUE( cLayout.HasFont() );
	cLayout.SetDefaultFont( cOther );	// ignored now
	EXPECT_EQ( cOwn.GetDescription(), cLayout.GetFontDescription() );
}

// A view made with the empty Rect() (999999 to -999999) starts empty at
// 0,0, not two million pixels wide the wrong way
TEST( ViewFrame, EmptyRectStartsEmpty )
{
	View* pcView = new View( Rect(), "empty" );
	const Rect cFrame = pcView->GetFrame();
	EXPECT_FLOAT_EQ( 0.0f, cFrame.left );
	EXPECT_FLOAT_EQ( 0.0f, cFrame.top );
	EXPECT_FLOAT_EQ( -1.0f, cFrame.right );
	EXPECT_FLOAT_EQ( -1.0f, cFrame.bottom );
	delete pcView;
}

TEST( ViewFrame, NegativeSizeIsEmptyAtItsCorner )
{
	View* pcView = new View( Rect( 10, 20, 5, 8 ), "backwards" );
	EXPECT_EQ( Rect( 10, 20, 9, 19 ), pcView->GetFrame() );
	delete pcView;

	// Frames of no size or more are kept
	pcView = new View( Rect( 10, 20, 9, 19 ), "empty" );
	EXPECT_EQ( Rect( 10, 20, 9, 19 ), pcView->GetFrame() );
	delete pcView;
	pcView = new View( Rect( -5, -6, 100, 50 ), "plain" );
	EXPECT_EQ( Rect( -5, -6, 100, 50 ), pcView->GetFrame() );
	delete pcView;
}

// Measures are kept: the same question gets the same answer, another font
// another answer
TEST( TextMetrics, KeptMeasuresMatch )
{
	graphics::GFont cFont;
	const Point cFirst = graphics::MeasureText( "Measure _me", cFont, true );
	const Point cAgain = graphics::MeasureText( "Measure _me", cFont, true );
	EXPECT_EQ( cFirst, cAgain );
	EXPECT_GT( cFirst.x, 0.0f );

	graphics::GFont cBig;
	cBig.SetSize( cBig.GetSize() * 2 );
	EXPECT_GT( graphics::MeasureText( "Measure _me", cBig, true ).x, cFirst.x );
	// Wrapped at a width is another question
	EXPECT_GT( graphics::MeasureText( "Measure _me", cFont, true, 10.0 ).y, cFirst.y );

	font_height sFirst, sAgain, sBig;
	graphics::GetFontHeight( cFont, &sFirst );
	graphics::GetFontHeight( cFont, &sAgain );
	graphics::GetFontHeight( cBig, &sBig );
	EXPECT_FLOAT_EQ( sFirst.ascender, sAgain.ascender );
	EXPECT_FLOAT_EQ( sFirst.descender, sAgain.descender );
	EXPECT_GT( sBig.ascender, sFirst.ascender );
}
