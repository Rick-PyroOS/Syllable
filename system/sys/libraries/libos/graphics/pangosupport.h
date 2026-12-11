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

#ifndef __GRAPHICS_PANGOSUPPORT_H_
#define __GRAPHICS_PANGOSUPPORT_H_

// Not a public header: libos's graphics/ sources and the appserver's
// graphics_cairo.cpp use it, so that every Pango context in a process is made
// and set up the same way (docs/cairo-branch-upgrade-audit-2026-11-15.md
// sections 3.3 and 3.5).
//
// - One Pango font map per process (pango_cairo_font_map_new()), not Pango's
//   per-thread default map: every thread shares one fontconfig setup and
//   font cache, and a context or layout made in one thread can be used in
//   another.
// - Pango, the font map, and every PangoContext and PangoLayout made from it
//   are not thread-safe, so all Pango calls are made with PangoLock held.  It
//   is recursive.
// - Every context has the same font options (the system's hinting,
//   DEFAULT_FONT_HINTING in os/gui/fontdefaults.h, as the old FontServer
//   uses; hinted metrics; grey anti-aliasing), 96 DPI, and rounded glyph
//   positions, so text measures the same where a TextLayout measures it and
//   where it is drawn.

#include <pango/pangocairo.h>

namespace graphics
{

// A new description of the default font where none is given (GFont(), the
// appserver's text): the system's regular font, DEFAULT_FONT_REGULAR in
// os/gui/fontdefaults.h.  The caller pango_font_description_free()s it.
PangoFontDescription* PangoDefaultFont();

void PangoLock();
void PangoUnlock();

// Holds PangoLock for its life
class PangoLocker
{
public:
	PangoLocker() { PangoLock(); }
	~PangoLocker() { PangoUnlock(); }
private:
	PangoLocker( const PangoLocker& );
	PangoLocker& operator=( const PangoLocker& );
};

// A new context on the process's font map, set up as above.  The caller
// holds PangoLock, and g_object_unref()s it.
PangoContext* PangoCreateContext();

// Before a context (or a layout made from it) is used with a cairo_t other
// than the last one: takes the cairo_t's transform and target into the
// context, keeping the font options.  The caller holds PangoLock.
void PangoUpdateContext( PangoContext* psContext, cairo_t* psCairo );

} // End of namespace

#endif
