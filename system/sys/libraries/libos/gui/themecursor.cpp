/*  libos - the highlevel API library for Pyro
 *  Copyright (C) 2026 The Pyro developers
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#include <math.h>
#include <string.h>
#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include <gui/guidefines.h>
#include <graphics/controllook.h>
#include <graphics/defaultcontrollook.h>
#include <graphics/svgimage.h>
#include <util/application.h>
#include <util/json.h>
#include <util/locker.h>

#include "themecursor.h"

using namespace os;

// As the appserver's cursors.cpp: where themes are, the size without a
// cursors.json, and the largest a pointer can be
static const char* const THEMES_DIR = "/system/config/themes";
static const char* const FALLBACK_THEME = "Pyro";
static const int DEFAULT_SIZE = 24;
static const int MAX_SIZE = 64;

namespace
{
	struct Cursor
	{
		Cursor() : nSize( 0 ) {}
		int nSize;			// 0: no theme has it
		IPoint cHotSpot;
		std::vector<uint8> cPixels;	// B, G, R, A, alpha not premultiplied
	};

	// By "<theme>/<name>", so a new theme draws them again
	Locker g_cLock( "libos_theme_cursors" );
	std::map<std::string, Cursor> g_cCursors;

	// Draw pzName from the theme in cDir; false if it has none
	bool load( const std::string& cDir, const char* pzName, Cursor* psCursor )
	{
		graphics::SVGImage* pcImage = graphics::SVGImage::Load( String( cDir + pzName + ".svg" ) );
		if( pcImage == NULL )
			return false;
		// The size, and the hotspot in the SVG's units
		int nSize = DEFAULT_SIZE;
		float vHotX = 0.0f, vHotY = 0.0f;
		JSON cConfig;
		if( cConfig.Load( String( cDir + "cursors.json" ) ) == 0 && !cConfig.HasError() )
		{
			nSize = cConfig.GetInt32( "size", DEFAULT_SIZE );
			if( cConfig.HasValue( "hotspots" ) )
			{
				JSON cHotSpots = cConfig.GetObject( "hotspots" );
				vHotX = cHotSpots.GetFloat( pzName, 0.0f, 0 );
				vHotY = cHotSpots.GetFloat( pzName, 0.0f, 1 );
			}
		}
		nSize = std::max( 8, std::min( nSize, MAX_SIZE ) );
		psCursor->cPixels.resize( nSize * nSize * 4 );
		const bool bDrawn = pcImage->Rasterise( &psCursor->cPixels[0], nSize, nSize, nSize * 4 );
		// The image is fitted to the square, centred: the hotspot goes the
		// same way
		const Point cImageSize = pcImage->GetSize();
		pcImage->Release();
		if( !bDrawn || cImageSize.x <= 0.0f || cImageSize.y <= 0.0f )
		{
			psCursor->cPixels.clear();
			return false;
		}
		const double vScale = std::min( nSize / cImageSize.x, nSize / cImageSize.y );
		const int nHotX = int( floor( ( nSize - cImageSize.x * vScale ) / 2.0 + vHotX * vScale ) );
		const int nHotY = int( floor( ( nSize - cImageSize.y * vScale ) / 2.0 + vHotY * vScale ) );
		psCursor->cHotSpot = IPoint( std::max( 0, std::min( nHotX, nSize - 1 ) ), std::max( 0, std::min( nHotY, nSize - 1 ) ) );
		psCursor->nSize = nSize;
		return true;
	}
}

bool os_priv::push_theme_cursor( const char* pzName )
{
	Application* pcApp = Application::GetInstance();
	if( pcApp == NULL || pzName == NULL )
		return false;
	// The theme's name from the look, which asks the appserver once
	String cTheme;
	graphics::DefaultControlLook* pcLook = dynamic_cast<graphics::DefaultControlLook*>( graphics::ControlLook::Get() );
	if( pcLook != NULL )
		cTheme = pcLook->GetThemeName();
	if( cTheme == "" || strchr( cTheme.c_str(), '/' ) != NULL )
		cTheme = FALLBACK_THEME;

	Cursor sCursor;
	{
		AutoLocker cLock( &g_cLock );
		const std::string cKey = std::string( cTheme.c_str() ) + "/" + pzName;
		std::map<std::string, Cursor>::iterator i = g_cCursors.find( cKey );
		if( i == g_cCursors.end() )
		{
			Cursor sNew;
			if( !load( std::string( THEMES_DIR ) + "/" + cTheme.c_str() + "/cursors/", pzName, &sNew ) && cTheme != FALLBACK_THEME )
				load( std::string( THEMES_DIR ) + "/" + FALLBACK_THEME + "/cursors/", pzName, &sNew );
			i = g_cCursors.insert( std::make_pair( cKey, sNew ) ).first;
		}
		sCursor = i->second;
	}
	if( sCursor.nSize == 0 )
		return false;
	pcApp->PushCursor( MPTR_RGB32, &sCursor.cPixels[0], sCursor.nSize, sCursor.nSize, sCursor.cHotSpot );
	return true;
}
