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



/** Start a drag and drop operation.
 * \par Description:
 *
 *	This member is normally called from the MouseMove() member to
 *	initiate a drag and drop operation. The function takes a
 *	os::Message containing the data to drag, and information about
 *	how to visually represent the dragged data to the user. The
 *	visual representation can be eighter a bitmap (possibly with
 *	an alpha-channel to make it half-transparent) or a simple
 *	rectangle.
 * \par
 *	When a drag and drop operation is in progress the application
 *	server will include the message given here in \p pcData in
 *	M_MOUSE_MOVED (os::View::MouseMove()) messages sendt to views
 *	as the user moves the mouse and also in the M_MOUSE_UP
 *	(os::View::MouseUp()) message that terminate the operation.
 * 
 * \param pcData
 *	A os::Message object containing the data to be dragged.
 * \param cHotSpot
 *	Mouse position relative to the visible representation
 *	of the dragged object.
 * \param pcBitmap
 *	A bitmap that will be used as the visible representation
 *	of the dragged data. The bitmap can have an alpha channel.
 * \param cBounds
 *	And alternate way to visually represent the dragged data.
 *	If a rectangle is used instead of an bitmap the appserver
 *	will render a rectangle instead of a bitmap.
 * \param pcReplyHandler
 *	The handler that should receive replies sendt by the receiver
 *	of the dragged data.
 * \sa MouseMove(), MouseUp(), os::Message, os::Handler
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void View::BeginDrag( Message * pcData, const Point & cHotSpot, const Bitmap * pcBitmap, Handler * pcReplyHandler )
{
	Window *pcWindow = GetWindow();

	if( pcWindow == NULL )
	{
		dbprintf( "Error: View::BeginDrag() called on view not attached to a window\n" );
		return;
	}

	Message cReq( WR_BEGIN_DRAG );

	pcData->_SetReplyHandler( ( pcReplyHandler == NULL ) ? this : pcReplyHandler );

	cReq.AddInt32( "bitmap", pcBitmap->m_hHandle );
	cReq.AddPoint( "hot_spot", cHotSpot );
	cReq.AddMessage( "data", pcData );

	Message cReply;

	if( Messenger( pcWindow->_GetAppserverPort() ).SendMessage( &cReq, &cReply ) < 0 )
	{
		dbprintf( "View::BeginDrag() failed to send request to server\n" );
	}
}

/** Start a drag and drop operation.
 * \par Description:
 *
 *	Same as void View::BeginDrag( Message* pcData, const Point& cHotSpot,
 *	const Bitmap* pcBitmap, Handler* pcReplyHandler ) except that this
 *	version accept a rectangle instead of a bitmap for the "drag gismo".
 * \par
 *	When starting a drag operation with this member the appserver will
 *	render a x-or'ed rectangle according to \a cBounds to indicate the
 *	drag. This is useful when the selection image would be to large to
 *	be rendered efficiently or when there is no good graphical representation
 *	of the dragged data.
 * \par
 *	See void View::BeginDrag( Message* pcData, const Point& cHotSpot, const Bitmap* pcBitmap, Handler* pcReplyHandler )
 *	for a more detailed description of the drag and drop system.
 * \sa void View::BeginDrag( Message* pcData, const Point& cHotSpot, const Bitmap* pcBitmap, Handler* pcReplyHandler )
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void View::BeginDrag( Message * pcData, const Point & cHotSpot, const Rect & cBounds, Handler * pcReplyHandler )
{
	Window *pcWindow = GetWindow();

	if( pcWindow == NULL )
	{
		dbprintf( "Error: View::BeginDrag() called on view not attached to a window\n" );
		return;
	}

	Message cReq( WR_BEGIN_DRAG );

	pcData->_SetReplyHandler( ( pcReplyHandler == NULL ) ? this : pcReplyHandler );

	cReq.AddInt32( "bitmap", -1 );
	cReq.AddRect( "bounds", cBounds );
	cReq.AddPoint( "hot_spot", cHotSpot );
	cReq.AddMessage( "data", pcData );

	Message cReply;

	if( Messenger( pcWindow->_GetAppserverPort() ).SendMessage( &cReq, &cReply ) < 0 )
	{
		dbprintf( "View::BeginDrag() failed to send request to server\n" );
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void View::GetMouse( Point * pcPosition, uint32 *pnButtons ) const
{
	Window *pcWindow = GetWindow();

	if( pcWindow == NULL )
	{
		dbprintf( "Error: View::GetMouse() called on view not attached to a window\n" );
		return;
	}

	Message cReq( WR_GET_MOUSE );

	Message cReply;

	if( Messenger( pcWindow->_GetAppserverPort() ).SendMessage( &cReq, &cReply ) < 0 )
	{
		dbprintf( "View::GetMouse() failed to send request to server\n" );
	}
	if( pcPosition != NULL )
	{
		cReply.FindPoint( "position", pcPosition );
		ConvertFromScreen( pcPosition );
	}
	if( pnButtons != NULL )
	{
		cReply.FindInt( "buttons", pnButtons );
	}
}

void View::SetMousePos( const Point & cPosition )
{
	Window *pcWindow = GetWindow();

	if( pcWindow == NULL )
	{
		dbprintf( "Error: View::GetMouse() called on view not attached to a window\n" );
		return;
	}

	Message cReq( WR_SET_MOUSE_POS );

	cReq.AddPoint( "position", ConvertToScreen( cPosition ) );

	if( Messenger( pcWindow->_GetAppserverPort() ).SendMessage( &cReq ) < 0 )
	{
		dbprintf( "View::SetMousePos() failed to send request to server\n" );
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

uint32 View::GetQualifiers() const
{
	if( Application::GetInstance() == NULL )
	{
		return ( 0 );
	}
	return ( Application::GetInstance()->GetQualifiers(  ) );
}

/** Hook called by the system when the mouse is moved.
 * \par Description:
 *	This member is called from the window thread whenever the mouse is
 *	moved above the view or if the view has focus.
 * \par
 *	Oveload this member if your view need to handle mouse-move events.
 * \par
 *	The default implementation of this member will call MouseMove()
 *	on it's parent view if one exists.
 *
 * \param cNewPos
 *	New mouse position given in the views coordinate system.
 * \param nCode
 *	Enter/exit code. This is MOUSE_ENTERED when the mouse first
 *	enter the view, MOUSE_EXITED when the mouse leaves the view,
 *	MOUSE_INSIDE whenever the mouse move withing the boundary of
 *	the view and MOUSE_OUTSIDE when the mouse move outside the
 *	view (will only happen if the view has focus).
 * \param nButtons
 *	Bitmask telling which buttons that are currently pressed.
 *	Bit 0 is button 1 (left), bit 1 is button 2 (right), and
 *	bit 2 is button 3 (middle), and so on.
 * \param pcData
 *	Pointer to a Message object containing the dragged data
 *	if the user is in the middle of a drag and drop operation.
 *	Otherwise this pointer is NULL. Look at BeginDrag() for
 *	a more detailed description of the drag and drop system.
 *
 * \sa MouseDown(), MouseUp(), WheelMoved(), BeginDrag()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void View::MouseMove( const Point & cNewPos, int nCode, uint32 nButtons, Message * pcData )
{
	// The tooltip is shown and hidden in _DeliverMouseMove(), so it works
	// for views that don't call this

	Window *pcWnd = GetWindow();

	if( pcWnd != NULL )
	{
		pcWnd->_MouseEvent( ConvertToScreen( cNewPos ), nButtons, pcData, true );
	}
}

/** Hook called by the system when a mouse button is pressed.
 * \par Description:
 *	This member is called from the window thread whenever
 *	a mouse button is clicked above the view. You can
 *	overload this member if your view need to know about
 *	mouse-down events.
 * \par
 *	A view will not automatically take focus when clicked
 *	so if you want that behaviour you must call MakeFocus()
 *	from an overloaded version of this member.
 * \par
 *	The default implementation of this member will call MouseDown()
 *	on it's parent view if one exists.
 * 
 * \param cPosition
 *	Mouse position in the views coordinate system at the time the mouse
 *	was pressed.
 * \param nButtons
 *	Index of the pressed button. Buttons start at 1 for the left button,
 *	2 for the right button, 3 for the middle button. Additional buttons
 *	might be supported by the mouse driver and will then be assigned numbers
 *	from 4 and up.
 *
 * \sa MouseUp(), MouseMove(), WheelMoved()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void View::MouseDown( const Point & cPosition, uint32 nButtons )
{
	if( m->m_pcParent != NULL )
	{
		m->m_pcParent->_DeliverMouseDown( ConvertToParent( cPosition ), nButtons );
	}
}

/** Hook called by the system when a mouse button is release.
 * \par Description:
 *	This member is called from the window thread whenever
 *	a mouse button is released above the view. You can
 *	overload this member if your view need to know about
 *	mouse-up events or if your view support drag and drop.
 * \par
 *	If mouse-up was the result of ending a drag and drop
 *	operation the \p pcData member will point to a Message
 *	containing the dragged data. Look at BeginDrag() for
 *	a more detailed description of the drag and drop system.
 * \par
 *	The default implementation of this member will call MouseDown()
 *	on it's parent view if one exists.
 * 
 * \param cPosition
 *	Mouse position in the views coordinate system at the time the mouse
 *	was pressed.
 * \param nButtons
 *	Index of the pressed button. Buttons start at 1 for the left button,
 *	2 for the right button, 3 for the middle button. Additional buttons
 *	might be supported by the mouse driver and will then be assigned numbers
 *	from 4 and up.
 * \param pcData
 *	Pointer to a Message object containing the dragged data if this
 *	mouse-up was the end of a drag and drop operation. If no data
 *	was dragged it will be NULL.
 *
 * \sa MouseDown(), MouseMove(), WheelMoved()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void View::MouseUp( const Point & cPosition, uint32 nButtons, Message * pcData )
{
	if( m->m_pcParent != NULL )
	{
		m->m_pcParent->_DeliverMouseUp( ConvertToParent( cPosition ), nButtons, pcData );
	}
}

/** Hook called by the system when the scroll-wheel is rotated.
 * \par Description:
 *	This member is called from the window thread whenever the user
 *	rotates the scroll wheel with the mouse pointer above this
 *	view.
 * \par
 *	The default implementation of this member will call WheelMoved()
 *	on it's parent view if one exists.
 *
 * \since V0.3.7
 * \param cDelta
 *	Delta movement. Normally only the y value is used but it is possible
 *	for the mouse driver to also support horizontal scroll wheel functionality.
 *	The delta value is normally +/- 1.0 for each "click" on the wheel.
 * \sa MouseMove(), MouseDown(), MouseUp()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void View::WheelMoved( const Point & cDelta )
{
	if( m->m_pcParent != NULL )
	{
		m->m_pcParent->_DeliverWheel( cDelta );
	}
}

/** Hook called by the system when a key is pressed while the view has focus.
 * \par Description:
 *	Overload this member if your view need to handle keyboard input.
 *	This member is called to allow the view to handle M_KEY_DOWN messages.
 *	The most common members are exctracted from the message and passed
 *	as parameters but you might need to obtain the raw message with
 *	os::Looper::GetCurrentMessage() and find some members yourself if you
 *	the data you needed are not passed in.
 * \par
 *	For example if you need the raw key-code for the pressed key you will
 *	have to lookup the "_raw_key" member from the message.
 *
 * \param pzString
 *	String containing a single UTF-8 encoded character. This is the character
 *	generated by the pressed key according to the current keymap accounting
 *	for any qualifiers that might be pressed.
 * \param pzRawString
 *	Same as \p pzString except that the key is converted without accounting
 *	for qualifiers. Ie. if 'A' is pressed while pressing <SHIFT> pzString
 *	will contain 'A' and pzRawString will contain 'a'.
 * \param nQualifiers
 *	Bitmask describing which \ref os_gui_qualifiers "qualifiers" that was
 *	active when the key was
 *	pressed. 
 *
 * \sa KeyUp(), os::Looper::GetCurrentMessage()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void View::KeyDown( const char *pzString, const char *pzRawString, uint32 nQualifiers )
{
	if( m->m_pcParent != NULL )
	{
		m->m_pcParent->_DeliverKeyDown( pzString, pzRawString, nQualifiers );
	}
}

/** Hook called by the system when a key is released while the view has focus.
 * \par Description:
 *	This is the counterpart to KeyDown().
 * \sa KeyDown()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void View::KeyUp( const char *pzString, const char *pzRawString, uint32 nQualifiers )
{
	if( m->m_pcParent != NULL )
	{
		m->m_pcParent->_DeliverKeyUp( pzString, pzRawString, nQualifiers );
	}
}

//----------------------------------------------------------------------------
// Lambda event handlers
//----------------------------------------------------------------------------

/** Run a function when a mouse button goes down over this view.
 * \par Description:
 *	The handler runs on the window's thread, with the window locked,
 *	before MouseDown().  MouseEvent::nClickCount is 2 for a double click,
 *	3 for a triple click, and so on.  Calling Accept() on the event stops
 *	MouseDown() from being called, and so stops the press from bubbling
 *	to the parent view (the parent's own handlers then don't run either).
 * \par
 *	A handler may remove itself, add handlers, or delete the view.
 * \code
 *	pcIcon->on_mouse_down( [=]( const os::MouseEvent& e ) {
 *		if( e.nClickCount == 2 )
 *			Open( pcIcon );
 *	} );
 * \endcode
 * \return An id for remove_handler(), or 0 if cHandler is empty.
 * \sa remove_handler(), MouseDown(), os::MouseEvent
 *****************************************************************************/
HandlerId View::on_mouse_down( MouseHandler cHandler )
{
	return ( m->m_cMouseDownHandlers.Add( std::move( cHandler ), m->_NextHandlerId() ) );
}

/** Run a function when a mouse button is released over this view.
 * \par Description:
 *	As on_mouse_down(), before MouseUp().  MouseEvent::pcDragData is
 *	what was dropped, if anything.
 *****************************************************************************/
HandlerId View::on_mouse_up( MouseHandler cHandler )
{
	return ( m->m_cMouseUpHandlers.Add( std::move( cHandler ), m->_NextHandlerId() ) );
}

/** Run a function when the mouse moves over this view (or this view has
 *  the focus and the mouse moves anywhere in the window).
 * \par Description:
 *	As on_mouse_down(), before MouseMove().  MouseEvent::nTransit says
 *	whether the pointer entered, is inside, exited or is outside.
 *****************************************************************************/
HandlerId View::on_mouse_move( MouseHandler cHandler )
{
	return ( m->m_cMouseMoveHandlers.Add( std::move( cHandler ), m->_NextHandlerId() ) );
}

/** Run a function when the mouse exits the view.
 * \par Description:
 *	As on_mouse_exit(), before MouseMove.
 *	whether the pointer entered, is inside, exited or is outside.
 *****************************************************************************/
HandlerId View::on_mouse_exit( MouseHandler cHandler )
{
	return ( m->m_cMouseExitHandlers.Add( std::move( cHandler ), m->_NextHandlerId() ) );
}

/** Run a function when the mouse moves enters this view.
 * \par Description:
 *	As on_mouse_enter(), before MouseMove().
 *	whether the pointer entered, is inside, exited or is outside.
 *****************************************************************************/
HandlerId View::on_mouse_enter( MouseHandler cHandler )
{
	return ( m->m_cMouseEnterHandlers.Add( std::move( cHandler ), m->_NextHandlerId() ) );
}


/** Run a function when the view is clicked with the primary button.
 * \par Description:
 *	As on_mouse_up(), before MouseUp(): when button 1 is released inside
 *	the view, on a single click.  A double click runs on_mouse_double_click()
 *	instead.
 *****************************************************************************/
HandlerId View::on_mouse_click( MouseHandler cHandler )
{
	return ( m->m_cClickHandlers.Add( std::move( cHandler ), m->_NextHandlerId() ) );
}

/** Run a function when the view is double-clicked with the primary button.
 * \par Description:
 *	As on_mouse_up(), before MouseUp(): when button 1 is released inside
 *	the view, as the second click of a double click.
 *****************************************************************************/
HandlerId View::on_mouse_double_click( MouseHandler cHandler )
{
	return ( m->m_cDoubleClickHandlers.Add( std::move( cHandler ), m->_NextHandlerId() ) );
}

/** Run a function when the view is right-clicked.
 * \par Description:
 *	As on_mouse_up(), before MouseUp(): when button 2 is released inside
 *	the view.
 *****************************************************************************/
HandlerId View::on_right_click( MouseHandler cHandler )
{
	return ( m->m_cRightClickHandlers.Add( std::move( cHandler ), m->_NextHandlerId() ) );
}




/** Run a function when the scroll wheel turns over this view.
 * \par Description:
 *	As on_mouse_down(), before WheelMoved().  The amount is in
 *	MouseEvent::cWheelDelta.
 *****************************************************************************/
HandlerId View::on_wheel( MouseHandler cHandler )
{
	return ( m->m_cWheelHandlers.Add( std::move( cHandler ), m->_NextHandlerId() ) );
}

/** Run a function when a key goes down while this view (or a child of
 *  it that lets the key bubble up) has the focus.
 * \par Description:
 *	Runs before KeyDown().  Calling Accept() stops KeyDown(), the
 *	bubbling to the parent, and the window's keyboard shortcuts.
 *****************************************************************************/
HandlerId View::on_key_down( KeyHandler cHandler )
{
	return ( m->m_cKeyDownHandlers.Add( std::move( cHandler ), m->_NextHandlerId() ) );
}

/** Run a function when a key is released.  As on_key_down(), before KeyUp(). */
HandlerId View::on_key_up( KeyHandler cHandler )
{
	return ( m->m_cKeyUpHandlers.Add( std::move( cHandler ), m->_NextHandlerId() ) );
}

/** Run a function when this view gets or loses the keyboard focus.
 * \par Description:
 *	Called when it does Activated() is: when it becomes or stops being
 *	the window's focus child, and when its window is activated or
 *	deactivated while it is the focus child.  FocusEvent::bFocused is
 *	the new state.  Runs before Activated(); Accept() stops Activated().
 *****************************************************************************/
HandlerId View::on_focus_changed( FocusHandler cHandler )
{
	return ( m->m_cFocusHandlers.Add( std::move( cHandler ), m->_NextHandlerId() ) );
}

/** Remove a handler added with one of the on_*() members.
 * \par Description:
 *	Safe from inside a handler, including the one being removed.
 * \return True if it was there.
 *****************************************************************************/
bool View::remove_handler( HandlerId nId )
{
	return ( m->m_cMouseDownHandlers.Remove( nId ) ||
			 m->m_cMouseUpHandlers.Remove( nId ) ||
			 m->m_cMouseMoveHandlers.Remove( nId ) ||
			 m->m_cWheelHandlers.Remove( nId ) ||
			 m->m_cKeyDownHandlers.Remove( nId ) ||
			 m->m_cKeyUpHandlers.Remove( nId ) ||
			 m->m_cFocusHandlers.Remove( nId ) ||
			 m->m_cMouseExitHandlers.Remove(nId) ||
			 m->m_cMouseEnterHandlers.Remove(nId) ||
			 m->m_cClickHandlers.Remove(nId) ||
			 m->m_cDoubleClickHandlers.Remove(nId) ||
			 m->m_cRightClickHandlers.Remove(nId)


		   );
}

/** Remove every handler added with the on_*() members. */
void View::remove_all_handlers()
{
	m->m_cMouseDownHandlers.Clear();
	m->m_cMouseUpHandlers.Clear();
	m->m_cMouseMoveHandlers.Clear();
	m->m_cWheelHandlers.Clear();
	m->m_cKeyDownHandlers.Clear();
	m->m_cKeyUpHandlers.Clear();
	m->m_cFocusHandlers.Clear();
	m->m_cClickHandlers.Clear();
	m->m_cDoubleClickHandlers.Clear();
	m->m_cRightClickHandlers.Clear();
	m->m_cMouseExitHandlers.Clear();
	m->m_cMouseEnterHandlers.Clear();
}

// The fields every event has, from the message being dispatched
void View::_FillEvent( ViewEvent* psEvent ) const
{
	Looper *pcLooper = GetLooper();
	Message *pcMsg = ( pcLooper != NULL ) ? pcLooper->GetCurrentMessage() : NULL;
	int32 nQualifiers = 0;

	psEvent->pcView = const_cast < View * >( this );
	psEvent->bAccepted = false;
	if( pcMsg == NULL || pcMsg->FindInt64( "_timestamp", &psEvent->nTimestamp ) != 0 )
	{
		psEvent->nTimestamp = get_system_time();
	}
	if( pcMsg != NULL )
	{
		pcMsg->FindInt32( "_qualifiers", &nQualifiers );
	}
	psEvent->nQualifiers = nQualifiers;
}

// The click count Window put in the message being dispatched (1 if none)
static int current_click_count( const Looper* pcLooper )
{
	Message *pcMsg = ( pcLooper != NULL ) ? pcLooper->GetCurrentMessage() : NULL;
	int32 nClicks = 1;

	if( pcMsg == NULL || pcMsg->FindInt32( "_clicks", &nClicks ) != 0 || nClicks < 1 )
	{
		nClicks = 1;
	}
	return ( nClicks );
}

// Each _Deliver*() is the same: without handlers, just the virtual.  With
// handlers, fill in the event, run them, and stop if one deleted the view;
// then the virtual unless one accepted the event.

void View::_DeliverMouseDown( const Point & cPosition, uint32 nButton )
{
	std::shared_ptr<bool> pbAlive = m->m_pbAlive;
	int nClickCount = current_click_count( GetLooper() );

	
	if( m->m_cMouseDownHandlers.IsEmpty() )
	{
		MouseDown( cPosition, nButton );
		return;
	} else{
		MouseEvent sEvent = MouseEvent();

		_FillEvent( &sEvent );
		sEvent.cPosition = cPosition;
		sEvent.cScreenPosition = ConvertToScreen( cPosition );
		sEvent.nButton = nButton;
		sEvent.nClickCount = nClickCount;
		m->m_cMouseDownHandlers( sEvent );
		if( *pbAlive && !sEvent.bAccepted )
		{
			MouseDown( cPosition, nButton );
		}
	}
}

void View::_DeliverMouseUp( const Point & cPosition, uint32 nButton, Message * pcData )
{
	std::shared_ptr<bool> pbAlive = m->m_pbAlive;
	int nClickCount = current_click_count(GetLooper());

	if (!m->m_cClickHandlers.IsEmpty() && nButton == 1 && nClickCount < 2 && GetBounds().DoIntersect( cPosition ) ){
		MouseEvent sEvent = MouseEvent();

		_FillEvent( &sEvent );
		sEvent.cPosition = cPosition;
		sEvent.cScreenPosition = ConvertToScreen( cPosition );
		sEvent.nButton = nButton;
		sEvent.nClickCount = nClickCount;
		m->m_cClickHandlers( sEvent );
	}

	if (!m->m_cDoubleClickHandlers.IsEmpty() && nButton == 1 && nClickCount == 2 && GetBounds().DoIntersect( cPosition )){
		MouseEvent sEvent = MouseEvent();

		_FillEvent( &sEvent );
		sEvent.cPosition = cPosition;
		sEvent.cScreenPosition = ConvertToScreen( cPosition );
		sEvent.nButton = nButton;
		sEvent.nClickCount = nClickCount;
		m->m_cDoubleClickHandlers( sEvent );
	}

	//TODO: We need a config for swapping buttons if we don't have one
	if (!m->m_cRightClickHandlers.IsEmpty() && nButton == 2 && GetBounds().DoIntersect( cPosition )){
		MouseEvent sEvent = MouseEvent();

		_FillEvent( &sEvent );
		sEvent.cPosition = cPosition;
		sEvent.cScreenPosition = ConvertToScreen( cPosition );
		sEvent.nButton = nButton;
		sEvent.nClickCount = nClickCount;
		m->m_cRightClickHandlers( sEvent );
	}

	if( m->m_cMouseUpHandlers.IsEmpty() )
	{
		MouseUp( cPosition, nButton, pcData );
		return;
	} else{
		MouseEvent sEvent = MouseEvent();

		_FillEvent( &sEvent );
		sEvent.cPosition = cPosition;
		sEvent.cScreenPosition = ConvertToScreen( cPosition );
		sEvent.nButton = nButton;
		sEvent.nClickCount = current_click_count( GetLooper() );
		sEvent.pcDragData = pcData;
		m->m_cMouseUpHandlers( sEvent );
		if( *pbAlive && !sEvent.bAccepted )
		{
			MouseUp( cPosition, nButton, pcData );
		}
	}
}

void View::_DeliverMouseMove( const Point & cPosition, int nCode, uint32 nButtons, Message * pcData )
{
	_ToolTipMouse( cPosition, nCode );

	std::shared_ptr<bool> pbAlive = m->m_pbAlive;


	if (nCode == os::MOUSE_ENTERED && !m->m_cMouseEnterHandlers.IsEmpty()){
		MouseEvent sEvent = MouseEvent();
		_FillEvent( &sEvent );
		sEvent.cPosition = cPosition;
		sEvent.cScreenPosition = ConvertToScreen( cPosition );
		sEvent.nButtons = nButtons;
		sEvent.nTransit = nCode;
		sEvent.pcDragData = pcData;
		m->m_cMouseEnterHandlers( sEvent );
	}


	if( m->m_cMouseMoveHandlers.IsEmpty() )
	{
		MouseMove( cPosition, nCode, nButtons, pcData );
	}

	else{
		MouseEvent sEvent = MouseEvent();
		_FillEvent( &sEvent );
		sEvent.cPosition = cPosition;
		sEvent.cScreenPosition = ConvertToScreen( cPosition );
		sEvent.nButtons = nButtons;
		sEvent.nTransit = nCode;
		sEvent.pcDragData = pcData;
		m->m_cMouseMoveHandlers( sEvent );
		if( *pbAlive && !sEvent.bAccepted )
		{
			MouseMove( cPosition, nCode, nButtons, pcData );
		}
	}

	if (nCode == os::MOUSE_EXITED && !m->m_cMouseExitHandlers.IsEmpty()){
		MouseEvent sEvent = MouseEvent();
		_FillEvent( &sEvent );
		sEvent.cPosition = cPosition;
		sEvent.cScreenPosition = ConvertToScreen( cPosition );
		sEvent.nButtons = nButtons;
		sEvent.nTransit = nCode;
		sEvent.pcDragData = pcData;
		m->m_cMouseExitHandlers( sEvent );
	}
}

void View::_DeliverWheel( const Point & cDelta )
{
	if( m->m_cWheelHandlers.IsEmpty() )
	{
		WheelMoved( cDelta );
		return;
	}
	std::shared_ptr<bool> pbAlive = m->m_pbAlive;
	MouseEvent sEvent = MouseEvent();
	Window *pcWnd = GetWindow();

	_FillEvent( &sEvent );
	if( pcWnd != NULL )
	{
		sEvent.cScreenPosition = pcWnd->_GetMousePos();
		sEvent.cPosition = ConvertFromScreen( sEvent.cScreenPosition );
	}
	sEvent.cWheelDelta = cDelta;
	m->m_cWheelHandlers( sEvent );
	if( *pbAlive && !sEvent.bAccepted )
	{
		WheelMoved( cDelta );
	}
}

void View::_DeliverKeyDown( const char *pzString, const char *pzRawString, uint32 nQualifiers )
{
	if( m->m_cKeyDownHandlers.IsEmpty() )
	{
		KeyDown( pzString, pzRawString, nQualifiers );
		return;
	}
	std::shared_ptr<bool> pbAlive = m->m_pbAlive;
	KeyEvent sEvent = KeyEvent();

	_FillEvent( &sEvent );
	sEvent.nQualifiers = nQualifiers;
	sEvent.pzString = pzString;
	sEvent.pzRawString = pzRawString;
	m->m_cKeyDownHandlers( sEvent );
	if( *pbAlive && !sEvent.bAccepted )
	{
		KeyDown( pzString, pzRawString, nQualifiers );
	}
}

void View::_DeliverKeyUp( const char *pzString, const char *pzRawString, uint32 nQualifiers )
{
	if( m->m_cKeyUpHandlers.IsEmpty() )
	{
		KeyUp( pzString, pzRawString, nQualifiers );
		return;
	}
	std::shared_ptr<bool> pbAlive = m->m_pbAlive;
	KeyEvent sEvent = KeyEvent();

	_FillEvent( &sEvent );
	sEvent.nQualifiers = nQualifiers;
	sEvent.pzString = pzString;
	sEvent.pzRawString = pzRawString;
	m->m_cKeyUpHandlers( sEvent );
	if( *pbAlive && !sEvent.bAccepted )
	{
		KeyUp( pzString, pzRawString, nQualifiers );
	}
}

void View::_DeliverFocusChanged( bool bFocused )
{
	if( m->m_cFocusHandlers.IsEmpty() )
	{
		Activated( bFocused );
		return;
	}
	std::shared_ptr<bool> pbAlive = m->m_pbAlive;
	FocusEvent sEvent = FocusEvent();

	_FillEvent( &sEvent );
	sEvent.bFocused = bFocused;
	m->m_cFocusHandlers( sEvent );
	if( *pbAlive && !sEvent.bAccepted )
	{
		Activated( bFocused );
	}
}

/** \internal
 *****************************************************************************/

void View::_SetMouseMoveRun( int nValue )
{
	m->m_nMouseMoveRun = nValue;
}

/** \internal
 *****************************************************************************/

int View::_GetMouseMoveRun() const
{
	return ( m->m_nMouseMoveRun );
}

/** \internal
 *****************************************************************************/

void View::_SetMouseMode( int nMode )
{
	m->m_nMouseMode = nMode;
}

/** \internal
 *****************************************************************************/

int View::_GetMouseMode() const
{
	return ( m->m_nMouseMode );
}
