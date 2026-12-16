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


/** Limit the minimum and maximum window size.
 * \par Description:
 *	SetSizeLimits() sets the maximum and minimum size the window
 *	can be resized to by the user. The limits are not enforced by
 *	ResizeBy(), ResizeTo(), and SetFrame()
 * \par Note:
 *	If you want to prevent the user from resizing the window at
 *	all it is normally better to set the \b WND_NOT_RESIZABLE flag
 *	in the constructor or with the SetFlags() member than to set
 *	the same size as minimum and maximum. Setting the \b
 *	WND_NOT_RESIZABLE flag will cause visual changes to notify the
 *	user that the window can not be resized.
 *
 *	Also think twice before making a window non-resizable it is
 *	normally better to make the window layout dynamic through
 *	the builtin layout engine.
 *
 * \param cMinSize
 *	Minimum size in pixels.
 * \param cMaxSize
 *	Maximum size in pixels.
 *	
 * \sa SetFlags()
 * \author	Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void Window::SetSizeLimits( const Point & cMinSize, const Point & cMaxSize )
{
	Flush();
	if( m->m_hLayerPort >= 0 )
	{
		Message cReq( WR_SET_SIZE_LIMITS );

		cReq.AddPoint( "min_size", cMinSize );
		cReq.AddPoint( "max_size", cMaxSize );

		if( Messenger( m->m_hLayerPort ).SendMessage( &cReq ) < 0 )
		{
			dbprintf( "Error: Window::SetSizeLimits() failed to send request to server\n" );
		}
	}
}

void Window::SetAlignment( const IPoint & cSize, const IPoint & cSizeOffset, const IPoint & cPos, const IPoint & cPosOffset )
{
	Flush();
	if( m->m_hLayerPort >= 0 )
	{
		Message cReq( WR_SET_ALIGNMENT );

		cReq.AddIPoint( "size", cSize );
		cReq.AddIPoint( "size_off", cSizeOffset );
		cReq.AddIPoint( "pos", cPos );
		cReq.AddIPoint( "pos_off", cPosOffset );

		if( Messenger( m->m_hLayerPort ).SendMessage( &cReq ) < 0 )
		{
			dbprintf( "Error: Window::SetAlignment() failed to send request to server\n" );
		}
	}
}

/** Set the window's position and size.
 * \par Description:
 *	SetFrame() will set the windows client position and size on the
 *	current desktop.
 * \param cRect - The new frame rectangle of the window's client area.
 * \sa GetFrame(), GetBounds(), MoveBy(), MoveTo(), ResizeBy(), ResizeTo()
 * \author	Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void Window::SetFrame( const Rect & cRect, bool bNotifyServer )
{
	m->m_pcTopView->SetFrame( cRect, bNotifyServer );
	Flush();
}

/** Move the window relative to it's current position.
 * \param cDelta - The distance to move the window.
 * \sa MoveTo(), ResizeBy(), ResizeTo(), SetFrame()
 * \author	Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void Window::MoveBy( const Point & cDelta )
{
	m->m_pcTopView->MoveBy( cDelta );
	Flush();	// As SetFrame(): sent now, not left for the window's next paint
}

/** Move the window relative to it's current position.
 * \param nDeltaX - The horizontal distance to move the window.
 * \param nDeltaY - The vertical distance to move the window.
 * \sa MoveTo(), ResizeBy(), ResizeTo(), SetFrame()
 * \author	Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void Window::MoveBy( float vDeltaX, float vDeltaY )
{
	m->m_pcTopView->MoveBy( vDeltaX, vDeltaY );
	Flush();	// As SetFrame(): sent now, not left for the window's next paint
}

/** Move the window to an absolute position
 * \par Description:
 *	Move the window so the upper left corner of the client area is
 *	at the given position
 * \param cPos - The new position
 * \sa MoveBy(), ResizeBy(), ResizeTo(), SetFrame()
 * \author	Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void Window::MoveTo( const Point & cPos )
{
	m->m_pcTopView->MoveTo( cPos );
	Flush();	// As SetFrame(): sent now, not left for the window's next paint
}

/** Move the window to an absolute position
 * \par Description:
 *	Move the window so the upper left corner of the client area is
 *	at the given position.
 * \param x - The new horizontal position.
 * \param y - The new vertical position.
 * \sa MoveBy(), ResizeBy(), ResizeTo(), SetFrame()
 * \author	Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void Window::MoveTo( float x, float y )
{
	m->m_pcTopView->MoveTo( x, y );
	Flush();	// As SetFrame(): sent now, not left for the window's next paint
}

/** Move the window to the centre of another window
 * \par Description:
 *	Move the window so the centre of the window is in the centre of the
 *	the given window.
 * \param pcWin - The Window to center in.
 * \sa MoveTo(), MoveBy(), ResizeBy(), ResizeTo(), SetFrame()
 * \author	Rick Caudill
 *****************************************************************************/
void Window::CenterInWindow( Window * pcWin )
{
	Rect cBounds = GetBounds();
	Rect cR = pcWin->GetFrame();

	MoveTo( cR.left + ( cR.Width() - cBounds.Width(  ) ) / 2, cR.top + ( cR.Height(  ) - cBounds.Height(  ) ) / 2 );
}

/** Move the window to the center of the screen
 * \par Description:
 * This method moves the window to the center of the screen.
 * \sa MoveTo(), MoveBy(), ResizeBy(), ResizeTo(), SetFrame()
 * \author	Rick Caudill
  *****************************************************************************/
void Window::CenterInScreen()
{
	Rect cBounds = GetBounds();
	Desktop cDesktop;
	IPoint cPoint = cDesktop.GetResolution();

	MoveTo( cPoint.x / 2 - cBounds.Width() / 2, cPoint.y / 2 - cBounds.Height(  ) / 2 );
}

/** Resize the window relative to it's current size
 * \param cDelta - The distance to move the lower-right corner of the window.
 * \sa ResizeTo(), MoveBy(), MoveTo(), SetFrame()
 * \author	Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void Window::ResizeBy( const Point & cDelta )
{
	m->m_pcTopView->ResizeBy( cDelta );
	Flush();	// As SetFrame(): sent now, not left for the window's next paint
}

/** Resize the window relative to it's current size
 * \param nDeltaW - The horizontal distance to move the lower-right corner of the window.
 * \param nDeltaH - The vertical distance to move the lower-right corner of the window.
 * \sa ResizeTo(), MoveBy(), MoveTo(), SetFrame()
 * \author	Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void Window::ResizeBy( float vDeltaW, float vDeltaH )
{
	m->m_pcTopView->ResizeBy( vDeltaW, vDeltaH );
	Flush();	// As SetFrame(): sent now, not left for the window's next paint
}

/** Resize the window to a new absolute size.
 * \param cSize - The new size of the windows client area.
 * \sa ResizeBy(), MoveBy(), MoveTo(), SetFrame()
 * \author	Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void Window::ResizeTo( const Point & cSize )
{
	m->m_pcTopView->ResizeTo( cSize );
	Flush();	// As SetFrame(): sent now, not left for the window's next paint
}

/** Resize the window to a new absolute size.
 * \param W - The new width of the windows client area.
 * \param W - The new heigth of the windows client area.
 * \sa ResizeBy(), MoveBy(), MoveTo(), SetFrame()
 * \author	Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void Window::ResizeTo( float w, float h )
{
	m->m_pcTopView->ResizeTo( w, h );
	Flush();	// As SetFrame(): sent now, not left for the window's next paint
}

/** Get the windows position and size on the current desktop.
 * \return The windows client rectangle.
 * \sa SetFrame(), GetBounds()
 * \author	Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

Rect Window::GetFrame() const
{
	return ( m->m_pcTopView->GetFrame() );
}

/** Get the window boundary.
 * \par Description:
 *	Same as GetFrame() except that the rectangle is moved so
 *	the left/top corner is located at 0,0.
 * \return The windows boundary.
 * \sa GetFrame(), SetFrame()
 * \author	Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

Rect Window::GetBounds() const
{
	return ( m->m_pcTopView->GetBounds() );
}


void Window::FrameMoved( const Point & cDelta )
{
}

void Window::FrameSized( const Point & cDelta )
{
}
