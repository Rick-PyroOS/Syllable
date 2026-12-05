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

// One Pango font map, one lock and one set of font options for the process
// (pangosupport.h)

#include <string.h>
#include <util/locker.h>
#include <gui/fontdefaults.h>

#include "pangosupport.h"

using namespace graphics;

// Made when libos is loaded, before any thread can use Pango
static os::Locker g_cPangoLock( "pango_lock" );
static PangoFontMap* g_psFontMap = NULL;
static cairo_font_options_t* g_psFontOptions = NULL;

void graphics::PangoLock()
{
	g_cPangoLock.Lock();
}

void graphics::PangoUnlock()
{
	g_cPangoLock.Unlock();
}

// The process's font map and font options, made on first use (PangoLock held)
static void _InitPango()
{
	if( g_psFontMap != NULL )
		return;

	g_psFontMap = pango_cairo_font_map_new();
	// Logical pixels: 1 pt = 96/72 px, as the old FontServer measures.  HiDPI
	// scales through the cairo transform, not the resolution.
	pango_cairo_font_map_set_resolution( PANGO_CAIRO_FONT_MAP( g_psFontMap ), 96.0 );

	// The system's hinting, as the old FontServer's (os/gui/fontdefaults.h)
	cairo_hint_style_t eHintStyle;
	switch( DEFAULT_FONT_HINTING )
	{
		case os::FONT_HINTING_NONE:
			eHintStyle = CAIRO_HINT_STYLE_NONE;
			break;
		case os::FONT_HINTING_FULL:
			eHintStyle = CAIRO_HINT_STYLE_FULL;
			break;
		case os::FONT_HINTING_SLIGHT:
		default:
			eHintStyle = CAIRO_HINT_STYLE_SLIGHT;
			break;
	}
	g_psFontOptions = cairo_font_options_create();
	cairo_font_options_set_hint_metrics( g_psFontOptions, CAIRO_HINT_METRICS_ON );
	cairo_font_options_set_hint_style( g_psFontOptions, eHintStyle );
	cairo_font_options_set_antialias( g_psFontOptions, CAIRO_ANTIALIAS_GRAY );
}

PangoContext* graphics::PangoCreateContext()
{
	PangoLocker cLock;

	_InitPango();
	PangoContext* psContext = pango_font_map_create_context( g_psFontMap );
	pango_cairo_context_set_font_options( psContext, g_psFontOptions );
	pango_cairo_context_set_resolution( psContext, 96.0 );
	// Whole-pixel glyph positions, as the hinted metrics are (Pango >= 1.44
	// positions them in subpixels by default)
	pango_context_set_round_glyph_positions( psContext, TRUE );
	return psContext;
}

void graphics::PangoUpdateContext( PangoContext* psContext, cairo_t* psCairo )
{
	PangoLocker cLock;

	// Takes the cairo_t's transform, and merges the target surface's font
	// options under the context's own (which win), so the ones set above stay
	pango_cairo_update_context( psCairo, psContext );
}

PangoFontDescription* graphics::PangoDefaultFont()
{
	const os::default_font_s* psFont = os::get_default_font( DEFAULT_FONT_REGULAR );
	PangoFontDescription* psDesc = pango_font_description_new();

	pango_font_description_set_family( psDesc, psFont->pzFamily );
	// The style name ("Regular", "Bold", "SemiBold", "Italic"...) as Pango's
	// weight and slant, the way fontconfig would match it
	const char* pzStyle = psFont->pzStyle;
	if( strstr( pzStyle, "SemiBold" ) != NULL || strstr( pzStyle, "Semibold" ) != NULL )
		pango_font_description_set_weight( psDesc, PANGO_WEIGHT_SEMIBOLD );
	else if( strstr( pzStyle, "Bold" ) != NULL )
		pango_font_description_set_weight( psDesc, PANGO_WEIGHT_BOLD );
	else if( strstr( pzStyle, "Medium" ) != NULL )
		pango_font_description_set_weight( psDesc, PANGO_WEIGHT_MEDIUM );
	if( strstr( pzStyle, "Italic" ) != NULL )
		pango_font_description_set_style( psDesc, PANGO_STYLE_ITALIC );
	else if( strstr( pzStyle, "Oblique" ) != NULL )
		pango_font_description_set_style( psDesc, PANGO_STYLE_OBLIQUE );
	pango_font_description_set_size( psDesc, (gint)( psFont->vSize * PANGO_SCALE + 0.5f ) );
	return psDesc;
}
