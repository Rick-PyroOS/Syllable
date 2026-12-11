/*  libos - the highlevel API library for Pyro
 *  Copyright (C) 2026 The Pyro developers
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

// The theme's pointers for libos's views: the SVGs the appserver draws its
// own pointers from, <theme>/cursors/<name>.svg (Pyro's when the theme has
// none), at the size and hotspot cursors.json gives.  Private to libos.

#ifndef __LIBOS_GUI_THEMECURSOR_H__
#define __LIBOS_GUI_THEMECURSOR_H__

namespace os_priv
{

/** Push the theme's pointer pzName ("text", "resize-ew", "resize-ns",
 *  ...) with Application::PushCursor(); PopCursor() it as usual.
 * \return false, pushing nothing, if no theme has it: push a built-in
 *	one then. */
bool push_theme_cursor( const char* pzName );

}

#endif
