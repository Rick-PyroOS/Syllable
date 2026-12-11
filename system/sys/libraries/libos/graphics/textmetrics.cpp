// Graphics (C)opyright 2026 The Pyro developers
//
// This is free software; you can redistribute it and/or modify it
// under the terms of the GNU General Public License as published by
// the Free Software Foundation; either version 2 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful, but
// WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
// See the GNU General Public License for more details.

#include <pango/pango.h>

#include <graphics/textmetrics.h>
#include <graphics/textlayout.h>

#include "pangosupport.h"

#include <util/locker.h>
#include <map>
#include <string>
#include <tuple>

using namespace os;
using namespace graphics;

// As Graphics::DrawText() (graphics_base.cpp)
#define ACCEL_INDICATOR "_"

// A measure depends only on the text, the font and the width, and making a
// Pango layout (or a context, for the metrics) for each costs milliseconds:
// layouts measure every label on each pass.  So the answers are kept, a few
// thousand of them, emptied when full.
namespace
{
typedef std::tuple<std::string, std::string, bool, double> MeasureKey;
const size_t MAX_CACHED = 4096;
os::Locker g_cCacheLock( "text_metrics_cache" );
std::map<MeasureKey, os::Point> g_cMeasures;
std::map<std::string, os::font_height> g_cHeights;
}

static Point _MeasureText( const String& cText, const GFont& cFont, bool bDisplayAccel, double nWidth );
static void _GetFontHeight( const GFont& cFont, font_height* psHeight );

Point graphics::MeasureText( const String& cText, const GFont& cFont, bool bDisplayAccel, double nWidth )
{
	const MeasureKey cKey( cText.const_str(), cFont.GetDescription().const_str(), bDisplayAccel, nWidth >= 0.0 ? nWidth : -1.0 );
	{
		os::AutoLocker cCacheLock( &g_cCacheLock );
		std::map<MeasureKey, os::Point>::const_iterator i = g_cMeasures.find( cKey );
		if( i != g_cMeasures.end() )
			return i->second;
	}
	const Point cSize = _MeasureText( cText, cFont, bDisplayAccel, nWidth );
	os::AutoLocker cCacheLock( &g_cCacheLock );
	if( g_cMeasures.size() >= MAX_CACHED )
		g_cMeasures.clear();
	g_cMeasures[cKey] = cSize;
	return cSize;
}

static Point _MeasureText( const String& cText, const GFont& cFont, bool bDisplayAccel, double nWidth )
{
	TextLayout cLayout;

	if( bDisplayAccel )
	{
		String cAccel = ACCEL_INDICATOR;
		String cAccelMark;
		cLayout.SetMarkupWithAccel( cText, cAccel, cAccelMark );
	}
	else
		cLayout.SetText( cText );

	// GFont has no copy constructor (a copy would share, and free, the same
	// Pango description): assign instead.  SetFont() takes a non-const one.
	GFont cLayoutFont;
	cLayoutFont = cFont;
	cLayout.SetFont( cLayoutFont );

	// A new layout has no width (Pango's -1): one line
	if( nWidth >= 0.0 )
		cLayout.SetWidth( nWidth );

	return cLayout.GetPixelSize();
}

Point graphics::MeasureText( const String& cText, bool bDisplayAccel, double nWidth )
{
	return MeasureText( cText, GFont(), bDisplayAccel, nWidth );
}

void graphics::GetFontHeight( const GFont& cFont, font_height* psHeight )
{
	const std::string cKey = cFont.GetDescription().const_str();
	{
		os::AutoLocker cCacheLock( &g_cCacheLock );
		std::map<std::string, os::font_height>::const_iterator i = g_cHeights.find( cKey );
		if( i != g_cHeights.end() )
		{
			*psHeight = i->second;
			return;
		}
	}
	_GetFontHeight( cFont, psHeight );
	os::AutoLocker cCacheLock( &g_cCacheLock );
	if( g_cHeights.size() >= MAX_CACHED )
		g_cHeights.clear();
	g_cHeights[cKey] = *psHeight;
}

static void _GetFontHeight( const GFont& cFont, font_height* psHeight )
{
	PangoLocker cLock;

	// The same font map, resolution and font options the text is drawn with
	PangoContext* psContext = PangoCreateContext();
	PangoFontMetrics* psMetrics = pango_context_get_metrics( psContext, cFont.GetPangoFont(), NULL );

	const int nAscent = pango_font_metrics_get_ascent( psMetrics );
	const int nDescent = pango_font_metrics_get_descent( psMetrics );
	const int nLineHeight = pango_font_metrics_get_height( psMetrics );

	psHeight->ascender = PANGO_PIXELS_CEIL( nAscent );
	psHeight->descender = PANGO_PIXELS_CEIL( nDescent );
	psHeight->line_gap = nLineHeight > nAscent + nDescent ? PANGO_PIXELS_CEIL( nLineHeight - nAscent - nDescent ) : 0.0f;

	pango_font_metrics_unref( psMetrics );
	g_object_unref( psContext );
}

void graphics::GetFontHeight( font_height* psHeight )
{
	GetFontHeight( GFont(), psHeight );
}
