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

#include <algorithm>
#include <cmath>
#include <string.h>
#include <stdio.h>
#include <atheos/types.h>

#include <gui/window.h>
#include <gui/view.h>
#include <gui/scrollbar.h>
#include <util/application.h>
#include <util/message.h>
#include <util/string.h>
#include <atheos/time.h>
#include <gui/stringview.h>
#include <gui/font.h>
#include <gui/bitmap.h>
#include <gui/tooltip.h>
#include <appserver/protocol.h>
#include <util/appserverconfig.h>
#include <macros.h>
#include <util/locker.h>

#include <map>
#include <memory>
#include <gui/animate.h>
#include <string>

using namespace os;
#include "view_private.h"



/** Add a rectangle to the damage list.
 * \par Description:
 *	To avoid rendering the whole view when a new area is made
 *	visible, the appserver maintain a damage list containing
 *	areas made visible since the last paint message was sendt
 *	to the view. When the View respond to the paint message
 *	the appserver will clip the rendering to the damage list
 *	to avoid rendering any pixels that are still intact.
 *	By calling Invalidate() you can force an area
 *	into the damage list, and make the appserver send a
 *	paint message to the view. This will again make the
 *	Paint() member be called to revalidate the damaged
 *	areas.
 * \param cRect
 *	The rectangle to invalidate.
 * \param bRecurse
 *	If true cRect will also be converted into each children's
 *	coordinate system and added to their damage list.
 * 
 * \sa Invalidate( bool ), Paint()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void View::Invalidate( const Rect & cRect, bool bRecurse )
{
	Window *pcWnd = GetWindow();

	if( pcWnd == NULL )
	{
		return;
	}
	GRndInvalidateRect_s *psCmd = static_cast < GRndInvalidateRect_s * >( pcWnd->_AllocRenderCmd( DRC_INVALIDATE_RECT, this, sizeof( GRndInvalidateRect_s ) ) );

	if( psCmd != NULL )
	{
		psCmd->m_cRect = cRect;
		psCmd->m_bRecurse = bRecurse;
	}
	pcWnd->_PutRenderCmd();
}

/** Invalidate the whole view.
 * \par Description:
 *	Same as calling Invalidate( GetBounds() ), but more efficient since
 *	the appserver know that the whole view is to be invalidated, and
 *	does not have to merge the rectangle into the clipping region.
 * \param bRecurse - True if all childs should be invalidated reqursivly aswell.
 * \sa Invalidate( const Rect&, bool ), Paint()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void View::Invalidate( bool bRecurse )
{
	Window *pcWnd = GetWindow();

	if( pcWnd == NULL )
	{
		return;
	}
	GRndInvalidateView_s *psCmd = static_cast < GRndInvalidateView_s * >( pcWnd->_AllocRenderCmd( DRC_INVALIDATE_VIEW, this, sizeof( GRndInvalidateView_s ) ) );

	if( psCmd != NULL )
	{
		psCmd->m_bRecurse = bRecurse;
	}
	pcWnd->_PutRenderCmd();
}

/** \internal
 *****************************************************************************/

void View::_BeginUpdate()
{
	Window *pcWindow = GetWindow();

	if( pcWindow != NULL )
	{
		if( m->m_hViewHandle != -1 )
		{
			if( m->m_nBeginPaintCount++ == 0 )
			{
				pcWindow->_AllocRenderCmd( DRC_BEGIN_UPDATE, this, sizeof( GRndHeader_s ) );
				pcWindow->_PutRenderCmd();
			}
		}
	}
}

/** \internal
 *****************************************************************************/

void View::_EndUpdate( void )
{
	Window *pcWindow = GetWindow();

	if( pcWindow != NULL )
	{
		if( --m->m_nBeginPaintCount == 0 )
		{
			pcWindow->_AllocRenderCmd( DRC_END_UPDATE, this, sizeof( GRndHeader_s ) );
			pcWindow->_PutRenderCmd();
		}
	}
}

/** Called by the system update "damaged" areas of the view.
 * \par Description:
 * \par Note:
 * \par Warning:
 * \param cUpdateRect
 *	A rectangle enclosing all damaged areas. This is just a rough
 *	"worst-case", further fine-grained clipping will be performed
 *	by the Application Server to avoid updating non-damaged pixels
 *	and make the update as fast and flicker-free as possible.
 *
 * \sa Invalidate(), Flush()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/


void View::Paint( const Rect & cUpdateRect )
{
	SetEraseColor( get_default_color( COL_NORMAL ) );
	EraseRect( cUpdateRect );
}

/** Called by the system update "damaged" areas of the view.
 * \par Description:
 * \par Note:
 * \par Warning:
 * \param cGraphics
 * This is the object than contains the drawing methods
 * to be used within the function
 * \param cUpdateRect
 *	A rectangle enclosing all damaged areas. This is just a rough
 *	"worst-case", further fine-grained clipping will be performed
 *	by the Application Server to avoid updating non-damaged pixels
 *	and make the update as fast and flicker-free as possible.
 *
 * \sa Invalidate(), Flush()
 * \author Jonas Jarvoll (jonas@pyro-os.org)
 *****************************************************************************/
void View::Paint(const Rect& cUpdateRect, graphics::Graphics& cGraphics)
{
	// Nothing by default: views that draw with graphics::Graphics (and
	// graphics::ControlLook) override this.  Paint( const Rect& ) still
	// erases the background for views that haven't moved over yet.
}

/** Flush the render queue.
 * \par Description:
 *	Call the window's Flush() member to flush the render queue.
 * \par
 *	If the view is not attached to a window, this member does nothing.
 * \par
 *	To get more info take a look at Window::Flush()
 * \sa Sync(), Window::Flush()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void View::Flush( void )
{
	Window *pcWindow = GetWindow();

	if( pcWindow != NULL )
	{
		pcWindow->Flush();
	}
}

/** Flush the render queue.
 * \par Description:
 *	Call the window's Flush() member to flush the render queue and
 *	syncronize the view with the appserver.
 * \par
 *	If the view is not attached to a window, this member does nothing.
 * \par
 *	To get more info take a look at Window::Flush()
 * \sa Sync(), Window::Flush()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void View::Sync( void )
{
	Window *pcWindow = GetWindow();

	if( pcWindow != NULL )
	{
		pcWindow->Sync();
	}
}
