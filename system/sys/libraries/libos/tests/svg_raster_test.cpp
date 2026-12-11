/*  graphics::SVGImage::Rasterise() and ToBitmapImage(): pixels in B, G, R,
 *  A with the alpha not premultiplied, fitted as Draw() fits the image.
 */

#include <gtest/gtest.h>

#include <graphics/svgimage.h>
#include <gui/image.h>
#include <gui/bitmap.h>

#include <string.h>
#include <vector>

using namespace os;

namespace
{
	graphics::SVGImage* parse( const char* pzSVG )
	{
		return graphics::SVGImage::FromData( pzSVG, strlen( pzSVG ) );
	}
	const char* const RED_SQUARE =
		"<svg xmlns='http://www.w3.org/2000/svg' width='10' height='10'>"
		"<rect x='0' y='0' width='10' height='10' fill='#ff0000'/></svg>";
	const char* const HALF_BLUE_DOT =
		"<svg xmlns='http://www.w3.org/2000/svg' width='10' height='10'>"
		"<circle cx='5' cy='5' r='3' fill='#0000ff' fill-opacity='0.5'/></svg>";
}

TEST( SVGRasterTest, PixelsAreBGRAStraightAlpha )
{
	graphics::SVGImage* pcImage = parse( RED_SQUARE );
	ASSERT_TRUE( pcImage != NULL );
	std::vector<uint8> cPixels( 20 * 20 * 4, 7 );
	ASSERT_TRUE( pcImage->Rasterise( &cPixels[0], 20, 20, 20 * 4 ) );
	const uint8* p = &cPixels[( 10 * 20 + 10 ) * 4];
	EXPECT_EQ( 0, p[0] );
	EXPECT_EQ( 0, p[1] );
	EXPECT_EQ( 255, p[2] );
	EXPECT_EQ( 255, p[3] );
	pcImage->Release();

	// Half alpha keeps its full colour: not premultiplied
	pcImage = parse( HALF_BLUE_DOT );
	ASSERT_TRUE( pcImage != NULL );
	ASSERT_TRUE( pcImage->Rasterise( &cPixels[0], 20, 20, 20 * 4 ) );
	p = &cPixels[( 10 * 20 + 10 ) * 4];
	EXPECT_NEAR( 255, p[0], 2 );
	EXPECT_NEAR( 128, p[3], 2 );
	// Outside the dot: clear
	EXPECT_EQ( 0, cPixels[3] );
	pcImage->Release();
}

TEST( SVGRasterTest, FittedAndCentredLikeDraw )
{
	// A 10 x 10 image in 40 x 20: 20 x 20, centred from x = 10
	graphics::SVGImage* pcImage = parse( RED_SQUARE );
	ASSERT_TRUE( pcImage != NULL );
	std::vector<uint8> cPixels( 40 * 20 * 4 );
	ASSERT_TRUE( pcImage->Rasterise( &cPixels[0], 40, 20, 40 * 4 ) );
	EXPECT_EQ( 0, cPixels[( 10 * 40 + 5 ) * 4 + 3] );
	EXPECT_EQ( 255, cPixels[( 10 * 40 + 15 ) * 4 + 3] );
	EXPECT_EQ( 0, cPixels[( 10 * 40 + 35 ) * 4 + 3] );
	// Rows further apart than the width
	std::vector<uint8> cWide( 20 * 64 );
	EXPECT_TRUE( pcImage->Rasterise( &cWide[0], 10, 20, 64 ) );
	EXPECT_FALSE( pcImage->Rasterise( &cWide[0], 10, 20, 8 ) );
	EXPECT_FALSE( pcImage->Rasterise( &cWide[0], 0, 20, 64 ) );
	pcImage->Release();
}

TEST( SVGRasterTest, ToBitmapImage )
{
	graphics::SVGImage* pcImage = parse( RED_SQUARE );
	ASSERT_TRUE( pcImage != NULL );
	BitmapImage* pcBitmap = pcImage->ToBitmapImage( IPoint( 24, 16 ) );
	ASSERT_TRUE( pcBitmap != NULL );
	EXPECT_EQ( Point( 24, 16 ), pcBitmap->GetSize() );
	EXPECT_EQ( CS_RGB32, pcBitmap->GetColorSpace() );
	EXPECT_TRUE( pcImage->ToBitmapImage( IPoint( 0, 5 ) ) == NULL );
	delete pcBitmap;
	pcImage->Release();
}

TEST( SVGRasterTest, LinearGradientRunsTopToBottom )
{
	const char* const apzSVG[] = {
		"<svg xmlns='http://www.w3.org/2000/svg' width='10' height='100'>"
		"<defs><linearGradient id='g' x1='0' y1='0' x2='0' y2='1'>"
		"<stop offset='0' stop-color='#0000ff'/><stop offset='1' stop-color='#ff0000'/></linearGradient></defs>"
		"<rect width='10' height='100' fill='url(#g)'/></svg>",
		"<svg xmlns='http://www.w3.org/2000/svg' width='10' height='100'>"
		"<defs><linearGradient id='g' gradientUnits='userSpaceOnUse' x1='0' y1='0' x2='0' y2='100'>"
		"<stop offset='0' stop-color='#0000ff'/><stop offset='1' stop-color='#ff0000'/></linearGradient></defs>"
		"<rect width='10' height='100' fill='url(#g)'/></svg>",
	};
	for( int n = 0; n < 2; ++n )
	{
		graphics::SVGImage* pcImage = parse( apzSVG[n] );
		ASSERT_TRUE( pcImage != NULL );
		std::vector<uint8> cPixels( 10 * 100 * 4 );
		ASSERT_TRUE( pcImage->Rasterise( &cPixels[0], 10, 100, 10 * 4 ) );
		const uint8* pTop = &cPixels[( 1 * 10 + 5 ) * 4];
		const uint8* pBottom = &cPixels[( 98 * 10 + 5 ) * 4];
		EXPECT_GT( pTop[0], 200 ) << n;		// blue
		EXPECT_LT( pTop[2], 50 ) << n;
		EXPECT_GT( pBottom[2], 200 ) << n;	// red
		EXPECT_LT( pBottom[0], 50 ) << n;
		pcImage->Release();
	}
}
