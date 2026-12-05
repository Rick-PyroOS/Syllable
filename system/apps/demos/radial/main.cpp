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
#include <util/application.h>
#include <util/message.h>

using namespace os;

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

	void FillRegion( const Region & cReg, const Color32_s & sColour )
	{
		ClipRect *pcClip;
		ENUMCLIPLIST( &cReg.m_cRects, pcClip )
			FillRect( Rect( pcClip->m_cBounds ), sColour );
	}

	void DrawCentred( const String & cText, const Point & cCentre, const Color32_s & sColour, const Color32_s & sBackground )
	{
		font_height sHeight;
		GetFontHeight( &sHeight );
		SetFgColor( sColour );
		SetBgColor( sBackground );
		DrawString( Point( cCentre.x - GetStringWidth( cText ) / 2,
				   cCentre.y + ( sHeight.ascender - sHeight.descender ) / 2 ), cText );
	}

	void Paint( const Rect & cUpdateRect )
	{
		// A shade off the window colour, so the ring reads over other windows
		const Color32_s sBase = mix( get_default_color( COL_NORMAL ), get_default_color( COL_SHADOW ), 0.12f );
		const Color32_s sAlt = mix( get_default_color( COL_NORMAL ), get_default_color( COL_SHADOW ), 0.20f );
		const Color32_s sHover = get_default_color( COL_SELECTION );
		const Color32_s sText = get_default_color( COL_TEXT );
		const Color32_s sHoverText = get_default_color( COL_SELECTION_TEXT );
		const Color32_s sHub = mix( get_default_color( COL_NORMAL ), get_default_color( COL_SHADOW ), 0.32f );

		// Everything first, so the soft edge's pixels have the ring's colour
		FillRect( GetBounds(), sBase );

		const float vStep = 360.0f / ITEM_COUNT;
		const double vMid = SIZE / 2.0;
		const double vLabel = vMid * ( 1 + RING_INNER ) / 2;	// half way across the ring
		for( int i = 0; i < ITEM_COUNT; ++i )
		{
			const Color32_s sFill = i == m_nHover ? sHover : ( i % 2 ? sAlt : sBase );
			FillRegion( m_acItems[i], sFill );
			const double vAngle = i * vStep * M_PI / 180.0;
			DrawCentred( g_apzItems[i], Point( vMid + sin( vAngle ) * vLabel, vMid - cos( vAngle ) * vLabel ),
				     i == m_nHover ? sHoverText : sText, sFill );
		}

		FillRegion( m_cHub, sHub );
		DrawCentred( m_nPicked >= 0 ? g_apzItems[m_nPicked] : "Radial", Point( vMid, vMid ), sText, sHub );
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
			m_nHover = nHover;
			Invalidate();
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
			Invalidate();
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
