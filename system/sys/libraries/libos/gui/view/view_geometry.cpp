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



//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

Point View::GetScrollOffset( void ) const
{
	return ( m->m_cScrollOffset );
}

/** Set the size and position relative to the parent view.
 * \par Description:
 *	Set the frame-rectangle of the view relative to it's parent.
 *	If this cause new areas of this view or any of it's
 *	siblings/childs the affected views will receive a paint
 *	message to update the newly exposed areas.
 * \par
 *	If the upper-left corner of the view is moved the
 *	View::FrameMoved() hook will be called and if the lower-right
 *	corner move relative to the upper-left corner the
 *	View::FrameSized() hook will be called.
 *
 * \param cRect
 *	The new frame rectangle.
 * \sa ResizeTo(), ResizeBy(), MoveTo(), MoveBy()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void View::SetFrame( const Rect & cRect, bool bNotifyServer )
{
	Point cMove = Point( cRect.left, cRect.top ) - Point( m->m_cFrame.left, m->m_cFrame.top );
	Point cSize = Point( cRect.Width(), cRect.Height(  ) ) - Point( m->m_cFrame.Width(  ), m->m_cFrame.Height(  ) );

	m->m_cFrame = cRect;


	if( cSize.x || cSize.y || cMove.x || cMove.y )
	{
		Window *pcWindow = GetWindow();

		if( bNotifyServer && pcWindow != NULL )
		{
			GRndSetFrame_s *psCmd = static_cast < GRndSetFrame_s * >( pcWindow->_AllocRenderCmd( DRC_SET_FRAME, this, sizeof( GRndSetFrame_s ) ) );

			if( psCmd != NULL )
			{
				psCmd->cFrame = cRect;
			}
			pcWindow->_PutRenderCmd();
		}

		if( cSize.x || cSize.y )
		{
			View *pcChild;

			for( pcChild = m->m_pcBottomChild; NULL != pcChild; pcChild = pcChild->m->m_pcHigherSibling )
			{
				pcChild->_ParentSized( cSize );
			}
		}
	}

	if( cSize.x || cSize.y )
	{
		if( m->m_pcLayout != NULL )
			_DoLayout();
		FrameSized( cSize );
	}
	if( cMove.x || cMove.y )
	{
		FrameMoved( cMove );
	}
}

/** Move the view within the parent coordinate system
 * \par Description:
 *	Move the view relative to it's current position.
 * \param cDelta
 *	The distance to move the view.
 * \sa MoveTo()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void View::MoveBy( const Point & cDelta )
{
	SetFrame( m->m_cFrame + cDelta );
}

/** \sa MoveBy( const Point& cDelta )
 *****************************************************************************/

void View::MoveBy( float vDeltaX, float vDeltaY )
{
	SetFrame( m->m_cFrame + Point( vDeltaX, vDeltaY ) );
}

/** Set the views position within the parent coordinate system.
 * \par Description:
 *	Move the view to a new absolute position within
 *	the parents coordinate system.
 * \param cPos
 *	The new position of the upper/left corner of the view
 * \sa MoveBy()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/


void View::MoveTo( const Point & cPos )
{
	SetFrame( m->m_cFrame - GetLeftTop() + cPos );
}

/** \sa MoveTo( const Point& cPos )
 *****************************************************************************/

void View::MoveTo( float x, float y )
{
	SetFrame( m->m_cFrame - GetLeftTop() + Point( x, y ) );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void View::ResizeBy( const Point & cDelta )
{
	SetFrame( Rect( m->m_cFrame.left, m->m_cFrame.top, m->m_cFrame.right + cDelta.x, m->m_cFrame.bottom + cDelta.y ) );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void View::ResizeBy( float vDeltaW, float vDeltaH )
{
	SetFrame( Rect( m->m_cFrame.left, m->m_cFrame.top, m->m_cFrame.right + vDeltaW, m->m_cFrame.bottom + vDeltaH ) );
}

/** Set a new absolute size for the view.
 * \par Description:
 *	See ResizeTo(float,float)
 * \param cSize
 *	New size (os::Point::x is width, os::Point::y is height).
 * \sa ResizeTo(float,float)
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void View::ResizeTo( const Point & cSize )
{
	SetFrame( Rect( m->m_cFrame.left, m->m_cFrame.top, m->m_cFrame.left + cSize.x, m->m_cFrame.top + cSize.y ) );
}

/** Set a new absolute size for the view.
 * \par Description:
 *	Move the bottom/right corner of the view to give it
 *	the new size. The top/left corner will not be affected.
 *	This will cause FrameSized() to be called and any child
 *	views to be resized according to their resize flags if
 *	the new size differ from the previous.
 * \note
 *	Coordinates start in the middle of a pixel and all rectangles
 *	are inclusive so the real width and height in pixels will be
 *	1 larger than the value given in \p w and \p h.
 * \param w
 *	New width
 * \param h
 *	New height.
 * \return
 * \par Error codes:
 * \sa ResizeTo(const Point&), ResizeBy(), SetFrame()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void View::ResizeTo( float w, float h )
{
	SetFrame( Rect( m->m_cFrame.left, m->m_cFrame.top, m->m_cFrame.left + w, m->m_cFrame.top + h ) );
}


/** Virtual hook called by the system when the view is moved within it's parent.
 * \par Description:
 *	Overload this member if you need to know when the view is moved
 *	within the coordinate system of the parent.
 * \par Note:
 *	This member is called after the view is moved. If you need the
 *	old position you can subtract the \p cDelta value from the
 *	current position.
 * \param cDelta
 *	The distance the view was moved.
 * \sa FrameSized(), SetFrame(), MoveBy(), MoveTo()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void View::FrameMoved( const Point & cDelta )
{
}

/** Virtual hook called by the system when the view is resized.
 * \par Description:
 *	Overload this member if you need to know when the view is resized.
 * \par Note:
 *	This member is called after the view is resized. If you need the
 *	old size you can subtract the \p cDelta calue from the current
 *	size.
 * \param cDelta
 *	The distance the bottom/right corner was moved relative to the
 *	upper/left corner.
 * \sa FrameMoved(), SetFrame, ResizeBy(), ResizeTo()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void View::FrameSized( const Point & cDelta )
{
}

/** \internal
 *****************************************************************************/

void View::_ParentSized( const Point & cDelta )
{
	Rect cNewFrame = m->m_cFrame;

	if( m->m_nResizeMask & CF_FOLLOW_H_MIDDLE )
	{
		if( m->m_nResizeMask & CF_FOLLOW_LEFT )
		{
			cNewFrame.right = ( cNewFrame.right * 2 + cDelta.x + 1 ) / 2;
		}
		if( m->m_nResizeMask & CF_FOLLOW_RIGHT )
		{
			cNewFrame.left = ( cNewFrame.left * 2 + cDelta.x + 1 ) / 2;

			cNewFrame.right += cDelta.x;
		}
	}
	else
	{
		if( m->m_nResizeMask & CF_FOLLOW_RIGHT )
		{
			if( ( m->m_nResizeMask & CF_FOLLOW_LEFT ) == 0 )
			{
				cNewFrame.left += cDelta.x;
			}
			cNewFrame.right += cDelta.x;
		}
	}
	if( m->m_nResizeMask & CF_FOLLOW_V_MIDDLE )
	{
		if( m->m_nResizeMask & CF_FOLLOW_TOP )
		{
			cNewFrame.bottom = ( cNewFrame.bottom * 2 + cDelta.y + 1 ) / 2;
		}
		if( m->m_nResizeMask & CF_FOLLOW_BOTTOM )
		{
			cNewFrame.top = ( cNewFrame.top * 2 + cDelta.y + 1 ) / 2;

			cNewFrame.bottom += cDelta.y;
		}
	}
	else if( m->m_nResizeMask & CF_FOLLOW_BOTTOM )
	{
		if( ( m->m_nResizeMask & CF_FOLLOW_TOP ) == 0 )
		{
			cNewFrame.top += cDelta.y;
		}
		cNewFrame.bottom += cDelta.y;
	}

	SetFrame( cNewFrame );
}



//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void View::ScrollBy( const Point & cDelta )
{
	if( cDelta.x || cDelta.y )
	{
		m->m_cScrollOffset += cDelta;
		Window *pcWindow = GetWindow();

		if( pcWindow != NULL )
		{
			GRndScrollView_s *psCmd = ( GRndScrollView_s * ) pcWindow->_AllocRenderCmd( DRC_SCROLL_VIEW, this,
				sizeof( GRndScrollView_s ) );

			if( psCmd != NULL )
			{
				psCmd->cDelta = cDelta;
			}
			pcWindow->_PutRenderCmd();
		}
		if( cDelta.x != 0 && m->m_pcHScrollBar != NULL )
		{
			m->m_pcHScrollBar->SetValue( -m->m_cScrollOffset.x );
		}
		if( cDelta.y != 0 && m->m_pcVScrollBar != NULL )
		{
			m->m_pcVScrollBar->SetValue( -m->m_cScrollOffset.y );
		}
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void View::ScrollTo( Point cTopLeft )
{
	ScrollBy( cTopLeft - m->m_cScrollOffset );
}

/** Copy a rectangle from one location to another within the view.
 * \par Description:
 *	ScrollRect() will copy the source rectangle to the destination
 *	rectangle using the blitter. If parts of the source rectangle
 *	is obscured (by another window/view or the screen edge) and
 *	the same area in the destination area is not that area in the
 *	destination rectangle will be invalidated (see Invalidate()).
 *
 * \par Note:
 *	Scrolling an area within the view might affect the current
 *	"damage-list" of the view and cause a repaint message to be
 *	sendt to the view. If ScrollRect() is called repeatadly and
 *	the application for some reason can't handle the generated
 *	repaint messages fast enough more and more damage-rectangles
 *	will accumulate in the views damage list slowing things
 *	further down until the appserver is broght to a grinding halt.
 *	To avoid this situation the next paint message received after
 *	a call to ScrollRect() will cause Sync() instead of Flush() to
 *	be called when Paint() returns to syncronize the application
 *	with the appserver. So even though the ScrollRect() member
 *	itself is asyncronous it might cause Sync() to be called and
 *	will have the performance implications mentioned in the
 *	documentation of Sync()
 * 
 * \param cSrcRect
 *	The source rectangle in the views coordinate system.
 * \param cSrcRect
 *	The destination rectangle in the views coordinate system.
 *	This rectangle should have the same size but a difference
 *	position than the \p cSrcRect. In a future version it might be
 *	possible to scale the rectangle by using a different size so
 *	make sure they don't differ or you might get a surprice
 *	some day.
 *
 * \sa ScrollTo(), ScrollBy(), Sync()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/


void View::ScrollRect( const Rect & cSrcRect, const Rect & cDstRect )
{
	Window *pcWindow = GetWindow();

	if( pcWindow != NULL )
	{
		GRndCopyRect_s *psCmd = static_cast < GRndCopyRect_s * >( pcWindow->_AllocRenderCmd( DRC_COPY_RECT, this, sizeof( GRndCopyRect_s ) ) );

		if( psCmd != NULL )
		{
			psCmd->cSrcRect = cSrcRect;
			psCmd->cDstRect = cDstRect;
		}
		pcWindow->_PutRenderCmd();
	}
}

/** \par Description:
 *	Converts a point or rectangle from this view's coordinates to those of
 *	eSpace: its parent's (the space its frame is in), its window's (the top
 *	view's) or the screen's.  ConvertFrom() goes the other way.  Converting
 *	adds the frame's left-top and the scroll offset of this view and of each
 *	parent up to the space (for the screen, also the window's left-top); a
 *	view with no parent is its own window.
 * \sa ConvertFrom(), ConvertTo( const View*, const Point& )
 *****************************************************************************/
//@{
static Point offset_to_space( const View* pcView, coord_space eSpace )
{
	Point cOffset( 0.0f, 0.0f );

	if( eSpace == COORD_PARENT )
		return pcView->GetLeftTop() + pcView->GetScrollOffset();

	for( ; pcView != NULL; pcView = pcView->GetParent() )
	{
		if( pcView->GetParent() == NULL )
		{
			if( eSpace == COORD_SCREEN )
				cOffset += pcView->GetLeftTop();	// the window's position
			break;
		}
		cOffset += pcView->GetLeftTop() + pcView->GetScrollOffset();
	}
	return cOffset;
}

Point View::ConvertTo( coord_space eSpace, const Point& cPoint ) const
{
	return cPoint + offset_to_space( this, eSpace );
}

Rect View::ConvertTo( coord_space eSpace, const Rect& cRect ) const
{
	return cRect + offset_to_space( this, eSpace );
}

Point View::ConvertFrom( coord_space eSpace, const Point& cPoint ) const
{
	return cPoint - offset_to_space( this, eSpace );
}

Rect View::ConvertFrom( coord_space eSpace, const Rect& cRect ) const
{
	return cRect - offset_to_space( this, eSpace );
}
//@}

/** \par Description:
 *	Converts a point or rectangle from this view's coordinates to
 *	pcOther's.  Both views must be in the same window; a NULL pcOther
 *	gives the window's coordinates.
 *****************************************************************************/
//@{
Point View::ConvertTo( const View* pcOther, const Point& cPoint ) const
{
	const Point cInWindow = ConvertTo( COORD_WINDOW, cPoint );
	return pcOther != NULL ? pcOther->ConvertFrom( COORD_WINDOW, cInWindow ) : cInWindow;
}

Rect View::ConvertTo( const View* pcOther, const Rect& cRect ) const
{
	const Rect cInWindow = ConvertTo( COORD_WINDOW, cRect );
	return pcOther != NULL ? pcOther->ConvertFrom( COORD_WINDOW, cInWindow ) : cInWindow;
}
//@}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

Rect View::GetFrame() const
{
	return ( m->m_cFrame );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

Rect View::GetBounds() const
{
	return ( m->m_cFrame - Point( m->m_cFrame.left, m->m_cFrame.top ) - m->m_cScrollOffset );
}

Rect View::GetNormalizedBounds() const
{
	return ( m->m_cFrame.Bounds() );
}

void View::_ConstrictRectangle( Rect * pcRect, const Point & cOffset )
{
	Point cOff = cOffset - Point( m->m_cFrame.left, m->m_cFrame.top ) - m->m_cScrollOffset;

	*pcRect &= m->m_cFrame + cOff;
	if( m->m_pcParent != NULL )
	{
		m->m_pcParent->_ConstrictRectangle( pcRect, cOff );
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

float View::Width() const
{
	return ( m->m_cFrame.Width() );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

float View::Height() const
{
	return ( m->m_cFrame.Height() );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

Point View::GetLeftTop() const
{
	return ( Point( m->m_cFrame.left, m->m_cFrame.top ) );
}

/** Moves the view to the centre of its parent.
 * \par Description:
 *	Centres the frame in the parent's bounds (on whole pixels), keeping
 *	its size.  Does nothing on a view with no parent.
 * \sa MoveTo(), os::Rect::CenteredIn(), os::Window::CenterInScreen()
 *****************************************************************************/
void View::CenterInParent()
{
	View* pcParent = GetParent();

	if( pcParent == NULL )
		return;
	MoveTo( GetFrame().CenteredIn( pcParent->GetBounds() ).LeftTop() );
}

bool View::DoEditCommand( edit_command eCommand )
{
	return( false );
}
