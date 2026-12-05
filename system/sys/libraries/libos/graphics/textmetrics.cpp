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

using namespace os;
using namespace graphics;

// As Graphics::DrawText() (graphics_base.cpp)
#define ACCEL_INDICATOR "_"

Point graphics::MeasureText( const String& cText, const GFont& cFont, bool bDisplayAccel, double nWidth )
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
