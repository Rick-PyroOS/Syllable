/*  libos - the highlevel API library for Pyro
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

#ifndef	__F_GUI_GEOMETRY_H__
#define	__F_GUI_GEOMETRY_H__

/** \file gui/geometry.h
 * \par Description:
 *	The coordinate systems views convert between.  Point and Rect, with
 *	Rect's placement helpers (CenteredIn(), ClampedTo(), FitIn()...), are
 *	in gui/point.h and gui/rect.h.
 *****************************************************************************/

#include <gui/point.h>
#include <gui/rect.h>

namespace os
{

/** The coordinate systems View::ConvertTo() and View::ConvertFrom() take.
 * \ingroup gui
 *****************************************************************************/
enum coord_space
{
	COORD_PARENT,	///< The parent view's (the view's frame is in these)
	COORD_WINDOW,	///< The window's top view's
	COORD_SCREEN	///< The screen's
};

} // end of namespace os

#endif	// __F_GUI_GEOMETRY_H__
