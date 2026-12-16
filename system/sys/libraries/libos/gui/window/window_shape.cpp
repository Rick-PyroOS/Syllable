/*  libsyllable.so - the highlevel API library for Syllable
 *  Copyright (C) 1999 - 2001 Kurt Skauen
 *  Copyright (C) 2003 The Syllable Team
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

#include <limits.h>
#include <string.h>
#include <math.h>
#include <assert.h>
#include <stdio.h>

#include <atheos/types.h>

#include <appserver/protocol.h>
#include <util/application.h>
#include <util/message.h>
#include <gui/window.h>
#include <gui/bitmap.h>
#include <gui/menu.h>
#include <gui/textfield.h>
#include <gui/exceptions.h>
#include <macros.h>
#include <gui/desktop.h>
#include <gui/tooltip.h>
#include <util/shortcutkey.h>
#include <graphics/graphics.h>


using namespace os;
#include "window_private.h"


/** 
 * \par Description:
 * \par Note:
 * \par Warning:
 * \return
 * \par Error codes:
 * \since 0.3.7
 * \sa ClearShapeRegion(), os::View::SetShapeRegion()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void Window::SetShapeRegion( const Region & cReg )
{
	m->m_pcTopView->SetShapeRegion( cReg );
}

/** 
 * \par Description:
 * \par Note:
 * \par Warning:
 * \return
 * \par Error codes:
 * \since 0.3.7
 * \sa SetShapeRegion(), os::View::ClearShapeRegion()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void Window::ClearShapeRegion()
{
	m->m_pcTopView->ClearShapeRegion();
}

/** Give the window rounded corners.
 * \par Description:
 *	The appserver cuts the window's corners to quarter circles of the
 *	given radius and keeps them right as the window is resized.  Where
 *	the window has a backbuffer the corners are antialiased: the edge
 *	pixels are blended over whatever is below the window, wallpaper or
 *	other windows.  Without one they are cut a whole pixel at a time.
 *
 *	The window draws as if it were square; there is no need for a
 *	FrameSized() hook or a Region.
 * \par Note:
 *	This replaces any shape set with SetShapeRegion() or SetShapeMask(),
 *	and those replace the corners.  Meant for windows with WND_NO_BORDER;
 *	on a window with a border it rounds the decorator's frame instead.
 * \param nRadius
 *	The corners' radius in pixels, 0 for square corners.
 * \param nCorners
 *	Which corners to round: os::Region::CORNER_ALL, or CORNER_TOP_LEFT
 *	and the others ORed together.  A dock against the bottom of the
 *	screen would round only Region::CORNER_TOP.
 * \sa SetShapeMask(), SetShapeRegion(), os::Region::RoundedRect()
 *****************************************************************************/
void Window::SetCornerRadius( int nRadius, uint32 nCorners )
{
	GRndCornerRadius_s* psCmd = static_cast < GRndCornerRadius_s * >( _AllocRenderCmd( DRC_SET_CORNER_RADIUS, m->m_pcTopView, sizeof( GRndCornerRadius_s ) ) );

	if( psCmd != NULL )
	{
		psCmd->m_nRadius = nRadius > 0 ? nRadius : 0;
		psCmd->m_nCorners = nCorners;
	}
	_PutRenderCmd();
	Flush();
}

/** Shape the window from an image's alpha, with soft edges.
 * \par Description:
 *	The bitmap's alpha channel, at the window's top left, becomes the
 *	window's shape: pixels with no alpha are cut away (the mouse goes to
 *	what is below), fully opaque ones are the window as usual, and those in
 *	between are blended over whatever is below the window.  So an
 *	antialiased circle, ring or any drawn outline gives a window with
 *	smooth edges.  Where the window has no backbuffer the edge is cut at
 *	half alpha instead.
 *
 *	The window draws as usual; only the mask's alpha is used, not its
 *	colours.  Draw the mask with a graphics::GraphicsImage (cleared to
 *	transparent), or load one from a PNG.  The appserver copies the alpha,
 *	so the bitmap can be deleted afterwards.  Unlike SetShapeRegion() the
 *	shape is not sent as rectangles, so it has no size limit.
 * \par Note:
 *	For hit-testing parts of the window, os::Region::FromAlpha() gives
 *	the same shape as a Region.
 * \param pcMask
 *	A CS_RGBA32 bitmap (created with SHARE_FRAMEBUFFER, the default), or
 *	NULL to go back to the window's rectangle.
 * \sa SetCornerRadius(), SetShapeRegion(), os::Region::FromAlpha()
 *****************************************************************************/
void Window::SetShapeMask( const Bitmap* pcMask )
{
	GRndShapeMask_s* psCmd = static_cast < GRndShapeMask_s * >( _AllocRenderCmd( DRC_SET_SHAPE_MASK, m->m_pcTopView, sizeof( GRndShapeMask_s ) ) );

	if( psCmd != NULL )
		psCmd->m_hBitmap = pcMask != NULL ? pcMask->m_hHandle : -1;
	_PutRenderCmd();
	Sync();		// the server has copied the alpha: the caller may delete the bitmap
}
