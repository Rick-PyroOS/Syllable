/*  os::VectorImage: loading, sizes, the monochrome guess, tints, theme
 *  icons and drawing through the control look (into pixels, so the
 *  colours can be checked).
 */

#include <gtest/gtest.h>

#include <gui/vectorimage.h>
#include <gui/view.h>
#include <gui/button.h>
#include <gui/dropdownmenu.h>
#include <gui/busyindicator.h>
#include <storage/registrar.h>
#include <sys/stat.h>
#include <graphics/svgimage.h>
#include <graphics/controllook.h>
#include <graphics/colour.h>

#include <string.h>

using namespace os;

typedef graphics::ControlLook CL;

namespace
{
	const char g_zMono[] =
		"<svg xmlns='http://www.w3.org/2000/svg' width='16' height='16' viewBox='0 0 16 16'>"
		"<rect x='0' y='0' width='16' height='16' fill='#000'/></svg>";
	const char g_zColour[] =
		"<svg xmlns='http://www.w3.org/2000/svg' width='20' height='10' viewBox='0 0 20 10'>"
		"<rect x='0' y='0' width='10' height='10' fill='#ff0000'/>"
		"<rect x='10' y='0' width='10' height='10' fill='#0000ff'/></svg>";

	VectorImage* make( const char* pz )
	{
		return VectorImage::FromData( pz, strlen( pz ) );
	}

	// The pixel at (x, y) of a CS_RGB32 bitmap image: B, G, R, A
	void pixel( BitmapImage* pcImage, int x, int y, uint8* p )
	{
		Bitmap* pcBitmap = pcImage->LockBitmap();
		ASSERT_TRUE( pcBitmap != NULL );
		const uint8* pRow = pcBitmap->LockRaster() + y * pcBitmap->GetBytesPerRow();
		memcpy( p, pRow + x * 4, 4 );
		pcBitmap->UnlockRaster();
		pcImage->UnlockBitmap();
	}
}

TEST( VectorImageTest, ParsesAndKnowsItsSize )
{
	VectorImage* pcImage = make( g_zColour );
	ASSERT_TRUE( pcImage != NULL );
	EXPECT_TRUE( pcImage->IsValid() );
	EXPECT_EQ( String( "image/svg+xml" ), pcImage->ImageType() );
	EXPECT_FLOAT_EQ( 20.0f, pcImage->GetSize().x );
	EXPECT_FLOAT_EQ( 10.0f, pcImage->GetSize().y );
	pcImage->SetSize( Point( 40, 20 ) );
	EXPECT_FLOAT_EQ( 40.0f, pcImage->GetSize().x );
	delete pcImage;

	EXPECT_TRUE( VectorImage::FromData( "not svg", 7 ) == NULL );
	EXPECT_TRUE( VectorImage::Load( "/no/such/icon.svg" ) == NULL );
}

TEST( VectorImageTest, GuessesMonochrome )
{
	VectorImage* pcMono = make( g_zMono );
	VectorImage* pcColour = make( g_zColour );
	ASSERT_TRUE( pcMono != NULL && pcColour != NULL );
	EXPECT_TRUE( pcMono->IsMonochrome() );
	EXPECT_FALSE( pcColour->IsMonochrome() );
	pcColour->SetMonochrome( true );
	EXPECT_TRUE( pcColour->IsMonochrome() );
	delete pcMono;
	delete pcColour;
}

TEST( VectorImageTest, AMonochromeIconTakesTheTint )
{
	VectorImage* pcMono = make( g_zMono );
	ASSERT_TRUE( pcMono != NULL );
	graphics::Colour cRed( 1.0, 0.0, 0.0 );
	BitmapImage* pcPixels = pcMono->ToBitmapImage( IPoint( 16, 16 ), &cRed );
	ASSERT_TRUE( pcPixels != NULL );
	uint8 p[4];
	pixel( pcPixels, 8, 8, p );
	EXPECT_EQ( 0, p[0] );
	EXPECT_EQ( 255, p[2] );
	delete pcPixels;

	// A fixed tint wins
	pcMono->SetTint( Color32_s( 0, 0, 255 ) );
	pcPixels = pcMono->ToBitmapImage( IPoint( 16, 16 ), &cRed );
	pixel( pcPixels, 8, 8, p );
	EXPECT_EQ( 255, p[0] );
	EXPECT_EQ( 0, p[2] );
	delete pcPixels;
	delete pcMono;
}

TEST( VectorImageTest, AColourIconKeepsItsColours )
{
	VectorImage* pcColour = make( g_zColour );
	ASSERT_TRUE( pcColour != NULL );
	graphics::Colour cGreen( 0.0, 1.0, 0.0 );
	BitmapImage* pcPixels = pcColour->ToBitmapImage( IPoint( 20, 10 ), &cGreen );
	ASSERT_TRUE( pcPixels != NULL );
	uint8 p[4];
	pixel( pcPixels, 3, 5, p );
	EXPECT_EQ( 255, p[2] );		// red
	EXPECT_EQ( 0, p[1] );
	pixel( pcPixels, 16, 5, p );
	EXPECT_EQ( 255, p[0] );		// blue
	delete pcPixels;
	delete pcColour;
}

TEST( VectorImageTest, CopiesShareTheSVG )
{
	VectorImage* pcImage = make( g_zMono );
	ASSERT_TRUE( pcImage != NULL );
	pcImage->SetTint( Color32_s( 1, 2, 3 ) );
	VectorImage cCopy( *pcImage );
	EXPECT_EQ( pcImage->GetSVG(), cCopy.GetSVG() );
	EXPECT_TRUE( cCopy.HasTint() );
	delete pcImage;
	EXPECT_TRUE( cCopy.IsValid() );		// its own reference
}

TEST( VectorImageTest, ColorizeSetsTheTint )
{
	VectorImage* pcImage = make( g_zMono );
	ASSERT_TRUE( pcImage != NULL );
	EXPECT_EQ( 0, pcImage->ApplyFilter( ColorizeFilter( Color32_s( 9, 8, 7 ) ) ) );
	EXPECT_TRUE( pcImage->HasTint() );
	EXPECT_EQ( 9, pcImage->GetTint().red );
	EXPECT_NE( 0, pcImage->ApplyFilter( Image::F_GLOW ) );
	delete pcImage;
}

TEST( VectorImageTest, ThemeIconsByName )
{
	// Pyro's icons are on the image (system/other/themes/Pyro/icons)
	VectorImage* pcSave = VectorImage::FromTheme( "document-save" );
	ASSERT_TRUE( pcSave != NULL );
	EXPECT_TRUE( pcSave->IsValid() );
	EXPECT_EQ( String( "document-save" ), pcSave->GetThemeName() );
	EXPECT_TRUE( pcSave->IsMonochrome() );
	EXPECT_FLOAT_EQ( 16.0f, pcSave->GetSize().x );
	delete pcSave;

	// The controls' glyphs too
	VectorImage* pcClose = VectorImage::FromTheme( "close" );
	EXPECT_TRUE( pcClose->IsValid() );
	delete pcClose;

	// Missing: still an image, drawing nothing; never a path
	VectorImage* pcNone = VectorImage::FromTheme( "no-such-icon" );
	ASSERT_TRUE( pcNone != NULL );
	EXPECT_FALSE( pcNone->IsValid() );
	EXPECT_FLOAT_EQ( 16.0f, pcNone->GetSize().x );
	delete pcNone;
	VectorImage* pcPath = VectorImage::FromTheme( "../controls/close" );
	EXPECT_FALSE( pcPath->IsValid() );
	delete pcPath;

	graphics::SVGImage* pcFound = CL::Get()->FindIcon( "edit-copy" );
	ASSERT_TRUE( pcFound != NULL );
	pcFound->Release();
	EXPECT_TRUE( CL::Get()->FindIcon( "/etc/passwd" ) == NULL );
}

TEST( VectorImageTest, ButtonTakesANameOrAPath )
{
	Button cButton( Rect( 0, 0, 79, 23 ), "b", "Save", new Message() );
	cButton.SetIcon( String( "document-save" ) );
	VectorImage* pcIcon = dynamic_cast<VectorImage*>( cButton.GetIcon() );
	ASSERT_TRUE( pcIcon != NULL );
	EXPECT_EQ( String( "document-save" ), pcIcon->GetThemeName() );
	cButton.SetIcon( String( "/system/config/themes/Pyro/icons/edit-copy.svg" ) );
	pcIcon = dynamic_cast<VectorImage*>( cButton.GetIcon() );
	ASSERT_TRUE( pcIcon != NULL );
	EXPECT_TRUE( pcIcon->GetThemeName().empty() );
	EXPECT_TRUE( pcIcon->IsValid() );
	cButton.SetIcon( String( "" ) );
	EXPECT_TRUE( cButton.GetIcon() == NULL );
}

TEST( VectorImageTest, DropdownItemsTakeImages )
{
	DropdownMenu cMenu( Rect( 0, 0, 159, 23 ), "d" );
	cMenu.AppendItem( "Save", String( "document-save" ) );
	cMenu.AppendItem( "Plain" );
	cMenu.InsertItem( 0, "Logo", (Image*)VectorImage::FromData( g_zColour, strlen( g_zColour ) ) );
	ASSERT_EQ( 3, cMenu.GetItemCount() );
	EXPECT_TRUE( dynamic_cast<VectorImage*>( cMenu.GetItemData( 0 ).pcImage ) != NULL );
	VectorImage* pcSave = dynamic_cast<VectorImage*>( cMenu.GetItemData( 1 ).pcImage );
	ASSERT_TRUE( pcSave != NULL );
	EXPECT_EQ( String( "document-save" ), pcSave->GetThemeName() );
	EXPECT_TRUE( cMenu.GetItemData( 2 ).pcImage == NULL );

	cMenu.SetItemIcon( 2, String( "edit-copy" ) );
	EXPECT_TRUE( cMenu.GetItemData( 2 ).pcImage != NULL );
	cMenu.SetItemIcon( 2, String( "" ) );
	EXPECT_TRUE( cMenu.GetItemData( 2 ).pcImage == NULL );
	EXPECT_TRUE( cMenu.DeleteItem( 0 ) );	// its image goes with it
	cMenu.Clear();
	EXPECT_EQ( 0, cMenu.GetItemCount() );
}

TEST( VectorImageTest, ButtonHoverShapes )
{
	Button cButton( Rect( 0, 0, 31, 31 ), "b", "Close", new Message() );
	EXPECT_EQ( Button::HOVER_FRAME, cButton.GetHoverShape() );
	EXPECT_FLOAT_EQ( 4.0f, cButton.GetHoverPadding() );
	cButton.SetHoverShape( Button::HOVER_CIRCLE );
	EXPECT_EQ( Button::HOVER_CIRCLE, cButton.GetHoverShape() );
	cButton.SetHoverShape( Button::HOVER_SVG, VectorImage::FromData( g_zMono, strlen( g_zMono ) ) );
	EXPECT_EQ( Button::HOVER_SVG, cButton.GetHoverShape() );
	cButton.SetHoverShape( Button::HOVER_PILL );	// the SVG is deleted
	cButton.SetHoverPadding( -3.0f );
	EXPECT_FLOAT_EQ( 0.0f, cButton.GetHoverPadding() );
}

TEST( VectorImageTest, ButtonBusyAndProgress )
{
	Button cButton( Rect( 0, 0, 99, 27 ), "b", "Save", new Message() );
	EXPECT_FALSE( cButton.IsBusy() );
	EXPECT_LT( cButton.GetProgress(), 0.0f );
	EXPECT_EQ( Button::PROGRESS_FILL, cButton.GetProgressStyle() );
	const Point cSize = cButton.GetPreferredSize( false );
	cButton.SetBusy( true, "Saving a long while..." );
	EXPECT_TRUE( cButton.IsBusy() );
	// The size stays the normal label's: the layout doesn't jump
	EXPECT_EQ( cSize.x, cButton.GetPreferredSize( false ).x );
	cButton.SetProgress( 1.7f );
	EXPECT_FLOAT_EQ( 1.0f, cButton.GetProgress() );
	cButton.SetProgress( 0.25f );
	EXPECT_FLOAT_EQ( 0.25f, cButton.GetProgress() );
	cButton.SetProgress( -0.5f );
	EXPECT_FLOAT_EQ( -1.0f, cButton.GetProgress() );
	cButton.SetProgressStyle( Button::PROGRESS_RING );
	cButton.SetProgress( 0.5f );
	cButton.FinishBusy( true );
	EXPECT_FALSE( cButton.IsBusy() );
	EXPECT_LT( cButton.GetProgress(), 0.0f );
}

TEST( VectorImageTest, BusyIndicator )
{
	BusyIndicator cSpin( Rect( 0, 0, 31, 31 ), "s" );
	EXPECT_FALSE( cSpin.IsRunning() );
	cSpin.Start();
	EXPECT_TRUE( cSpin.IsRunning() );
	cSpin.Stop();
	EXPECT_FALSE( cSpin.IsRunning() );
	cSpin.SetIndicatorSize( 24.0f );
	EXPECT_FLOAT_EQ( 24.0f, cSpin.GetPreferredSize( false ).x );
	cSpin.SetIndicatorSize( -2.0f );
	EXPECT_GT( cSpin.GetPreferredSize( false ).x, 0.0f );
}

// The registrar gives an application's icon.svg resource as a vector, at
// the size asked for (skipped where no registrar runs)
TEST( VectorImageTest, RegistrarGivesSVGAppIcons )
{
	const char* pzApp = "/boot/applications/Demos/WidgetGallery";
	struct stat sStat;
	if( stat( pzApp, &sStat ) < 0 )
		return;
	RegistrarManager* pcManager = NULL;
	try
	{
		pcManager = RegistrarManager::Get();
	}
	catch( ... )
	{
		return;
	}
	String cType;
	Image* pcIcon = NULL;
	ASSERT_EQ( 0, pcManager->GetTypeAndIcon( pzApp, Point( 64, 64 ), &cType, &pcIcon ) );
	VectorImage* pcVector = dynamic_cast<VectorImage*>( pcIcon );
	ASSERT_TRUE( pcVector != NULL );
	EXPECT_TRUE( pcVector->IsValid() );
	EXPECT_FLOAT_EQ( 64.0f, pcVector->GetSize().x );
	delete pcIcon;
	// A file with a bitmap icon still gets a BitmapImage, at the size
	pcIcon = NULL;
	ASSERT_EQ( 0, pcManager->GetTypeAndIcon( "/boot/system", Point( 32, 32 ), &cType, &pcIcon ) );
	ASSERT_TRUE( pcIcon != NULL );
	EXPECT_FLOAT_EQ( 32.0f, pcIcon->GetSize().x );
	delete pcIcon;
	pcManager->Put();
}
