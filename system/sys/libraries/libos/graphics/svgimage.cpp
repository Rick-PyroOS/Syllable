/*  libos - the highlevel API library for Pyro
 *  Copyright (C) 2026 The Pyro developers
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 *
 *  This library is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Library General Public License for more details.
 *
 *  You should have received a copy of the GNU Library General Public
 *  License along with this library; if not, write to the Free
 *  Software Foundation, Inc., 59 Temple Place - Suite 330, Boston,
 *  MA 02111-1307, USA
 */

#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include <atheos/atomic.h>
#include <graphics/svgimage.h>
#include <graphics/graphics_base.h>
#include <graphics/colour.h>
#include <graphics/fillstyle.h>
#include <graphics/penstyle.h>
#include <graphics/shape.h>
#include <util/locker.h>
#include <gui/image.h>
#include <cairo/cairo.h>

// nanosvg: its parser only (no rasteriser), compiled into this file alone.
// It has no global state, so parses in different threads don't interfere.
#define NANOSVG_IMPLEMENTATION
#include "nanosvg.h"

using namespace graphics;

// Note: Colour, FillStyle, PenStyle and Shape have no copy constructors
// (copying one shares, then double-frees, its private data).  Build them
// in place and use operator= ; never pass or return them by value.

///////////////////////////////////////////////////////////////////////////////
//
// T H E   C A C H E
//
///////////////////////////////////////////////////////////////////////////////

// Path -> image, holding one reference each; NULL records a miss.
//
// Locking: s_cCacheLock guards s_pcCache and nothing else.  It's never held
// while reading or parsing a file, or while calling Release() (which can
// delete), and nothing that takes another lock is called under it, so it is
// always the innermost lock: callers may hold their own locks around Load(),
// but DefaultControlLook doesn't need to.
typedef std::map<std::string, SVGImage*> SVGCache;

static os::Locker s_cCacheLock( "svgimage_cache_lock" );
static SVGCache* s_pcCache = NULL;		// made on first use, never freed

///////////////////////////////////////////////////////////////////////////////
//
// P R I V A T E
//
///////////////////////////////////////////////////////////////////////////////

class SVGImage::Private
{
public:
	Private( NSVGimage* psImage ) : m_psImage( psImage )
	{
		atomic_set( &m_nRefCount, 1 );
	}
	~Private()
	{
		nsvgDelete( m_psImage );
	}

	NSVGimage*	m_psImage;		// read-only once parsed
	atomic_t	m_nRefCount;
};

///////////////////////////////////////////////////////////////////////////////
//
// T H E   C L A S S
//
///////////////////////////////////////////////////////////////////////////////

SVGImage::SVGImage( void* psImage )
{
	m = new Private( static_cast<NSVGimage*>( psImage ) );
}

SVGImage::~SVGImage()
{
	delete m;
}

void SVGImage::AddRef()
{
	atomic_inc( &m->m_nRefCount );
}

void SVGImage::Release()
{
	if( atomic_dec_and_test( &m->m_nRefCount ) )
		delete this;
}

// Parse, or NULL; an image with no size or no shapes counts as a failure
static NSVGimage* parse_checked( NSVGimage* psImage )
{
	if( psImage != NULL && ( psImage->width <= 0.0f || psImage->height <= 0.0f || psImage->shapes == NULL ) )
	{
		nsvgDelete( psImage );
		psImage = NULL;
	}
	return( psImage );
}

SVGImage* SVGImage::Load( const os::String& cPath )
{
	const std::string cKey( cPath.c_str() );

	// 1. Already known (a hit, or a recorded miss)?
	{
		os::AutoLocker cLock( &s_cCacheLock );

		if( s_pcCache == NULL )
			s_pcCache = new SVGCache;
		SVGCache::iterator i = s_pcCache->find( cKey );
		if( i != s_pcCache->end() )
		{
			if( i->second != NULL )
				i->second->AddRef();	// for the caller
			return( i->second );
		}
	}

	// 2. Parse with no lock held: a slow file doesn't stall other windows'
	//    painting.  Two threads may both get here for the same path; the
	//    loser's copy is thrown away below.
	NSVGimage* psParsed = parse_checked( nsvgParseFromFile( cKey.c_str(), "px", 96.0f ) );
	SVGImage* pcNew = ( psParsed != NULL ) ? new SVGImage( psParsed ) : NULL;

	// 3. Insert, unless another thread got there first
	SVGImage* pcResult;
	SVGImage* pcDiscard = NULL;
	{
		os::AutoLocker cLock( &s_cCacheLock );

		SVGCache::iterator i = s_pcCache->find( cKey );
		if( i != s_pcCache->end() )
		{
			pcDiscard = pcNew;
			pcResult = i->second;
		}
		else
		{
			( *s_pcCache )[cKey] = pcNew;	// the cache's reference (or a miss)
			pcResult = pcNew;
		}
		if( pcResult != NULL )
			pcResult->AddRef();				// the caller's reference
	}

	if( pcDiscard != NULL )
		pcDiscard->Release();				// outside the lock: it deletes
	return( pcResult );
}

SVGImage* SVGImage::FromData( const char* pzData, size_t nLen )
{
	if( pzData == NULL || nLen == 0 )
		return( NULL );

	// nsvgParse() writes into its input, and needs it NUL-terminated
	std::vector<char> cText( pzData, pzData + nLen );
	cText.push_back( '\0' );

	NSVGimage* psParsed = parse_checked( nsvgParse( &cText[0], "px", 96.0f ) );
	return( psParsed != NULL ? new SVGImage( psParsed ) : NULL );
}

void SVGImage::FlushCache()
{
	SVGCache cOld;
	{
		os::AutoLocker cLock( &s_cCacheLock );

		if( s_pcCache != NULL )
			s_pcCache->swap( cOld );
	}

	// Outside the lock: a Release() may delete an image
	for( SVGCache::iterator i = cOld.begin(); i != cOld.end(); ++i )
	{
		if( i->second != NULL )
			i->second->Release();
	}
}

os::Point SVGImage::GetSize() const
{
	return( os::Point( m->m_psImage->width, m->m_psImage->height ) );
}

///////////////////////////////////////////////////////////////////////////////
//
// D R A W I N G
//
///////////////////////////////////////////////////////////////////////////////

// Image space -> destination: a uniform scale and an offset
struct SVGMap
{
	double s, x0, y0;

	os::Point operator()( float x, float y ) const
	{
		return( os::Point( x0 + x * s, y0 + y * s ) );
	}
};

// nanosvg's colours are 0xAABBGGRR
static void set_colour( Colour& cOut, unsigned int nColour, double vOpacity, const Colour* pcTint )
{
	const double vAlpha = ( ( nColour >> 24 ) & 0xff ) / 255.0 * vOpacity;

	if( pcTint != NULL )
	{
		cOut.m_nRed = pcTint->m_nRed;
		cOut.m_nGreen = pcTint->m_nGreen;
		cOut.m_nBlue = pcTint->m_nBlue;
		cOut.m_nAlpha = pcTint->m_nAlpha * vAlpha;
	}
	else
	{
		cOut.m_nRed = ( nColour & 0xff ) / 255.0;
		cOut.m_nGreen = ( ( nColour >> 8 ) & 0xff ) / 255.0;
		cOut.m_nBlue = ( ( nColour >> 16 ) & 0xff ) / 255.0;
		cOut.m_nAlpha = vAlpha;
	}
}

// A gradient's xform maps image space to gradient space; the inverse maps
// gradient space (linear: (0,0) to (0,1) is the line; radial: the unit
// circle) back, as nanosvg's own rasteriser uses it.
static void gradient_point( const NSVGgradient* psGrad, float u, float v, float& x, float& y )
{
	const float* t = psGrad->xform;
	double vDet = (double)t[0] * t[3] - (double)t[2] * t[1];
	if( fabs( vDet ) < 1e-12 )
	{
		x = t[4];
		y = t[5];
		return;
	}
	double i0 = t[3] / vDet, i1 = -t[1] / vDet, i2 = -t[2] / vDet, i3 = t[0] / vDet;
	double i4 = ( t[2] * t[5] - t[3] * t[4] ) / vDet;
	double i5 = ( t[1] * t[4] - t[0] * t[5] ) / vDet;
	x = i0 * u + i2 * v + i4;
	y = i1 * u + i3 * v + i5;
}

// A gradient's two end points (linear), or its centre and radius (radial),
// in destination space.  The radial focal point is ignored: it's centred.
static void gradient_geometry( const NSVGpaint& sPaint, const SVGMap& cMap, os::Point& cA, os::Point& cB, double& vRadius )
{
	const NSVGgradient* psGrad = sPaint.gradient;
	float ax, ay, bx, by;

	gradient_point( psGrad, 0.0f, 0.0f, ax, ay );
	if( sPaint.type == NSVG_PAINT_LINEAR_GRADIENT )
		gradient_point( psGrad, 0.0f, 1.0f, bx, by );
	else
		gradient_point( psGrad, 1.0f, 0.0f, bx, by );
	cA = cMap( ax, ay );
	cB = cMap( bx, by );
	vRadius = sqrt( ( bx - ax ) * ( bx - ax ) + ( by - ay ) * ( by - ay ) ) * cMap.s;
}

static void add_stops( FillStyle& cStyle, const NSVGpaint& sPaint, double vOpacity )
{
	const NSVGgradient* psGrad = sPaint.gradient;
	for( int i = 0; i < psGrad->nstops; ++i )
	{
		Colour cStop;
		set_colour( cStop, psGrad->stops[i].color, vOpacity, NULL );
		cStyle.AddColourStop( psGrad->stops[i].offset, cStop );
	}
}

// The pen's join, cap, miter limit and dashes from the shape
static void setup_pen( PenStyle& cPen, const NSVGshape* psShape, const SVGMap& cMap )
{
	switch( psShape->strokeLineJoin )
	{
		case NSVG_JOIN_ROUND:	cPen.SetLineJoin( LINE_JOIN_ROUND ); break;
		case NSVG_JOIN_BEVEL:	cPen.SetLineJoin( LINE_JOIN_BEVEL ); break;
		default:				cPen.SetLineJoin( LINE_JOIN_MITER ); break;
	}
	switch( psShape->strokeLineCap )
	{
		case NSVG_CAP_ROUND:	cPen.SetLineCap( LINE_CAP_ROUND ); break;
		case NSVG_CAP_SQUARE:	cPen.SetLineCap( LINE_CAP_SQUARE ); break;
		default:				cPen.SetLineCap( LINE_CAP_BUTT ); break;
	}
	cPen.SetMiterLimit( psShape->miterLimit );
	if( psShape->strokeDashCount > 0 )
	{
		std::vector<double> cDashes;
		for( int i = 0; i < psShape->strokeDashCount; ++i )
			cDashes.push_back( psShape->strokeDashArray[i] * cMap.s );
		cPen.SetDashes( cDashes, psShape->strokeDashOffset * cMap.s );
	}
}

static bool is_gradient( const NSVGpaint& sPaint )
{
	return( sPaint.type == NSVG_PAINT_LINEAR_GRADIENT || sPaint.type == NSVG_PAINT_RADIAL_GRADIENT );
}

void SVGImage::Draw( Graphics& cGraphics, const os::Rect& cDst ) const
{
	_Draw( cGraphics, cDst, NULL, 1.0 );
}

void SVGImage::Draw( Graphics& cGraphics, const os::Rect& cDst, const Colour& cTint ) const
{
	_Draw( cGraphics, cDst, &cTint, 1.0 );
}

void SVGImage::Draw( Graphics& cGraphics, const os::Rect& cDst, const Colour* pcTint, double vOpacity ) const
{
	if( vOpacity <= 0.0 )
		return;
	_Draw( cGraphics, cDst, pcTint, std::min( vOpacity, 1.0 ) );
}

bool SVGImage::IsMonochrome() const
{
	bool bAny = false;
	for( const NSVGshape* psShape = m->m_psImage->shapes; psShape != NULL; psShape = psShape->next )
	{
		if( !( psShape->flags & NSVG_FLAGS_VISIBLE ) )
			continue;
		const NSVGpaint* apsPaints[2] = { &psShape->fill, &psShape->stroke };
		for( int i = 0; i < 2; ++i )
		{
			if( apsPaints[i]->type == NSVG_PAINT_NONE || apsPaints[i]->type == NSVG_PAINT_UNDEF )
				continue;
			if( i == 1 && psShape->strokeWidth <= 0.0f )
				continue;
			if( apsPaints[i]->type != NSVG_PAINT_COLOR )
				return( false );
			// 0xAABBGGRR: a grey has the same red, green and blue
			const unsigned int c = apsPaints[i]->color;
			if( ( c & 0xff ) != ( ( c >> 8 ) & 0xff ) || ( c & 0xff ) != ( ( c >> 16 ) & 0xff ) )
				return( false );
			bAny = true;
		}
	}
	return( bAny );
}

void SVGImage::_Draw( Graphics& cGraphics, const os::Rect& cDst, const Colour* pcTint, double vAlpha ) const
{
	const NSVGimage* psImage = m->m_psImage;

	// os::Rect is inclusive: it covers Width() + 1 pixels
	const double vW = cDst.Width() + 1.0, vH = cDst.Height() + 1.0;
	if( vW <= 0.0 || vH <= 0.0 )
		return;

	SVGMap cMap;
	cMap.s = std::min( vW / psImage->width, vH / psImage->height );
	cMap.x0 = cDst.left + ( vW - psImage->width * cMap.s ) / 2.0;
	cMap.y0 = cDst.top + ( vH - psImage->height * cMap.s ) / 2.0;

	for( const NSVGshape* psShape = psImage->shapes; psShape != NULL; psShape = psShape->next )
	{
		if( !( psShape->flags & NSVG_FLAGS_VISIBLE ) )
			continue;

		// Every path of the shape, as one Shape (sub-paths), in place
		Shape cPath;
		for( const NSVGpath* psPath = psShape->paths; psPath != NULL; psPath = psPath->next )
		{
			if( psPath->npts < 1 )
				continue;
			const float* p = psPath->pts;
			cPath.MoveTo( cMap( p[0], p[1] ) );
			for( int i = 0; i + 3 < psPath->npts; i += 3 )
			{
				const float* c = &p[i * 2];
				cPath.CurveTo( cMap( c[2], c[3] ), cMap( c[4], c[5] ), cMap( c[6], c[7] ) );
			}
			if( psPath->closed )
				cPath.CloseShape();
		}

		const double vOpacity = psShape->opacity * vAlpha;

		// Fill (the default paint order: fill, then stroke)
		if( psShape->fill.type == NSVG_PAINT_COLOR || ( is_gradient( psShape->fill ) && pcTint != NULL ) )
		{
			Colour cColour;
			set_colour( cColour, psShape->fill.type == NSVG_PAINT_COLOR ? psShape->fill.color : 0xff000000, vOpacity, pcTint );
			FillStyleSolid cFill( cColour );
			cGraphics.SetFillStyle( cFill );
			cGraphics.FillShape( cPath );
		}
		else if( is_gradient( psShape->fill ) )
		{
			os::Point cA, cB;
			double vRadius;
			gradient_geometry( psShape->fill, cMap, cA, cB, vRadius );
			if( psShape->fill.type == NSVG_PAINT_LINEAR_GRADIENT )
			{
				FillStyleLinear cFill( cA, cB );
				add_stops( cFill, psShape->fill, vOpacity );
				cGraphics.SetFillStyle( cFill );
				cGraphics.FillShape( cPath );
			}
			else
			{
				FillStyleRadial cFill( cA, 0.0, cA, vRadius );
				add_stops( cFill, psShape->fill, vOpacity );
				cGraphics.SetFillStyle( cFill );
				cGraphics.FillShape( cPath );
			}
		}

		// Stroke
		if( psShape->stroke.type != NSVG_PAINT_NONE && psShape->stroke.type != NSVG_PAINT_UNDEF && psShape->strokeWidth > 0.0f )
		{
			const double vWidth = psShape->strokeWidth * cMap.s;

			if( psShape->stroke.type == NSVG_PAINT_COLOR || pcTint != NULL )
			{
				Colour cColour;
				set_colour( cColour, psShape->stroke.type == NSVG_PAINT_COLOR ? psShape->stroke.color : 0xff000000, vOpacity, pcTint );
				PenStyle cPen( cColour, vWidth );
				setup_pen( cPen, psShape, cMap );
				cGraphics.SetPen( cPen );
				cGraphics.DrawShape( cPath );
			}
			else if( is_gradient( psShape->stroke ) )
			{
				os::Point cA, cB;
				double vRadius;
				gradient_geometry( psShape->stroke, cMap, cA, cB, vRadius );
				if( psShape->stroke.type == NSVG_PAINT_LINEAR_GRADIENT )
				{
					FillStyleLinear cFill( cA, cB );
					add_stops( cFill, psShape->stroke, vOpacity );
					PenStyle cPen( cFill, vWidth );
					setup_pen( cPen, psShape, cMap );
					cGraphics.SetPen( cPen );
					cGraphics.DrawShape( cPath );
				}
				else
				{
					FillStyleRadial cFill( cA, 0.0, cA, vRadius );
					add_stops( cFill, psShape->stroke, vOpacity );
					PenStyle cPen( cFill, vWidth );
					setup_pen( cPen, psShape, cMap );
					cGraphics.SetPen( cPen );
					cGraphics.DrawShape( cPath );
				}
			}
		}
	}
}

///////////////////////////////////////////////////////////////////////////////
//
// D R A W I N G   W I T H   C A I R O
//
///////////////////////////////////////////////////////////////////////////////

static void cairo_source_colour( cairo_t* psCairo, unsigned int nColour, double vOpacity, const Colour* pcTint )
{
	Colour cColour;
	set_colour( cColour, nColour, vOpacity, pcTint );
	cairo_set_source_rgba( psCairo, cColour.m_nRed, cColour.m_nGreen, cColour.m_nBlue, cColour.m_nAlpha );
}

// Set the source to sPaint (a colour or a gradient); false if it's none
static bool cairo_source_paint( cairo_t* psCairo, const NSVGpaint& sPaint, const SVGMap& cMap, double vOpacity, const Colour* pcTint )
{
	if( sPaint.type == NSVG_PAINT_COLOR || ( is_gradient( sPaint ) && pcTint != NULL ) )
	{
		cairo_source_colour( psCairo, sPaint.type == NSVG_PAINT_COLOR ? sPaint.color : 0xff000000, vOpacity, pcTint );
		return( true );
	}
	if( !is_gradient( sPaint ) )
		return( false );

	os::Point cA, cB;
	double vRadius;
	gradient_geometry( sPaint, cMap, cA, cB, vRadius );
	cairo_pattern_t* psPattern;
	if( sPaint.type == NSVG_PAINT_LINEAR_GRADIENT )
		psPattern = cairo_pattern_create_linear( cA.x, cA.y, cB.x, cB.y );
	else
		psPattern = cairo_pattern_create_radial( cA.x, cA.y, 0.0, cA.x, cA.y, vRadius );

	switch( sPaint.gradient->spread )
	{
		case NSVG_SPREAD_REFLECT:	cairo_pattern_set_extend( psPattern, CAIRO_EXTEND_REFLECT ); break;
		case NSVG_SPREAD_REPEAT:	cairo_pattern_set_extend( psPattern, CAIRO_EXTEND_REPEAT ); break;
		default:					cairo_pattern_set_extend( psPattern, CAIRO_EXTEND_PAD ); break;
	}
	for( int i = 0; i < sPaint.gradient->nstops; ++i )
	{
		Colour cStop;
		set_colour( cStop, sPaint.gradient->stops[i].color, vOpacity, NULL );
		cairo_pattern_add_color_stop_rgba( psPattern, sPaint.gradient->stops[i].offset, cStop.m_nRed, cStop.m_nGreen, cStop.m_nBlue, cStop.m_nAlpha );
	}
	cairo_set_source( psCairo, psPattern );
	cairo_pattern_destroy( psPattern );		// the cairo_t holds its own reference
	return( true );
}

void SVGImage::Draw( cairo_t* psCairo, const os::Rect& cDst, const Colour* pcTint ) const
{
	const NSVGimage* psImage = m->m_psImage;

	const double vW = cDst.Width() + 1.0, vH = cDst.Height() + 1.0;
	if( vW <= 0.0 || vH <= 0.0 )
		return;

	SVGMap cMap;
	cMap.s = std::min( vW / psImage->width, vH / psImage->height );
	cMap.x0 = cDst.left + ( vW - psImage->width * cMap.s ) / 2.0;
	cMap.y0 = cDst.top + ( vH - psImage->height * cMap.s ) / 2.0;

	cairo_save( psCairo );
	for( const NSVGshape* psShape = psImage->shapes; psShape != NULL; psShape = psShape->next )
	{
		if( !( psShape->flags & NSVG_FLAGS_VISIBLE ) )
			continue;

		cairo_new_path( psCairo );
		for( const NSVGpath* psPath = psShape->paths; psPath != NULL; psPath = psPath->next )
		{
			if( psPath->npts < 1 )
				continue;
			const float* p = psPath->pts;
			const os::Point cStart( cMap( p[0], p[1] ) );
			cairo_move_to( psCairo, cStart.x, cStart.y );
			for( int i = 0; i + 3 < psPath->npts; i += 3 )
			{
				const float* c = &p[i * 2];
				const os::Point c1( cMap( c[2], c[3] ) ), c2( cMap( c[4], c[5] ) ), c3( cMap( c[6], c[7] ) );
				cairo_curve_to( psCairo, c1.x, c1.y, c2.x, c2.y, c3.x, c3.y );
			}
			if( psPath->closed )
				cairo_close_path( psCairo );
		}

		const double vOpacity = psShape->opacity;

		cairo_set_fill_rule( psCairo, psShape->fillRule == NSVG_FILLRULE_EVENODD ? CAIRO_FILL_RULE_EVEN_ODD : CAIRO_FILL_RULE_WINDING );
		if( cairo_source_paint( psCairo, psShape->fill, cMap, vOpacity, pcTint ) )
			cairo_fill_preserve( psCairo );

		if( psShape->strokeWidth > 0.0f && cairo_source_paint( psCairo, psShape->stroke, cMap, vOpacity, pcTint ) )
		{
			cairo_set_line_width( psCairo, psShape->strokeWidth * cMap.s );
			switch( psShape->strokeLineJoin )
			{
				case NSVG_JOIN_ROUND:	cairo_set_line_join( psCairo, CAIRO_LINE_JOIN_ROUND ); break;
				case NSVG_JOIN_BEVEL:	cairo_set_line_join( psCairo, CAIRO_LINE_JOIN_BEVEL ); break;
				default:				cairo_set_line_join( psCairo, CAIRO_LINE_JOIN_MITER ); break;
			}
			switch( psShape->strokeLineCap )
			{
				case NSVG_CAP_ROUND:	cairo_set_line_cap( psCairo, CAIRO_LINE_CAP_ROUND ); break;
				case NSVG_CAP_SQUARE:	cairo_set_line_cap( psCairo, CAIRO_LINE_CAP_SQUARE ); break;
				default:				cairo_set_line_cap( psCairo, CAIRO_LINE_CAP_BUTT ); break;
			}
			cairo_set_miter_limit( psCairo, psShape->miterLimit );
			if( psShape->strokeDashCount > 0 )
			{
				double avDashes[8];
				for( int i = 0; i < psShape->strokeDashCount; ++i )
					avDashes[i] = psShape->strokeDashArray[i] * cMap.s;
				cairo_set_dash( psCairo, avDashes, psShape->strokeDashCount, psShape->strokeDashOffset * cMap.s );
			}
			else
				cairo_set_dash( psCairo, NULL, 0, 0.0 );
			cairo_stroke_preserve( psCairo );
		}
	}
	cairo_new_path( psCairo );
	cairo_restore( psCairo );
}

bool SVGImage::Rasterise( uint8* pDst, int nWidth, int nHeight, int nBytesPerRow, const Colour* pcTint ) const
{
	if( pDst == NULL || nWidth <= 0 || nHeight <= 0 || nBytesPerRow < nWidth * 4 )
		return( false );
	cairo_surface_t* psSurface = cairo_image_surface_create( CAIRO_FORMAT_ARGB32, nWidth, nHeight );
	if( cairo_surface_status( psSurface ) != CAIRO_STATUS_SUCCESS )
	{
		cairo_surface_destroy( psSurface );
		return( false );
	}
	cairo_t* psCairo = cairo_create( psSurface );
	Draw( psCairo, os::Rect( 0, 0, nWidth - 1, nHeight - 1 ), pcTint );
	cairo_destroy( psCairo );
	cairo_surface_flush( psSurface );

	// cairo's rows are premultiplied; in memory both are B, G, R, A on x86
	const uint8* pSrc = cairo_image_surface_get_data( psSurface );
	const int nStride = cairo_image_surface_get_stride( psSurface );
	for( int y = 0; y < nHeight; ++y )
	{
		const uint8* pRow = pSrc + y * nStride;
		uint8* pOut = pDst + y * nBytesPerRow;
		for( int x = 0; x < nWidth * 4; x += 4 )
		{
			const uint32 nAlpha = pRow[x + 3];
			for( int c = 0; c < 3; ++c )
				pOut[x + c] = ( nAlpha == 0 || nAlpha == 255 ) ? pRow[x + c] : uint8( std::min( 255u, ( pRow[x + c] * 255u + nAlpha / 2 ) / nAlpha ) );
			pOut[x + 3] = uint8( nAlpha );
		}
	}
	cairo_surface_destroy( psSurface );
	return( true );
}

os::BitmapImage* SVGImage::ToBitmapImage( const os::IPoint& cSize, const Colour* pcTint ) const
{
	if( cSize.x <= 0 || cSize.y <= 0 )
		return( NULL );
	std::vector<uint8> cPixels( cSize.x * cSize.y * 4 );
	if( !Rasterise( &cPixels[0], cSize.x, cSize.y, cSize.x * 4, pcTint ) )
		return( NULL );
	return( new os::BitmapImage( &cPixels[0], cSize, os::CS_RGB32 ) );
}
