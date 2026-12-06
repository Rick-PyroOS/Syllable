/*
 *  The Syllable application server
 *  Copyright (C) 2026 The Pyro developers
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Library General Public License for more details.
 */

#include <math.h>
#include <string.h>
#include <atheos/kdebug.h>
#include <string>
#include <vector>
#include <algorithm>

#include <cairo/cairo.h>
#include <graphics/svgimage.h>
#include <gui/guidefines.h>
#include <util/json.h>
#include <util/locker.h>

#include "cursors.h"
#include "config.h"
#include "ddriver.h"
#include "server.h"

using namespace os;

#define THEMES_DIR "/system/config/themes"
static const char* const FALLBACK_THEME = "Pyro";

static const int DEFAULT_SIZE = 24;		// pixels, when cursors.json has none
static const int MAX_SIZE = 64;			// as WR_PUSH_CURSOR allows

/* The built-in cursors, for when no theme has the SVG */
#include "fallbackcursors.h"

/* The files' names, by cursor_id */
static const char* const g_apzNames[CURSOR_COUNT] =
{
	"default", "text", "pointer", "wait", "move", "not-allowed", "crosshair",
	"resize-ew", "resize-ns", "resize-nwse", "resize-nesw"
};

/* One rasterised cursor */
struct ThemeCursor
{
	ThemeCursor() : m_bTried( false ), m_nSize( 0 ) {}

	bool				m_bTried;	// loaded (or failed to) since the last Flush()
	int					m_nSize;	// 0: the theme has none
	IPoint				m_cHotSpot;
	std::vector<uint8>	m_cPixels;	// m_nSize^2 B, G, R, A, alpha not premultiplied
};

/* Guards g_asCursors.  Held to rasterise (which takes graphics::SVGImage's
   cache lock inside it, never the other way round) and to copy a cursor out;
   never while calling the display driver */
static Locker g_cCursorLock( "theme_cursor_lock" );
static ThemeCursor g_asCursors[CURSOR_COUNT];

/* Draw the theme's eId into psCursor.  The caller holds g_cCursorLock */
static void LoadCursor( cursor_id eId, ThemeCursor* psCursor )
{
	psCursor->m_bTried = true;
	psCursor->m_nSize = 0;
	psCursor->m_cPixels.clear();

	std::string cTheme = AppserverConfig::GetInstance()->GetTheme();
	if( cTheme.empty() || cTheme.find( '/' ) != std::string::npos )
		cTheme = FALLBACK_THEME;

	const char* apzThemes[] = { cTheme.c_str(), FALLBACK_THEME };
	for( int i = 0; i < 2; ++i )
	{
		if( i == 1 && cTheme == FALLBACK_THEME )
			break;
		const std::string cDir = std::string( THEMES_DIR "/" ) + apzThemes[i] + "/cursors/";

		graphics::SVGImage* pcImage = graphics::SVGImage::Load( String( cDir + g_apzNames[eId] + ".svg" ) );
		if( pcImage == NULL )
			continue;

		// The size, and the hotspot in the SVG's units (from its top left)
		int nSize = DEFAULT_SIZE;
		float vHotX = 0.0f, vHotY = 0.0f;
		JSON cConfig;
		if( cConfig.Load( String( cDir + "cursors.json" ) ) == 0 && !cConfig.HasError() )
		{
			nSize = cConfig.GetInt32( "size", DEFAULT_SIZE );
			if( cConfig.HasValue( "hotspots" ) )
			{
				JSON cHotSpots = cConfig.GetObject( "hotspots" );
				vHotX = cHotSpots.GetFloat( g_apzNames[eId], 0.0f, 0 );
				vHotY = cHotSpots.GetFloat( g_apzNames[eId], 0.0f, 1 );
			}
		}
		nSize = std::max( 8, std::min( nSize, MAX_SIZE ) );

		// Rasterise.  SVGImage fits the image to the square, keeping its
		// aspect, centred: the hotspot goes the same way
		cairo_surface_t* psSurface = cairo_image_surface_create( CAIRO_FORMAT_ARGB32, nSize, nSize );
		if( cairo_surface_status( psSurface ) != CAIRO_STATUS_SUCCESS )
		{
			cairo_surface_destroy( psSurface );
			pcImage->Release();
			continue;
		}
		cairo_t* psCairo = cairo_create( psSurface );
		pcImage->Draw( psCairo, Rect( 0, 0, nSize - 1, nSize - 1 ), NULL );
		cairo_destroy( psCairo );
		cairo_surface_flush( psSurface );

		const Point cImageSize = pcImage->GetSize();
		pcImage->Release();
		const double vScale = std::min( nSize / cImageSize.x, nSize / cImageSize.y );
		const double vOffsetX = ( nSize - cImageSize.x * vScale ) / 2.0;
		const double vOffsetY = ( nSize - cImageSize.y * vScale ) / 2.0;
		int nHotX = int( floor( vOffsetX + vHotX * vScale ) );
		int nHotY = int( floor( vOffsetY + vHotY * vScale ) );
		psCursor->m_cHotSpot = IPoint( std::max( 0, std::min( nHotX, nSize - 1 ) ), std::max( 0, std::min( nHotY, nSize - 1 ) ) );

		// cairo's rows, premultiplied, to CS_RGB32's straight alpha (in
		// memory both are B, G, R, A on x86)
		const uint8* pSrc = cairo_image_surface_get_data( psSurface );
		const int nStride = cairo_image_surface_get_stride( psSurface );
		psCursor->m_cPixels.resize( nSize * nSize * 4 );
		for( int y = 0; y < nSize; ++y )
		{
			const uint8* pRow = pSrc + y * nStride;
			uint8* pDst = &psCursor->m_cPixels[y * nSize * 4];
			for( int x = 0; x < nSize * 4; x += 4 )
			{
				const uint32 nAlpha = pRow[x + 3];
				for( int c = 0; c < 3; ++c )
					pDst[x + c] = ( nAlpha == 0 || nAlpha == 255 ) ? pRow[x + c] : uint8( ( pRow[x + c] * 255 + nAlpha / 2 ) / nAlpha );
				pDst[x + 3] = uint8( nAlpha );
			}
		}
		cairo_surface_destroy( psSurface );

		psCursor->m_nSize = nSize;
		dbprintf( "Cursors: %s from %s, %dpx, hotspot %d,%d\n", g_apzNames[eId], cDir.c_str(), nSize,
				  psCursor->m_cHotSpot.x, psCursor->m_cHotSpot.y );
		return;
	}
	dbprintf( "Cursors: %s: no SVG in the %s or %s theme, using the built-in one\n", g_apzNames[eId], cTheme.c_str(), FALLBACK_THEME );
}

/* Show the built-in cursor for eId: the arrow for those with none of their own */
static void ApplyFallback( cursor_id eId )
{
	switch( eId )
	{
		case CURSOR_RESIZE_EW:
			g_pcDispDrv->SetCursorBitmap( MPTR_MONO, IPoint( H_POINTER_WIDTH / 2, H_POINTER_HEIGHT / 2 ), g_anHMouseImg, H_POINTER_WIDTH, H_POINTER_HEIGHT );
			break;
		case CURSOR_RESIZE_NS:
			g_pcDispDrv->SetCursorBitmap( MPTR_MONO, IPoint( V_POINTER_WIDTH / 2, V_POINTER_HEIGHT / 2 ), g_anVMouseImg, V_POINTER_WIDTH, V_POINTER_HEIGHT );
			break;
		case CURSOR_RESIZE_NWSE:
			g_pcDispDrv->SetCursorBitmap( MPTR_MONO, IPoint( DIAG_POINTER_WIDTH / 2, DIAG_POINTER_HEIGHT / 2 ), g_anLTMouseImg, DIAG_POINTER_WIDTH, DIAG_POINTER_HEIGHT );
			break;
		case CURSOR_RESIZE_NESW:
			g_pcDispDrv->SetCursorBitmap( MPTR_MONO, IPoint( DIAG_POINTER_WIDTH / 2, DIAG_POINTER_HEIGHT / 2 ), g_anLBMouseImg, DIAG_POINTER_WIDTH, DIAG_POINTER_HEIGHT );
			break;
		default:
			g_pcDispDrv->SetCursorBitmap( MPTR_RGB32, IPoint( 0, 0 ), g_anMouseImg, POINTER_WIDTH, POINTER_HEIGHT );
			break;
	}
}

void ThemeCursors::Apply( cursor_id eId )
{
	if( g_pcDispDrv == NULL )
		return;
	if( eId < 0 || eId >= CURSOR_COUNT )
		eId = CURSOR_DEFAULT;

	// Copy it out, so the driver is called with no lock of ours held
	std::vector<uint8> cPixels;
	int nSize;
	IPoint cHotSpot;
	{
		AutoLocker cLock( &g_cCursorLock );

		ThemeCursor* psCursor = &g_asCursors[eId];
		if( !psCursor->m_bTried )
			LoadCursor( eId, psCursor );
		nSize = psCursor->m_nSize;
		if( nSize != 0 )
		{
			cPixels = psCursor->m_cPixels;
			cHotSpot = psCursor->m_cHotSpot;
		}
	}

	// SetCursorBitmap() copies the pixels into its own bitmap
	if( nSize != 0 )
		g_pcDispDrv->SetCursorBitmap( MPTR_RGB32, cHotSpot, &cPixels[0], nSize, nSize );
	else
		ApplyFallback( eId );
}

void ThemeCursors::ApplyDefault()
{
	Apply( CURSOR_DEFAULT );
}

void ThemeCursors::Flush()
{
	{
		AutoLocker cLock( &g_cCursorLock );
		for( int i = 0; i < CURSOR_COUNT; ++i )
		{
			g_asCursors[i].m_bTried = false;
			g_asCursors[i].m_nSize = 0;
			g_asCursors[i].m_cPixels.clear();
		}
	}

	// The theme's files may have changed on disk too.  Not under our lock:
	// the SVG cache's lock is only ever taken inside ours, never around it
	graphics::SVGImage::FlushCache();
}
