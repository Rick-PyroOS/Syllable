/*
 * Radial: a pie menu as a ring-shaped window, for testing the appserver's
 * soft-edged window shapes.  The window's shape comes from an alpha mask
 * (os::Window::SetShapeMask()): a ring of items round a hub, the gap between
 * them cut away, so the mouse and whatever is below show through.  Each item
 * is a slice of the ring (os::Region::Sector()), hit-tested with
 * Region::Contains().
 *
 * Hover an item to light it, click it to pick it (shown on the hub).  Drag
 * the hub to move the menu.  Right click or Escape quits.
 */

#include <math.h>
#include <stdio.h>

#include <gui/bitmap.h>
#include <gui/region.h>
#include <gui/view.h>
#include <gui/window.h>
#include <graphics/graphics.h>
#include <util/application.h>
#include <util/message.h>

using namespace os;
using namespace graphics;

enum { SIZE = 260 };
static const float RING_INNER = 0.34f;		// the ring's hole, as a fraction of its size
static const float HUB = 0.25f;			// the hub in the middle

static const char* g_apzItems[] = { "Open", "Copy", "Paste", "Rename", "Delete", "Share", "Info", "Close" };
enum { ITEM_COUNT = sizeof( g_apzItems ) / sizeof( g_apzItems[0] ) };

/* How much of pixel (x, y) the ring and hub cover, 0 to 255, from 4 x 4 samples */
static uint8 coverage( int x, int y )
{
	const double vR = SIZE / 2.0;
	int nInside = 0;

	for( int j = 0; j < 4; ++j )
	{
		for( int i = 0; i < 4; ++i )
		{
			const double vDx = ( x + ( i + 0.5 ) / 4.0 - vR ) / vR;
			const double vDy = ( y + ( j + 0.5 ) / 4.0 - vR ) / vR;
			const double vD = sqrt( vDx * vDx + vDy * vDy );
			if( ( vD <= 1.0 && vD >= RING_INNER ) || vD <= HUB )
				nInside++;
		}
	}
	return ( nInside * 255 / 16 );
}

/* The window's shape: an alpha mask, the ring with soft edges */
static Bitmap *make_mask()
{
	Bitmap *pcMask = new Bitmap( SIZE, SIZE, CS_RGBA32 );
	uint8 *pRaster = pcMask->LockRaster();

	for( int y = 0; y < SIZE; ++y )
	{
		uint32 *pRow = reinterpret_cast < uint32 * >( pRaster + y * pcMask->GetBytesPerRow() );
		for( int x = 0; x < SIZE; ++x )
			pRow[x] = uint32( coverage( x, y ) ) << 24;	// only the alpha counts
	}
	return ( pcMask );
}

static Color32_s mix( const Color32_s & a, const Color32_s & b, float v )
{
	return ( Color32_s( int ( a.red + ( b.red - a.red ) * v ), int ( a.green + ( b.green - a.green ) * v ),
			    int ( a.blue + ( b.blue - a.blue ) * v ), 255 ) );
}

class RadialView : public View
{
public:
	RadialView( const Rect & cFrame ) : View( cFrame, "radial_view", CF_FOLLOW_ALL, WID_WILL_DRAW )
	{
		const IRect cBounds( 0, 0, SIZE - 1, SIZE - 1 );
		const float vStep = 360.0f / ITEM_COUNT;

		// Item 0 straight up, the rest clockwise
		for( int i = 0; i < ITEM_COUNT; ++i )
			m_acItems[i] = Region::Sector( cBounds, i * vStep - vStep / 2, i * vStep + vStep / 2, RING_INNER );
		m_cHub = Region::Ellipse( IRect( int ( SIZE / 2 * ( 1 - HUB ) ), int ( SIZE / 2 * ( 1 - HUB ) ),
						 int ( SIZE / 2 * ( 1 + HUB ) ) - 1, int ( SIZE / 2 * ( 1 + HUB ) ) - 1 ) );
		m_nHover = -1;
		m_nPicked = -1;
		m_bDragging = false;
	}

	void AttachedToWindow()
	{
		MakeFocus( true );
	}

	int ItemAt( const Point & cPos ) const
	{
		for( int i = 0; i < ITEM_COUNT; ++i )
		{
			if( m_acItems[i].Contains( cPos ) )
				return ( i );
		}
		return ( -1 );
	}

	// Colour from a Color32_s, in place (Colour has no copy constructor)
	static void set_colour( Colour & cOut, const Color32_s & sIn )
	{
		cOut.m_nRed = sIn.red / 255.0;
		cOut.m_nGreen = sIn.green / 255.0;
		cOut.m_nBlue = sIn.blue / 255.0;
		cOut.m_nAlpha = 1.0;
	}

	void FillShapeIn( Graphics & cGraphics, const Shape & cShape, const Color32_s & sColour )
	{
		Colour cColour;
		set_colour( cColour, sColour );
		FillStyleSolid cFill( cColour );
		cGraphics.SetFillStyle( cFill );
		cGraphics.FillShape( cShape );
	}

	// The label centred on cCentre, laid out by the appserver (no
	// GetStringWidth() round trips)
	void DrawCentred( Graphics & cGraphics, const String & cText, const Point & cCentre, const Color32_s & sColour )
	{
		Colour cColour;
		set_colour( cColour, sColour );
		PenStyle cPen( cColour );
		cGraphics.SetPen( cPen );
		const Rect cBox( cCentre.x - 50, cCentre.y - 12, cCentre.x + 50, cCentre.y + 12 );
		cGraphics.DrawText( cBox, cText, TEXTLAYOUT_ALIGN_CENTER, false, TEXTLAYOUT_ALIGN_MIDDLE );
	}

	// Old-API Paint(): nothing, it's all drawn below
	void Paint( const Rect & cUpdateRect )
	{
	}

	// One filled shape per item (an annular sector) and one for the hub,
	// instead of a FillRect() per row of each item's region: the appserver
	// clips each command against the ring-shaped window, so hundreds of
	// row fills cost hundreds of clip passes
	void Paint( const Rect & cUpdateRect, Graphics & cGraphics )
	{
		// A shade off the window colour, so the ring reads over other windows
		const Color32_s sBase = mix( get_default_color( COL_NORMAL ), get_default_color( COL_SHADOW ), 0.12f );
		const Color32_s sAlt = mix( get_default_color( COL_NORMAL ), get_default_color( COL_SHADOW ), 0.20f );
		const Color32_s sHover = get_default_color( COL_SELECTION );
		const Color32_s sText = get_default_color( COL_TEXT );
		const Color32_s sHoverText = get_default_color( COL_SELECTION_TEXT );
		const Color32_s sHub = mix( get_default_color( COL_NORMAL ), get_default_color( COL_SHADOW ), 0.32f );

		// Everything first, so the soft edge's pixels have the ring's colour
		{
			Colour cColour;
			set_colour( cColour, sBase );
			FillStyleSolid cFill( cColour );
			cGraphics.SetFillStyle( cFill );
			cGraphics.FillRectangle( GetBounds() );
		}

		const double vStep = 2 * M_PI / ITEM_COUNT;
		const double vMid = SIZE / 2.0;
		const Point cCentre( vMid, vMid );
		const double vOuter = vMid;
		const double vInner = vMid * RING_INNER;
		const double vLabel = vMid * ( 1 + RING_INNER ) / 2;	// half way across the ring
		for( int i = 0; i < ITEM_COUNT; ++i )
		{
			if( !cUpdateRect.DoIntersect( Rect( m_acItems[i].GetBounds() ) ) )
				continue;
			// Item 0 straight up, the rest clockwise (cairo's angles: 0
			// along +x, clockwise on the screen)
			const double vAngle = i * vStep - M_PI / 2;
			const double a1 = vAngle - vStep / 2, a2 = vAngle + vStep / 2;
			Shape cSector;
			cSector.MoveTo( Point( vMid + cos( a1 ) * vInner, vMid + sin( a1 ) * vInner ) );
			cSector.Arc( cCentre, vOuter, a1, a2 );
			cSector.NegativeArc( cCentre, vInner, a2, a1 );
			cSector.CloseShape();

			const Color32_s sFill = i == m_nHover ? sHover : ( i % 2 ? sAlt : sBase );
			FillShapeIn( cGraphics, cSector, sFill );
			DrawCentred( cGraphics, g_apzItems[i], Point( vMid + cos( vAngle ) * vLabel, vMid + sin( vAngle ) * vLabel ),
				     i == m_nHover ? sHoverText : sText );
		}

		Shape cHub;
		cHub.Arc( cCentre, vMid * HUB, 0, 2 * M_PI );
		cHub.CloseShape();
		FillShapeIn( cGraphics, cHub, sHub );
		DrawCentred( cGraphics, m_nPicked >= 0 ? g_apzItems[m_nPicked] : "Radial", cCentre, sText );
	}

	// Repaint only an item (and what changed in the hub), not the ring
	void InvalidateItem( int nItem )
	{
		if( nItem >= 0 && nItem < ITEM_COUNT )
			Invalidate( Rect( m_acItems[nItem].GetBounds() ) );
	}

	void MouseMove( const Point & cNewPos, int nCode, uint32 nButtons, Message * pcData )
	{
		if( m_bDragging )
		{
			GetWindow()->MoveBy( cNewPos - m_cGrab );
			GetWindow()->Flush();
			return;
		}
		const int nHover = nCode == MOUSE_EXITED ? -1 : ItemAt( cNewPos );
		if( nHover != m_nHover )
		{
			InvalidateItem( m_nHover );
			InvalidateItem( nHover );
			m_nHover = nHover;
			Flush();
		}
	}

	void MouseDown( const Point & cPosition, uint32 nButtons )
	{
		if( nButtons == 2 )
		{
			Application::GetInstance()->PostMessage( M_QUIT );
			return;
		}
		MakeFocus( true );
		if( m_cHub.Contains( cPosition ) )
		{
			m_bDragging = true;
			m_cGrab = cPosition;
			return;
		}
		const int nItem = ItemAt( cPosition );
		if( nItem >= 0 )
		{
			m_nPicked = nItem;
			printf( "Radial: %s\n", g_apzItems[nItem] );
			Invalidate( Rect( m_cHub.GetBounds() ) );
			Flush();
		}
	}

	void MouseUp( const Point & cPosition, uint32 nButtons, Message * pcData )
	{
		m_bDragging = false;
	}

	void KeyDown( const char *pzString, const char *pzRawString, uint32 nQualifiers )
	{
		if( pzString[0] == 27 )
			Application::GetInstance()->PostMessage( M_QUIT );
	}

private:
	Region m_acItems[ITEM_COUNT];
	Region m_cHub;
	int m_nHover;
	int m_nPicked;
	bool m_bDragging;
	Point m_cGrab;
};

class RadialWindow : public Window
{
public:
	RadialWindow( const Rect & cFrame ) : Window( cFrame, "radial", "Radial", WND_NO_BORDER )
	{
		AddChild( new RadialView( GetBounds() ) );

		// The appserver keeps the shape and its soft edge; it copies the
		// alpha, so the mask can go
		Bitmap *pcMask = make_mask();
		SetShapeMask( pcMask );
		delete pcMask;
	}

	bool OkToQuit()
	{
		Application::GetInstance()->PostMessage( M_QUIT );
		return false;
	}
};

int main()
{
	Application *pcApp = new Application( "application/x-vnd.pyro-Radial" );

	RadialWindow *pcWindow = new RadialWindow( Rect( 380, 250, 380 + SIZE - 1, 250 + SIZE - 1 ) );

	pcWindow->Show();
	pcWindow->MakeFocus();
	pcApp->Run();
	return 0;
}
