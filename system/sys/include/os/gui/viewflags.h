/*  libos - the highlevel API library for Pyro
 *  Copyright (C) 1999 - 2001 Kurt Skauen
 *  Copyright (C) 2003 - 2004 The Syllable Team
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

#ifndef	__F_GUI_VIEWFLAGS_H__
#define	__F_GUI_VIEWFLAGS_H__

/** \file gui/viewflags.h
 * \par Description:
 *	The flags a View is made with (view_flags), how it follows its parent
 *	when the parent is resized (view_resize_flags), and the frame styles
 *	of the old View::DrawFrame().  Moved out of gui/view.h, which still
 *	includes it.
 *****************************************************************************/

namespace os
{

/** \brief Flags controlling a View
 * \ingroup gui
 * \sa os::view_resize_flags, os::View
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/
enum view_flags
{
    WID_FULL_UPDATE_ON_H_RESIZE	= 0x0001,  ///< Cause the entire view to be invalidated if made wider or narrower
    WID_FULL_UPDATE_ON_V_RESIZE	= 0x0002,  ///< Cause the entire view to be invalidated if made higher or lower
    WID_FULL_UPDATE_ON_RESIZE	= 0x0003,  ///< Cause the entire view to be invalidated if resized
    WID_WILL_DRAW		= 0x0004,  ///< Tell the appserver that you want to render stuff to it
    WID_TRANSPARENT		= 0x0008,  ///< Allow the parent view to render in areas covered by this view
    WID_CLEAR_BACKGROUND	= 0x0010,  ///< Automatically clear new areas when windows are moved/resized
    WID_DRAW_ON_CHILDREN	= 0x0020   ///< Setting this flag allows the view to render atop of all its childs
};

/** \brief Flags controlling how to resize/move a view when the parent is resized.
 * \ingroup gui
 * \sa os::view_flags, os::View
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/
enum view_resize_flags
{
    CF_FOLLOW_NONE	= 0x0000, ///< Neither the size nor the position is changed.
    CF_FOLLOW_LEFT	= 0x0001, ///< Left edge follows the parents left edge.
    CF_FOLLOW_RIGHT	= 0x0002, ///< Right edge follows the parents right edge.
    CF_FOLLOW_TOP	= 0x0004, ///< Top edge follows the parents top edge.
    CF_FOLLOW_BOTTOM	= 0x0008, ///< Bottom edge follows the parents bottom edge.
    CF_FOLLOW_ALL	= 0x000F, ///< All edges follows the corresponding edge in the parent
      /**
       * With CF_FOLLOW_LEFT the right edge follows the parent's centre;
       * with CF_FOLLOW_RIGHT the left edge follows the parent's centre.
       */
    CF_FOLLOW_H_MIDDLE	= 0x0010,
      /**
       * With CF_FOLLOW_TOP the bottom edge follows the parent's middle;
       * with CF_FOLLOW_BOTTOM the top edge follows the parent's middle.
       */
    CF_FOLLOW_V_MIDDLE	= 0x0020,
    CF_FOLLOW_MASK	= 0x003f
};

/** The frame styles of the old View::DrawFrame() (the pre-cairo drawing
 *  calls); new code draws frames with graphics::ControlLook. */
enum
{
    FRAME_RECESSED    = 0x000008,
    FRAME_RAISED      = 0x000010,
    FRAME_THIN	      = 0x000020,
    FRAME_WHIDE	      = 0x000040,
    FRAME_ETCHED      = 0x000080,
    FRAME_FLAT	      = 0x000100,
    FRAME_DISABLED    = 0x000200,
    FRAME_KEEP_COLOR  = 0x000300,
    FRAME_TRANSPARENT = 0x010000
};

} // end of namespace os

#endif	// __F_GUI_VIEWFLAGS_H__
