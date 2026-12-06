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

#ifndef __F_CURSORS_H__
#define __F_CURSORS_H__

/* The theme's cursors: /system/config/themes/<theme>/cursors/<name>.svg, a
   theme without its own using Pyro's, and their size and hotspots from
   cursors.json beside them.  Each is rasterised once (libos's
   graphics::SVGImage, drawn with cairo) when first used, and again after
   Flush().  With neither theme's file, the built-in bitmaps in
   fallbackcursors.h are used, so the appserver never depends on the files
   being there.

   Threads: the rasterised cursors are guarded by their own lock, which is
   held only to rasterise and to copy one out.  The display driver is called
   with no lock of this module held, so callers keep whatever they hold
   (g_cLayerGate) as they did around DisplayDriver::SetCursorBitmap(). */

enum cursor_id
{
	CURSOR_DEFAULT,
	CURSOR_TEXT,
	CURSOR_POINTER,
	CURSOR_WAIT,
	CURSOR_MOVE,
	CURSOR_NOT_ALLOWED,
	CURSOR_CROSSHAIR,
	CURSOR_RESIZE_EW,		// a window's left and right edges
	CURSOR_RESIZE_NS,		// its top and bottom edges
	CURSOR_RESIZE_NWSE,		// its top-left and bottom-right corners
	CURSOR_RESIZE_NESW,		// its top-right and bottom-left corners
	CURSOR_COUNT
};

namespace ThemeCursors
{
	/* Show the theme's cursor eId, else Pyro's, else the built-in one
	   (fallbackcursors.h; the arrow for a cursor with none of its own) */
	void Apply( cursor_id eId );
	/* Apply( CURSOR_DEFAULT ) */
	void ApplyDefault();
	/* Forget the rasterised cursors (the theme changed); the next Apply()
	   loads them again.  Doesn't change the cursor on screen */
	void Flush();
}

#endif	// __F_CURSORS_H__
