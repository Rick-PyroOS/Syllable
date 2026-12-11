/*  Pyro - The default system fonts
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
 */

#ifndef __F_GUI_FONTDEFAULTS_H__
#define __F_GUI_FONTDEFAULTS_H__

/* The one place the system's default fonts and hinting are set
 * (docs/font-system-audit-2026-12-04.md, section 2 items 3 and 4).
 *
 * The appserver keeps two sets of default fonts, by role name:
 *
 * - "System/..." (libsyllable's DEFAULT_FONT_REGULAR...): what programs built
 *   on libsyllable get, the classic look (DejaVu);
 * - "Pyro/..." (libos's DEFAULT_FONT_REGULAR...): what programs built on libos
 *   get, and libos's Pango text (Inter, JetBrains Mono).  The appserver is
 *   built on libos, so window titles (DEFAULT_FONT_WINDOW) follow this set.
 *
 * Each library's gui/font.h names its own set as DEFAULT_FONT_*, so
 * get_default_font( DEFAULT_FONT_REGULAR ) gives each its own.  Users of this
 * table:
 *
 * - the appserver's settings, for a new installation and when no settings
 *   file exists: both sets (server/config.cpp);
 * - the old FontServer's FreeType hinting (server/sfont.cpp);
 * - libos's Pango contexts and default font: GFont(), TextLayout, the
 *   appserver's graphics:: text (libraries/libos/graphics/pangosupport.cpp);
 * - the Font preferences' "Default" button, which is a libsyllable program
 *   (so it edits the System set) and includes this file by path.  So this
 *   file uses only <gui/font.h>'s flags, which both libraries share.
 *
 * The Pyro set's families are also the first choices of fontconfig's generic
 * families (system-ui, sans-serif, monospace) in system/other/fonts/pyro.conf:
 * change them together.  fontconfig's own default hinting (its conf.d's
 * 10-hinting-slight.conf) matches DEFAULT_FONT_HINTING, for cairo and Pango
 * code that doesn't use libos's contexts.  The fonts themselves are installed
 * by system/other/fonts/CMakeLists.txt.
 */

#include <string.h>
#include <gui/font.h>

namespace os
{
#if 0
} // Fool Emacs auto-indent
#endif

/** One of the system's default fonts (DEFAULT_FONT_REGULAR...) */
struct default_font_s
{
	const char*	pzConfigName;	/* DEFAULT_FONT_REGULAR, ... */
	const char*	pzFamily;
	const char*	pzStyle;
	uint32		nFlags;		/* FPF_SYSTEM | FPF_SMOOTHED, ... */
	float		vSize;		/* points (at 96 DPI) */
};

/* Both sets, by role name (not the DEFAULT_FONT_* macros, which name only the
   including library's set) */
static const default_font_s g_asDefaultFonts[] =
{
	/* libsyllable's programs: the classic DejaVu set */
	{ "System/Regular",    "DejaVu Sans",      "Book",      FPF_SYSTEM | FPF_SMOOTHED,                  8.5f },
	{ "System/Bold",       "DejaVu Sans",      "Bold",      FPF_SYSTEM | FPF_SMOOTHED,                  8.0f },
	{ "System/Fixed",      "DejaVu Sans Mono", "Book",      FPF_SYSTEM | FPF_SMOOTHED | FPF_MONOSPACED, 8.5f },
	{ "System/Window",     "DejaVu Sans",      "Condensed", FPF_SYSTEM | FPF_SMOOTHED,                  8.0f },
	{ "System/ToolWindow", "DejaVu Sans",      "Condensed", FPF_SYSTEM | FPF_SMOOTHED,                  7.0f },

	/* libos's programs and Pango text, and window titles: Inter (UI),
	   JetBrains Mono (fixed); both SIL OFL 1.1 */
	{ "Pyro/Regular",      "Inter",            "Regular",   FPF_SYSTEM | FPF_SMOOTHED,                  8.5f },
	{ "Pyro/Bold",         "Inter",            "Bold",      FPF_SYSTEM | FPF_SMOOTHED,                  8.5f },
	{ "Pyro/Fixed",        "JetBrains Mono",   "Regular",   FPF_SYSTEM | FPF_SMOOTHED | FPF_MONOSPACED, 8.5f },
	{ "Pyro/Window",       "Inter",            "SemiBold",  FPF_SYSTEM | FPF_SMOOTHED,                  8.0f },
	{ "Pyro/ToolWindow",   "Inter",            "Regular",   FPF_SYSTEM | FPF_SMOOTHED,                  7.0f }
};

#define DEFAULT_FONT_COUNT ( sizeof( os::g_asDefaultFonts ) / sizeof( os::g_asDefaultFonts[0] ) )

/** The default font named pzConfigName ("System/Regular", "Pyro/Regular",
    DEFAULT_FONT_REGULAR...), or NULL */
inline const default_font_s* get_default_font( const char* pzConfigName )
{
	for( unsigned int i = 0; i < DEFAULT_FONT_COUNT; ++i )
	{
		if( strcmp( g_asDefaultFonts[i].pzConfigName, pzConfigName ) == 0 )
			return &g_asDefaultFonts[i];
	}
	return NULL;
}

/** Outline hinting, as fontconfig's hintstyle and cairo's hint style name it */
enum font_hinting_e
{
	FONT_HINTING_NONE,	/* FT_LOAD_NO_HINTING, CAIRO_HINT_STYLE_NONE */
	FONT_HINTING_SLIGHT,	/* FT_LOAD_TARGET_LIGHT, CAIRO_HINT_STYLE_SLIGHT: vertical only */
	FONT_HINTING_FULL	/* FT_LOAD_TARGET_NORMAL, CAIRO_HINT_STYLE_FULL */
};

/** The hinting both text engines use: the old FontServer (FreeType) and
    Pango/cairo.  Slight keeps the glyph shapes and widths of the design and
    snaps only heights to the pixel grid.  Metrics are hinted (whole pixels)
    in both. */
#define DEFAULT_FONT_HINTING os::FONT_HINTING_SLIGHT

} // end of namespace

#endif	/* __F_GUI_FONTDEFAULTS_H__ */
