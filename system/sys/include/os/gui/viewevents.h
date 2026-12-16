/*  libos - the events a View's on_*() lambda handlers receive.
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
 */

#ifndef	__F_GUI_VIEWEVENTS_H__
#define	__F_GUI_VIEWEVENTS_H__

#include <atheos/types.h>
#include <gui/point.h>
#include <util/callbacklist.h>

#include <functional>

namespace os
{

class View;
class Message;

/** Where the pointer is relative to a view, in a mouse move
 *  (MouseEvent::nTransit and View::MouseMove()'s nCode). */
enum mouse_transit
{
    MOUSE_INSIDE,	///< Inside the view, and was before
    MOUSE_OUTSIDE,	///< Outside the view, and was before (a drag that left it)
    MOUSE_ENTERED,	///< Just came into the view
    MOUSE_EXITED	///< Just left the view
};

/** What every view event carries.
 * \par Description:
 *	libos builds these and passes them by const reference; apps never
 *	allocate them, so fields can be added at the end (or in __res)
 *	without breaking old binaries.
 * \par
 *	A handler that calls Accept() stops the view's virtual (MouseDown(),
 *	KeyDown()...) from being called, and so stops the event from
 *	bubbling on to the parent.  The other handlers of the same view
 *	still run.
 *****************************************************************************/
struct ViewEvent
{
	View*		pcView;		///< The view whose handlers are running
	bigtime_t	nTimestamp;	///< When it happened (the message's "_timestamp"; dispatch time if missing)
	uint32		nQualifiers;	///< QUAL_SHIFT, QUAL_CTRL... held at the time
	mutable bool	bAccepted;	///< Set by Accept()

	void Accept() const { bAccepted = true; }

	uint32 __res[4];
};

/** A mouse button, move or wheel event */
struct MouseEvent : public ViewEvent
{
	Point		cPosition;	///< In pcView's coordinates
	Point		cScreenPosition;
	uint32		nButton;	///< Down and up: 1 = left, 2 = right, 3 = middle
	uint32		nButtons;	///< Move: the buttons held
	int		nClickCount;	///< Down and up: 1, 2 (double click), 3...; 0 otherwise
	int		nTransit;	///< Move: MOUSE_ENTERED, MOUSE_INSIDE, MOUSE_EXITED or MOUSE_OUTSIDE
	Message*	pcDragData;	///< Move and up: what is being dragged, or NULL
	Point		cWheelDelta;	///< Wheel only

	uint32 __res2[4];
};

/** A key going down or up in the focused view */
struct KeyEvent : public ViewEvent
{
	const char*	pzString;	///< The character(s), after the keymap (VK_ENTER, "a"...)
	const char*	pzRawString;	///< The key without qualifiers applied

	uint32 __res2[4];
};

/** The view getting or losing the keyboard focus */
struct FocusEvent : public ViewEvent
{
	bool		bFocused;	///< True: it has the focus now

	uint32 __res2[4];
};

typedef std::function<void( const MouseEvent& )>	MouseHandler;
typedef std::function<void( const KeyEvent& )>		KeyHandler;
typedef std::function<void( const FocusEvent& )>	FocusHandler;

}

#endif	// __F_GUI_VIEWEVENTS_H__
