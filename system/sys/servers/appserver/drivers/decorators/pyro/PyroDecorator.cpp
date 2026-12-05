/*
 *  "Pyro" Window-Decorator
 *  Copyright (C) 2026 The Pyro developers
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 */

#include "PyroDecorator.h"

#include <layer.h>
#include <swindow.h>
#include <bitmap.h>
#include <ddriver.h>
#include <sprite.h>
#include <config.h>

#include <gui/window.h>
#include <gui/region.h>
#include <gui/fontdefaults.h>
#include <atheos/kdebug.h>

#include <math.h>
#include <string.h>
#include <unistd.h>

#include <map>
#include <algorithm>

#include <pango/pangocairo.h>
#include <pangosupport.h>	// libos's: the Pango lock, font map and options the appserver uses
#include <librsvg/rsvg.h>
#include <librsvg/rsvg-cairo.h>

using namespace os;

/* Sizes, in pixels */
static const int BORDER_SIZE   = 4;	// left, right and bottom border (resize handles)
static const int TITLE_HEIGHT  = 28;
static const int CORNER_SIZE   = 16;	// the diagonal resize area
static const int TOP_RADIUS    = 8;	// rounded corners: all in the border, never the client
static const int BOTTOM_RADIUS = BORDER_SIZE;
static const int ACCENT_HEIGHT = 2;	// the flame line along the active window's top
static const int BUTTON_WIDTH  = 28;
static const int BUTTON_HEIGHT = 20;
static const int BUTTON_GAP    = 2;
static const int BUTTON_MARGIN = 6;	// from the right edge
static const int GLYPH_SIZE    = 12;	// the SVGs' size
static const int TITLE_PADDING = 12;

#define THEMES_DIR "/system/config/themes"

/* Colours */

static Color32_s Blend( const Color32_s& sA, const Color32_s& sB, float vA )
{
	return Color32_s( int( sA.red * vA + sB.red * ( 1.0f - vA ) + 0.5f ),
					  int( sA.green * vA + sB.green * ( 1.0f - vA ) + 0.5f ),
					  int( sA.blue * vA + sB.blue * ( 1.0f - vA ) + 0.5f ), 255 );
}

static float Luma( const Color32_s& sColor )
{
	return ( 0.2126f * sColor.red + 0.7152f * sColor.green + 0.0722f * sColor.blue ) / 255.0f;
}

static void SetColour( cairo_t* psCairo, const Color32_s& sColor )
{
	cairo_set_source_rgb( psCairo, sColor.red / 255.0, sColor.green / 255.0, sColor.blue / 255.0 );
}

/* The theme's gradient pzName, else the fallback's two colours */
static void GetGradient( const char* pzName, const Color32_s& sFallbackFrom, const Color32_s& sFallbackTo,
						 Color32_s* psFrom, Color32_s* psTo )
{
	if( !AppserverConfig::GetInstance()->GetGradient( pzName, psFrom, psTo ) )
	{
		*psFrom = sFallbackFrom;
		*psTo = sFallbackTo;
	}
}

static void SetGradient( cairo_t* psCairo, const Color32_s& sFrom, const Color32_s& sTo,
						 double x0, double y0, double x1, double y1 )
{
	cairo_pattern_t* psPattern = cairo_pattern_create_linear( x0, y0, x1, y1 );
	cairo_pattern_add_color_stop_rgb( psPattern, 0.0, sFrom.red / 255.0, sFrom.green / 255.0, sFrom.blue / 255.0 );
	cairo_pattern_add_color_stop_rgb( psPattern, 1.0, sTo.red / 255.0, sTo.green / 255.0, sTo.blue / 255.0 );
	cairo_set_source( psCairo, psPattern );
	cairo_pattern_destroy( psPattern );
}

/* The title bar's gradient: the theme's, else Photon's blend of the border
   colour towards shine and shadow */
static void GetTitleGradient( bool bActive, Color32_s* psFrom, Color32_s* psTo )
{
	const Color32_s sBorder = get_default_color( bActive ? COL_SEL_WND_BORDER : COL_NORMAL_WND_BORDER );
	GetGradient( bActive ? "title_active" : "title",
				 Blend( get_default_color( COL_SHINE ), sBorder, 0.5f ),
				 Blend( get_default_color( COL_SHADOW ), sBorder, 0.5f ), psFrom, psTo );
}

/* Text and glyphs on the title bar: near-white or near-black, whichever reads
   on it, faded towards the bar when the window is inactive */
static Color32_s GetTitleTextColour( bool bActive )
{
	Color32_s sFrom, sTo;
	GetTitleGradient( bActive, &sFrom, &sTo );
	const Color32_s sMiddle = Blend( sFrom, sTo, 0.5f );
	const Color32_s sText = Luma( sMiddle ) < 0.5f ? Color32_s( 240, 240, 240 ) : Color32_s( 24, 24, 26 );
	return bActive ? sText : Blend( sText, sMiddle, 0.5f );
}

/* The 1 pixel outline round the window: darker than the window on a light
   theme, lighter on a dark one, so it shows against the desktop either way */
static Color32_s GetOutlineColour( bool bActive )
{
	const Color32_s sNormal = get_default_color( COL_NORMAL );
	if( Luma( sNormal ) < 0.5f )
		return Blend( get_default_color( COL_SHINE ), sNormal, bActive ? 0.9f : 0.6f );
	return Blend( get_default_color( COL_SHADOW ), sNormal, bActive ? 0.85f : 0.6f );
}

/* Button glyphs: <theme>/buttons/<name>.svg, rendered once (per file) into
   an alpha mask the size of GLYPH_SIZE */

/* Made on first use (no static constructors in an add-on), under the Pango
   lock, which also keeps librsvg (Pango and cairo inside) to one thread */
static std::map<std::string, cairo_surface_t*>* g_pcGlyphs = NULL;	// NULL: couldn't be loaded

static cairo_surface_t* LoadGlyph( const std::string& cPath )
{
	// access(), not stat(): glibc's stat() is an inline of libc_nonshared.a,
	// which an add-on (-nodefaultlibs) doesn't link
	if( access( cPath.c_str(), R_OK ) != 0 )
		return ( NULL );

	static bool bInitialized = false;
	if( !bInitialized )
	{
		rsvg_init();
		bInitialized = true;
	}

	GError* psError = NULL;
	RsvgHandle* psHandle = rsvg_handle_new_from_file( cPath.c_str(), &psError );
	if( psHandle == NULL )
	{
		dbprintf( "Pyro decorator: could not load %s: %s\n", cPath.c_str(), psError != NULL ? psError->message : "?" );
		if( psError != NULL )
			g_error_free( psError );
		return ( NULL );
	}

	RsvgDimensionData sSize;
	rsvg_handle_get_dimensions( psHandle, &sSize );

	cairo_surface_t* psMask = cairo_image_surface_create( CAIRO_FORMAT_ARGB32, GLYPH_SIZE, GLYPH_SIZE );
	cairo_t* psCairo = cairo_create( psMask );
	if( sSize.width > 0 && sSize.height > 0 )
		cairo_scale( psCairo, double( GLYPH_SIZE ) / sSize.width, double( GLYPH_SIZE ) / sSize.height );
	rsvg_handle_render_cairo( psHandle, psCairo );
	cairo_destroy( psCairo );
	g_object_unref( psHandle );
	return ( psMask );
}

/* The glyph pzName of the current theme, else Pyro's; NULL if neither loads */
static cairo_surface_t* GetGlyph( const char* pzName )
{
	std::string cTheme = AppserverConfig::GetInstance()->GetTheme();
	if( cTheme.empty() )
		cTheme = "Pyro";

	graphics::PangoLocker cLock;
	if( g_pcGlyphs == NULL )
		g_pcGlyphs = new std::map<std::string, cairo_surface_t*>;
	cairo_surface_t* psGlyph = NULL;
	const char* apzThemes[] = { cTheme.c_str(), "Pyro" };
	for( int i = 0; i < 2 && psGlyph == NULL; ++i )
	{
		const std::string cPath = std::string( THEMES_DIR "/" ) + apzThemes[i] + "/buttons/" + pzName + ".svg";
		std::map<std::string, cairo_surface_t*>::iterator j = g_pcGlyphs->find( cPath );
		if( j == g_pcGlyphs->end() )
			j = g_pcGlyphs->insert( std::make_pair( cPath, LoadGlyph( cPath ) ) ).first;
		psGlyph = j->second;
	}
	return ( psGlyph );
}

/* A glyph drawn with cairo, for when the SVG is missing */
static void DrawFallbackGlyph( cairo_t* psCairo, const char* pzName, double x, double y )
{
	cairo_set_line_width( psCairo, 1.4 );
	cairo_set_line_cap( psCairo, CAIRO_LINE_CAP_ROUND );
	if( strcmp( pzName, "close" ) == 0 )
	{
		cairo_move_to( psCairo, x + 2.5, y + 2.5 ); cairo_line_to( psCairo, x + 9.5, y + 9.5 );
		cairo_move_to( psCairo, x + 9.5, y + 2.5 ); cairo_line_to( psCairo, x + 2.5, y + 9.5 );
	}
	else if( strcmp( pzName, "zoom" ) == 0 )
		cairo_rectangle( psCairo, x + 2.5, y + 2.5, 7, 7 );
	else
	{
		cairo_move_to( psCairo, x + 2.5, y + 6.5 ); cairo_line_to( psCairo, x + 9.5, y + 6.5 );
	}
	cairo_stroke( psCairo );
}

static void RoundedRect( cairo_t* psCairo, double x, double y, double w, double h, double r )
{
	cairo_new_sub_path( psCairo );
	cairo_arc( psCairo, x + w - r, y + r, r, -M_PI / 2, 0 );
	cairo_arc( psCairo, x + w - r, y + h - r, r, 0, M_PI / 2 );
	cairo_arc( psCairo, x + r, y + h - r, r, M_PI / 2, M_PI );
	cairo_arc( psCairo, x + r, y + r, r, M_PI, 3 * M_PI / 2 );
	cairo_close_path( psCairo );
}


PyroDecorator::PyroDecorator( Layer* pcLayer, uint32 nWndFlags )
:	WindowDecorator( pcLayer, nWndFlags )
{
	m_nFlags = nWndFlags;

	m_bHasFocus = false;
	m_bCloseState = false;
	m_bZoomState = false;
	m_bMinimizeState = false;
	m_eHoverItem = HIT_NONE;
	m_bSmooth = false;
	m_bOwnsShape = false;

	_CalculateBorderSizes();
}

PyroDecorator::~PyroDecorator()
{
}

void PyroDecorator::_CalculateBorderSizes()
{
	if( m_nFlags & WND_NO_BORDER )
	{
		m_vLeftBorder = m_vRightBorder = m_vTopBorder = m_vBottomBorder = 0;
		return;
	}

	const uint32 nNoTitle = WND_NO_TITLE | WND_NO_CLOSE_BUT | WND_NO_ZOOM_BUT | WND_NO_DEPTH_BUT | WND_NOT_MOVEABLE;
	m_vTopBorder = ( m_nFlags & nNoTitle ) == nNoTitle ? BORDER_SIZE : TITLE_HEIGHT;
	m_vLeftBorder = BORDER_SIZE;
	m_vRightBorder = BORDER_SIZE;
	m_vBottomBorder = BORDER_SIZE;
}

void PyroDecorator::FontChanged()
{
	GetLayer()->Invalidate();
}

void PyroDecorator::SetFlags( uint32 nFlags )
{
	m_nFlags = nFlags;
	_CalculateBorderSizes();
	_Layout();
	_UpdateShape();
	GetLayer()->Invalidate();
}

void PyroDecorator::SetWindowFlags( uint32 nFlags )
{
	m_nFlags = nFlags;
}

Point PyroDecorator::GetMinimumSize()
{
	Point cMinSize( 0.0f, m_vTopBorder + m_vBottomBorder );

	int nButtons = 0;
	if( ( m_nFlags & WND_NO_CLOSE_BUT ) == 0 )
		nButtons++;
	if( ( m_nFlags & WND_NO_ZOOM_BUT ) == 0 )
		nButtons++;
	if( ( m_nFlags & WND_NO_DEPTH_BUT ) == 0 )
		nButtons++;
	if( nButtons > 0 )
		cMinSize.x = BUTTON_MARGIN + nButtons * ( BUTTON_WIDTH + BUTTON_GAP ) + 2 * TOP_RADIUS;
	if( cMinSize.x < m_vLeftBorder + m_vRightBorder + 2 * TOP_RADIUS )
		cMinSize.x = m_vLeftBorder + m_vRightBorder + 2 * TOP_RADIUS;
	return ( cMinSize );
}

Rect PyroDecorator::GetBorderSize()
{
	return ( Rect( m_vLeftBorder, m_vTopBorder, m_vRightBorder, m_vBottomBorder ) );
}

WindowDecorator::hit_item PyroDecorator::HitTest( const Point& cPosition )
{
	if( ( m_nFlags & WND_NOT_RESIZABLE ) != WND_NOT_RESIZABLE )
	{
		const bool bLeft = cPosition.x < CORNER_SIZE;
		const bool bRight = cPosition.x > m_cBounds.right - CORNER_SIZE;

		if( cPosition.y < 3 )
			return ( bLeft ? HIT_SIZE_LT : bRight ? HIT_SIZE_RT : HIT_SIZE_TOP );
		if( cPosition.y > m_cBounds.bottom - BORDER_SIZE )
			return ( bLeft ? HIT_SIZE_LB : bRight ? HIT_SIZE_RB : HIT_SIZE_BOTTOM );
		if( cPosition.y > m_cBounds.bottom - CORNER_SIZE )
		{
			if( cPosition.x < BORDER_SIZE )
				return ( HIT_SIZE_LB );
			if( cPosition.x > m_cBounds.right - BORDER_SIZE )
				return ( HIT_SIZE_RB );
		}
		if( cPosition.x < BORDER_SIZE )
			return ( HIT_SIZE_LEFT );
		if( cPosition.x > m_cBounds.right - BORDER_SIZE )
			return ( HIT_SIZE_RIGHT );
	}

	if( m_cCloseRect.DoIntersect( cPosition ) )
		return ( HIT_CLOSE );
	if( m_cZoomRect.DoIntersect( cPosition ) )
		return ( HIT_ZOOM );
	if( m_cMinimizeRect.DoIntersect( cPosition ) )
		return ( HIT_MINIMIZE );
	if( m_cDragRect.DoIntersect( cPosition ) )
		return ( HIT_DRAG );
	return ( HIT_NONE );
}

void PyroDecorator::SetTitle( const char* pzTitle )
{
	m_cTitle = pzTitle;
	Render( m_cBounds );
}

void PyroDecorator::SetFocusState( bool bHasFocus )
{
	m_bHasFocus = bHasFocus;
	Render( m_cBounds );
}

void PyroDecorator::FrameSized( const Rect& cFrame )
{
	const bool bResized = cFrame.Width() != m_cBounds.Width() || cFrame.Height() != m_cBounds.Height();
	m_cBounds = cFrame.Bounds();
	_Layout();
	if( !bResized )
		return;

	// The buttons and the centred title moved, and the corners: draw the
	// title bar and the bottom border again
	_UpdateShape();
	Layer* pcView = GetLayer();
	pcView->Invalidate( IRect( 0, 0, int( m_cBounds.right ), int( m_vTopBorder ) ) );
	pcView->Invalidate( IRect( 0, int( m_cBounds.bottom - m_vBottomBorder - BOTTOM_RADIUS ),
							   int( m_cBounds.right ), int( m_cBounds.bottom ) ) );
	pcView->Invalidate( IRect( int( m_cBounds.right - m_vRightBorder ), 0, int( m_cBounds.right ), int( m_cBounds.bottom ) ) );
}

void PyroDecorator::_Layout()
{
	float vRight = m_cBounds.right - BUTTON_MARGIN;
	const float vTop = floorf( ( TITLE_HEIGHT - BUTTON_HEIGHT ) / 2 );

	Rect* apcRects[] = { &m_cCloseRect, &m_cZoomRect, &m_cMinimizeRect };
	const uint32 anFlags[] = { WND_NO_CLOSE_BUT, WND_NO_ZOOM_BUT, WND_NO_DEPTH_BUT };
	for( int i = 0; i < 3; ++i )
	{
		Rect& cRect = *apcRects[i];
		if( ( m_nFlags & anFlags[i] ) || m_vTopBorder < TITLE_HEIGHT )
		{
			cRect = Rect( 0, 0, -1, -1 );	// invalid: hits nothing
			continue;
		}
		cRect = Rect( vRight - BUTTON_WIDTH + 1, vTop, vRight, vTop + BUTTON_HEIGHT - 1 );
		vRight = cRect.left - BUTTON_GAP - 1;
	}

	m_cDragRect = Rect( 0, 0, vRight, m_vTopBorder - 1 );
}

/* Rounded corners: the border layer's shape, row by row.  The top corners
   are in the title bar and the bottom ones in the border, so the client view
   is never cut.  When the layer has a backbuffer (it always has, unless
   memory ran out) the server composes the window over what's below it, and
   the pixels the curve passes through are drawn partly transparent: an
   antialiased corner.  Without one a pixel is in or out (its centre inside
   the curve or not): the curve is stepped. */
int PyroDecorator::_TopRadius() const
{
	return ( m_vTopBorder < TOP_RADIUS ? int( m_vTopBorder ) : TOP_RADIUS );
}

/* How much of pixel (x, y) is inside the rounded outline: 0 to FULL_COVERAGE */
int PyroDecorator::_Coverage( int x, int y, int nWidth, int nHeight ) const
{
	if( x < 0 || y < 0 || x >= nWidth || y >= nHeight )
		return ( 0 );

	// Into the corner's square, as if it were the top left one
	int nRadius;
	if( y < _TopRadius() )
		nRadius = _TopRadius();
	else if( y >= nHeight - BOTTOM_RADIUS )
	{
		nRadius = BOTTOM_RADIUS;
		y = nHeight - 1 - y;
	}
	else
		return ( FULL_COVERAGE );
	if( x >= nWidth - nRadius )
		x = nWidth - 1 - x;
	if( x >= nRadius )
		return ( FULL_COVERAGE );

	// 4 x 4 samples against the circle round (nRadius, nRadius)
	int nInside = 0;
	for( int j = 0; j < 4; ++j )
	{
		const double vDy = nRadius - ( y + ( j + 0.5 ) / 4.0 );
		for( int i = 0; i < 4; ++i )
		{
			const double vDx = nRadius - ( x + ( i + 0.5 ) / 4.0 );
			if( vDx * vDx + vDy * vDy <= double( nRadius * nRadius ) )
				nInside++;
		}
	}
	return ( nInside );
}

/* How far row y is cut in at each end: its first pixel covered at least
   nMinCoverage (nWidth for a row outside the window) */
int PyroDecorator::_Inset( int y, int nWidth, int nHeight, int nMinCoverage ) const
{
	if( y < 0 || y >= nHeight )
		return ( nWidth );
	const int nRadius = std::max( _TopRadius(), int( BOTTOM_RADIUS ) );
	for( int x = 0; x < nRadius && x < nWidth; ++x )
	{
		if( _Coverage( x, y, nWidth, nHeight ) >= nMinCoverage )
			return ( x );
	}
	return ( std::min( nRadius, nWidth ) );
}

void PyroDecorator::_UpdateShape()
{
	Layer* pcView = GetLayer();
	const int nWidth = int( m_cBounds.Width() ) + 1;
	const int nHeight = int( m_cBounds.Height() ) + 1;

	m_bSmooth = pcView->CanBlendEdges();	// a backbuffer, and compositing on

	// The window's own corners or mask (os::Window::SetCornerRadius(),
	// SetShapeMask()): the server
	// keeps its shape and edge, so leave both alone
	if( pcView->HasKeptShape() )
	{
		m_bSmooth = false;
		m_bOwnsShape = false;
		return;
	}

	// No frame to round: take back only a shape of ours, not one the window
	// set itself (os::Window::SetShapeRegion())
	if( ( m_nFlags & WND_NO_BORDER ) || nWidth < 2 * TOP_RADIUS || nHeight < _TopRadius() + BOTTOM_RADIUS )
	{
		if( m_bOwnsShape )
		{
			pcView->SetTranslucentRegion( NULL );
			pcView->SetShapeRegion( NULL );
			m_bOwnsShape = false;
		}
		m_bSmooth = false;
		return;
	}

	// The shape: every pixel the window covers at all (smooth), or more
	// than half of (stepped).  The translucent pixels: those it covers
	// only partly.
	const int nShapeCoverage = m_bSmooth ? 1 : HALF_COVERAGE;
	Region* pcShape = new Region();
	Region* pcTranslucent = m_bSmooth ? new Region() : NULL;
	const int nTop = _TopRadius();
	for( int y = 0; y < nHeight; ++y )
	{
		if( y == nTop && nHeight - BOTTOM_RADIUS > nTop )
		{
			pcShape->AddRect( IRect( 0, nTop, nWidth - 1, nHeight - 1 - BOTTOM_RADIUS ) );
			y = nHeight - BOTTOM_RADIUS - 1;
			continue;
		}
		const int nInset = _Inset( y, nWidth, nHeight, nShapeCoverage );
		pcShape->AddRect( IRect( nInset, y, nWidth - 1 - nInset, y ) );
		if( pcTranslucent != NULL )
		{
			const int nFull = _Inset( y, nWidth, nHeight, FULL_COVERAGE );
			if( nFull > nInset )
			{
				pcTranslucent->AddRect( IRect( nInset, y, nFull - 1, y ) );
				pcTranslucent->AddRect( IRect( nWidth - nFull, y, nWidth - 1 - nInset, y ) );
			}
		}
	}
	pcShape->Optimize();
	if( pcTranslucent != NULL )
		pcTranslucent->Optimize();
	pcView->SetShapeRegion( pcShape );		// the layer owns them
	pcView->SetTranslucentRegion( pcTranslucent );
	m_bOwnsShape = true;
}

void PyroDecorator::SetButtonState( uint32 nButton, bool bPushed )
{
	switch( nButton )
	{
		case HIT_CLOSE:
			m_bCloseState = bPushed;
			break;
		case HIT_ZOOM:
			m_bZoomState = bPushed;
			break;
		case HIT_MINIMIZE:
			m_bMinimizeState = bPushed;
			break;
		default:
			return;
	}
	Render( m_cBounds );
}

void PyroDecorator::SetHoverItem( hit_item eItem )
{
	if( eItem == m_eHoverItem )
		return;
	m_eHoverItem = eItem;
	Render( m_cBounds );
}

/* A cairo context on the border layer's bitmap, clipped to what of it may be
   drawn now (the damage while the server updates it, else what's visible),
   as the server's GraphicsCairo makes one.  NULL when nothing can be drawn. */
cairo_t* PyroDecorator::_BeginCairo( cairo_surface_t** ppsSurface )
{
	Layer* pcView = GetLayer();
	SrvBitmap* pcBitmap = pcView->GetBitmap();
	if( pcBitmap == NULL || pcBitmap->m_pRaster == NULL )
		return ( NULL );
	if( pcBitmap->m_eColorSpc != CS_RGB32 && pcBitmap->m_eColorSpc != CS_RGBA32 )
		return ( NULL );	// cairo draws 32 bits a pixel only

	Region* pcReg = pcView->GetRegion();
	if( pcReg == NULL )
		return ( NULL );

	*ppsSurface = cairo_image_surface_create_for_data( pcBitmap->m_pRaster, CAIRO_FORMAT_ARGB32,
													   pcBitmap->m_nWidth, pcBitmap->m_nHeight,
													   pcBitmap->m_nBytesPerLine );
	cairo_t* psCairo = cairo_create( *ppsSurface );

	const Point cTopLeft = pcView->ConvertToBitmap( Point( 0, 0 ) );
	cairo_translate( psCairo, cTopLeft.x, cTopLeft.y );

	ClipRect* pcClip;
	cairo_new_path( psCairo );
	ENUMCLIPLIST( &pcReg->m_cRects, pcClip )
		cairo_rectangle( psCairo, pcClip->m_cBounds.left, pcClip->m_cBounds.top,
						 pcClip->m_cBounds.Width() + 1, pcClip->m_cBounds.Height() + 1 );
	cairo_clip( psCairo );
	pcView->PutRegion( pcReg );

	if( ( pcView->GetWindow() == NULL || pcView->GetWindow()->IsOffScreen() == false ) && pcBitmap == g_pcScreenBitmap )
		SrvSprite::Hide();
	return ( psCairo );
}

void PyroDecorator::_EndCairo( cairo_t* psCairo, cairo_surface_t* psSurface )
{
	Layer* pcView = GetLayer();
	cairo_destroy( psCairo );
	cairo_surface_flush( psSurface );
	cairo_surface_destroy( psSurface );

	if( ( pcView->GetWindow() == NULL || pcView->GetWindow()->IsOffScreen() == false ) && pcView->GetBitmap() == g_pcScreenBitmap )
		SrvSprite::Unhide();
}

/* The outline: the outermost whole pixels of the shape, the steps of the
   corners included, drawn pixel by pixel to follow them (the partly covered
   ones outside them are _DrawSmoothEdge()'s) */
void PyroDecorator::_DrawOutline( cairo_t* psCairo, int nWidth, int nHeight )
{
	SetColour( psCairo, GetOutlineColour( m_bHasFocus ) );
	for( int y = 0; y < nHeight; ++y )
	{
		const int nCoverage = _OutlineCoverage();
		const int nInset = _Inset( y, nWidth, nHeight, nCoverage );
		int nEnd = std::max( _Inset( y - 1, nWidth, nHeight, nCoverage ), _Inset( y + 1, nWidth, nHeight, nCoverage ) ) - 1;
		if( nEnd < nInset )
			nEnd = nInset;
		if( nEnd > nWidth - 1 - nInset )
			nEnd = nWidth - 1 - nInset;
		cairo_rectangle( psCairo, nInset, y, nEnd - nInset + 1, 1 );
		cairo_rectangle( psCairo, nWidth - 1 - nEnd, y, nEnd - nInset + 1, 1 );
	}
	cairo_fill( psCairo );
}

void PyroDecorator::_DrawTitle( cairo_t* psCairo, int nWidth )
{
	const int nTitleHeight = int( m_vTopBorder );

	Color32_s sFrom, sTo;
	GetTitleGradient( m_bHasFocus, &sFrom, &sTo );
	SetGradient( psCairo, sFrom, sTo, 0, 0, 0, nTitleHeight );
	cairo_rectangle( psCairo, 0, 0, nWidth, nTitleHeight );
	cairo_fill( psCairo );

	if( nTitleHeight < TITLE_HEIGHT )
		return;

	// A line between the title bar and the window
	SetColour( psCairo, Blend( GetOutlineColour( m_bHasFocus ), sTo, 0.45f ) );
	cairo_rectangle( psCairo, 0, nTitleHeight - 1, nWidth, 1 );
	cairo_fill( psCairo );

	if( ( m_nFlags & WND_NO_TITLE ) || m_cTitle.empty() )
		return;

	// The title: centred on the window if it fits between the buttons on
	// either side, else from the left, shortened with an ellipsis
	graphics::PangoLocker cLock;
	static PangoContext* s_psContext = NULL;
	static PangoFontDescription* s_psFont = NULL;
	if( s_psContext == NULL )
	{
		s_psContext = graphics::PangoCreateContext();
		const default_font_s* psFont = get_default_font( "Pyro/Window" );
		s_psFont = pango_font_description_new();
		pango_font_description_set_family( s_psFont, psFont != NULL ? psFont->pzFamily : "Inter" );
		pango_font_description_set_weight( s_psFont, PANGO_WEIGHT_SEMIBOLD );
		pango_font_description_set_size( s_psFont, gint( ( psFont != NULL ? psFont->vSize : 8.0f ) * PANGO_SCALE + 0.5f ) );
	}
	graphics::PangoUpdateContext( s_psContext, psCairo );

	PangoLayout* psLayout = pango_layout_new( s_psContext );
	pango_layout_set_font_description( psLayout, s_psFont );
	pango_layout_set_text( psLayout, m_cTitle.c_str(), -1 );
	pango_layout_set_ellipsize( psLayout, PANGO_ELLIPSIZE_END );
	pango_layout_set_single_paragraph_mode( psLayout, TRUE );

	int nTextWidth, nTextHeight;
	pango_layout_get_pixel_size( psLayout, &nTextWidth, &nTextHeight );

	const int nButtonsWidth = nWidth - int( m_cDragRect.right ) - 1;
	const int nCentredRoom = nWidth - 2 * std::max( nButtonsWidth, TITLE_PADDING );
	int x;
	if( nTextWidth <= nCentredRoom )
		x = ( nWidth - nTextWidth ) / 2;
	else
	{
		x = TITLE_PADDING;
		const int nRoom = int( m_cDragRect.right ) - TITLE_PADDING - 4;
		pango_layout_set_width( psLayout, std::max( nRoom, 1 ) * PANGO_SCALE );
	}

	SetColour( psCairo, GetTitleTextColour( m_bHasFocus ) );
	cairo_move_to( psCairo, x, ( nTitleHeight - nTextHeight ) / 2 );
	pango_cairo_show_layout( psCairo, psLayout );
	g_object_unref( psLayout );
}

void PyroDecorator::_DrawButton( cairo_t* psCairo, hit_item eItem, const Rect& cRect, const char* pzGlyph )
{
	if( !cRect.IsValid() )
		return;

	bool bPushed = false;
	switch( eItem )
	{
		case HIT_CLOSE: bPushed = m_bCloseState; break;
		case HIT_ZOOM: bPushed = m_bZoomState; break;
		case HIT_MINIMIZE: bPushed = m_bMinimizeState; break;
		default: break;
	}
	const bool bHover = m_eHoverItem == eItem;
	const bool bClose = eItem == HIT_CLOSE;

	const double x = cRect.left, y = cRect.top;
	const double w = cRect.Width() + 1, h = cRect.Height() + 1;

	Color32_s sGlyph = GetTitleTextColour( m_bHasFocus );

	// The background, only under the mouse or pressed
	if( bHover || bPushed )
	{
		Color32_s sTitleFrom, sTitleTo, sFrom, sTo;
		GetTitleGradient( m_bHasFocus, &sTitleFrom, &sTitleTo );
		const Color32_s sTitle = Blend( sTitleFrom, sTitleTo, 0.5f );
		const Color32_s sTint = Luma( sTitle ) < 0.5f ? Color32_s( 255, 255, 255 ) : Color32_s( 0, 0, 0 );
		if( bClose )
		{
			if( bPushed )
				GetGradient( "close_pressed", Color32_s( 201, 48, 31 ), Color32_s( 173, 38, 23 ), &sFrom, &sTo );
			else
				GetGradient( "close_hover", Color32_s( 240, 85, 63 ), Color32_s( 216, 57, 42 ), &sFrom, &sTo );
			sGlyph = Color32_s( 255, 255, 255 );
		}
		else if( bPushed )
			GetGradient( "button_pressed", Blend( sTint, sTitleFrom, 0.22f ), Blend( sTint, sTitleTo, 0.26f ), &sFrom, &sTo );
		else
			GetGradient( "button_hover", Blend( sTint, sTitleFrom, 0.10f ), Blend( sTint, sTitleTo, 0.14f ), &sFrom, &sTo );

		SetGradient( psCairo, sFrom, sTo, 0, y, 0, y + h );
		RoundedRect( psCairo, x, y, w, h, 5.0 );
		cairo_fill( psCairo );
	}

	// The glyph, centred
	const double gx = floor( x + ( w - GLYPH_SIZE ) / 2 );
	const double gy = floor( y + ( h - GLYPH_SIZE ) / 2 ) + ( bPushed ? 1 : 0 );
	SetColour( psCairo, sGlyph );
	cairo_surface_t* psMask = GetGlyph( pzGlyph );
	if( psMask != NULL )
		cairo_mask_surface( psCairo, psMask, gx, gy );
	else
		DrawFallbackGlyph( psCairo, pzGlyph, gx, gy );
}

void PyroDecorator::Render( const Rect& cUpdateRect )
{
	if( m_nFlags & WND_NO_BORDER )
		return;

	Layer* pcView = GetLayer();
	const Rect cBounds = pcView->GetBounds();
	const int nWidth = int( cBounds.Width() ) + 1;
	const int nHeight = int( cBounds.Height() ) + 1;
	if( nWidth <= 0 || nHeight <= 0 )
		return;

	cairo_surface_t* psSurface = NULL;
	cairo_t* psCairo = _BeginCairo( &psSurface );
	if( psCairo == NULL )
		return;

	// The border round the client view
	SetColour( psCairo, get_default_color( COL_NORMAL ) );
	cairo_rectangle( psCairo, 0, m_vTopBorder, m_vLeftBorder, nHeight - m_vTopBorder );
	cairo_rectangle( psCairo, nWidth - m_vRightBorder, m_vTopBorder, m_vRightBorder, nHeight - m_vTopBorder );
	cairo_rectangle( psCairo, 0, nHeight - m_vBottomBorder, nWidth, m_vBottomBorder );
	cairo_fill( psCairo );

	_DrawTitle( psCairo, nWidth );

	if( m_vTopBorder >= TITLE_HEIGHT )
	{
		_DrawButton( psCairo, HIT_MINIMIZE, m_cMinimizeRect, "minimize" );
		_DrawButton( psCairo, HIT_ZOOM, m_cZoomRect, "zoom" );
		_DrawButton( psCairo, HIT_CLOSE, m_cCloseRect, "close" );
	}

	_DrawOutline( psCairo, nWidth, nHeight );

	// The flame along the active window's top, over the outline
	if( m_bHasFocus && m_vTopBorder >= TITLE_HEIGHT )
	{
		Color32_s sFrom, sTo;
		GetGradient( "accent", get_default_color( COL_SEL_WND_BORDER ), get_default_color( COL_SEL_WND_BORDER ), &sFrom, &sTo );
		SetGradient( psCairo, sFrom, sTo, 0, 0, nWidth, 0 );
		cairo_rectangle( psCairo, 0, 0, nWidth, ACCENT_HEIGHT );
		cairo_fill( psCairo );
	}

	_EndCairo( psCairo, psSurface );

	if( m_bSmooth )
		_DrawSmoothEdge( nWidth, nHeight );
}

/* The partly covered pixels round the corners, straight into the
   backbuffer: the outline's colour (the accent's along the active window's
   top) with the coverage as alpha, not premultiplied, as the server's
   DM_BLEND blends it over the windows below */
void PyroDecorator::_DrawSmoothEdge( int nWidth, int nHeight )
{
	Layer* pcView = GetLayer();
	SrvBitmap* pcBitmap = pcView->GetBitmap();
	if( !pcView->HasBackbuffer() || pcBitmap == NULL || pcBitmap->m_pRaster == NULL ||
		( pcBitmap->m_eColorSpc != CS_RGB32 && pcBitmap->m_eColorSpc != CS_RGBA32 ) )
		return;

	const Color32_s sOutline = GetOutlineColour( m_bHasFocus );
	Color32_s sAccentFrom, sAccentTo;
	const bool bAccent = m_bHasFocus && m_vTopBorder >= TITLE_HEIGHT;
	GetGradient( "accent", get_default_color( COL_SEL_WND_BORDER ), get_default_color( COL_SEL_WND_BORDER ), &sAccentFrom, &sAccentTo );

	const IPoint cTopLeft( pcView->ConvertToBitmap( Point( 0, 0 ) ) );
	for( int y = 0; y < nHeight; ++y )
	{
		const int nInset = _Inset( y, nWidth, nHeight, 1 );
		const int nFull = _Inset( y, nWidth, nHeight, FULL_COVERAGE );
		if( nFull <= nInset )
			continue;
		const int by = cTopLeft.y + y;
		if( by < 0 || by >= pcBitmap->m_nHeight )
			continue;
		uint32* pRow = (uint32*)( pcBitmap->m_pRaster + by * pcBitmap->m_nBytesPerLine );
		for( int i = nInset; i < nFull; ++i )
		{
			const int ax[2] = { i, nWidth - 1 - i };
			for( int k = 0; k < 2; ++k )
			{
				const int x = ax[k];
				const int bx = cTopLeft.x + x;
				if( bx < 0 || bx >= pcBitmap->m_nWidth )
					continue;
				Color32_s sColour = sOutline;
				if( bAccent && y < ACCENT_HEIGHT )
					sColour = Blend( sAccentTo, sAccentFrom, nWidth > 1 ? float( x ) / ( nWidth - 1 ) : 0.0f );
				const uint32 nAlpha = _Coverage( x, y, nWidth, nHeight ) * 255 / FULL_COVERAGE;
				pRow[bx] = ( nAlpha << 24 ) | ( sColour.red << 16 ) | ( sColour.green << 8 ) | sColour.blue;
			}
		}
	}
}

extern "C" int get_api_version()
{
	return ( WNDDECORATOR_APIVERSION );
}

extern "C" WindowDecorator* create_decorator( Layer* pcLayer, uint32 nFlags )
{
	return ( new PyroDecorator( pcLayer, nFlags ) );
}
