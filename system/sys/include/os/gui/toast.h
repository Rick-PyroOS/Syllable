/*  libos - toast notifications: ToastInfo, ToastView and ToastStack
 *  Copyright (C) 2026 The Pyro developers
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

#ifndef __F_GUI_TOAST_H__
#define __F_GUI_TOAST_H__

#include <gui/view.h>
#include <util/string.h>
#include <util/callbacklist.h>
#include <graphics/controllook.h>

#include <functional>
#include <memory>
#include <vector>

namespace graphics
{
	class SVGImage;
}

namespace os
{

class Bitmap;
class Image;
class Button;

/** \brief What a toast shows: a plain struct, copied by ToastStack::Show().
 * \ingroup gui
 *****************************************************************************/
struct ToastInfo
{
	enum Kind
	{
		INFO,		///< Something to know
		SUCCESS,	///< Something finished well
		WARNING,	///< Something may go wrong
		ERROR		///< Something went wrong
	};

	Kind eKind;
	/** The icon, at most one of the three (the first set is used).  An
	 *  SVG is drawn in the text colour; it is reference counted, so hold it
	 *  with a deleter that releases it:
	 *  std::shared_ptr<graphics::SVGImage>( p, []( graphics::SVGImage* p ) { p->Release(); } ).
	 *  None: the look's icon for eKind */
	std::shared_ptr<Image> pcImage;
	std::shared_ptr<Bitmap> pcBitmap;
	std::shared_ptr<graphics::SVGImage> pcSVG;
	String cTitle;
	/** Wraps, at most MAX_BODY_LINES lines, then an ellipsis */
	String cBody;
	/** Shown beside the title ("now", "2 min ago", "12:40"); empty: none */
	String cTimestamp;
	/** Buttons along the bottom, at most MAX_ACTIONS: on_action() says
	 *  which (0 is the first) */
	std::vector<String> cActions;
	/** A progress bar under the body, 0 to 1; below 0: none */
	float vProgress;
	/** Milliseconds before it goes by itself (the time stops while the
	 *  pointer is on it); 0: it stays until closed */
	int nTimeout;
	/** Has a close button */
	bool bClosable;

	ToastInfo() : eKind( INFO ), vProgress( -1.0f ), nTimeout( 5000 ), bClosable( true ) {}

	static const int MAX_ACTIONS = 2;
	static const int MAX_BODY_LINES = 3;
};

/** \brief One toast's content: icon, title, time, body, progress, buttons.
 * \ingroup gui
 * \par Description:
 *	Drawn on the look's toast card (graphics::ControlLook::DrawToast()),
 *	ToastView::WIDTH wide and as tall as its content.  ToastStack puts
 *	each in a window of its own; it can go in any view as well.
 *****************************************************************************/
class ToastView : public View
{
public:
	/** How wide a toast is */
	static const float WIDTH;

	ToastView( const Rect& cFrame, const String& cName, const ToastInfo& sInfo, uint32 nResizeMask = CF_FOLLOW_LEFT | CF_FOLLOW_TOP );
	~ToastView();

	void SetInfo( const ToastInfo& sInfo );
	const ToastInfo& GetInfo() const;
	void SetProgress( float vProgress );
	/** Show the hover look (ToastStack sets it while the pointer is on
	 *  the toast's window) */
	void SetHovered( bool bHovered );

	/** The height a toast with sInfo takes at vWidth */
	static float GetHeightFor( const ToastInfo& sInfo, float vWidth = WIDTH );

	/** A button along the bottom was clicked (0 is the first) */
	HandlerId on_action( std::function<void( int nAction )> fnHandler );
	/** The toast was clicked, not on a button */
	HandlerId on_clicked( std::function<void()> fnHandler );
	/** The close button was clicked */
	HandlerId on_close( std::function<void()> fnHandler );
	/** The pointer came onto it (true) or left (false) */
	HandlerId on_hover( std::function<void( bool bInside )> fnHandler );
	/** Dragged sideways by vDeltaX (screen points) from where it was
	 *  pressed; bReleased when the button came up */
	HandlerId on_drag( std::function<void( float vDeltaX, bool bReleased )> fnHandler );
	bool remove_handler( HandlerId nId );

	/** Where the close button is (an invalid Rect without one) */
	Rect GetCloseRect() const;

	virtual Point GetPreferredSize( bool bLargest ) const;
	virtual void Paint( const Rect& cUpdateRect );
	virtual void Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );
	virtual void FrameSized( const Point& cDelta );
	virtual void MouseDown( const Point& cPosition, uint32 nButtons );
	virtual void MouseUp( const Point& cPosition, uint32 nButtons, Message* pcData );
	virtual void MouseMove( const Point& cPosition, int nCode, uint32 nButtons, Message* pcData );

private:
	ToastView( const ToastView& );
	ToastView& operator=( const ToastView& );

	void _Layout();

	class Private;
	Private* m;
};

/** \brief Toasts in a corner of the screen.
 * \ingroup gui
 * \par Description:
 *	Show() puts a toast up and returns its id.  Toasts stack from a corner
 *	of the screen (top right by default), the newest nearest the corner;
 *	past GetMaxVisible() they wait in a queue and come up as others go.
 *	Each slides and fades in, and goes after its ToastInfo::nTimeout
 *	(the time stops while the pointer is on it), when its close button is
 *	clicked, when it is dragged sideways off its place, when one of its
 *	buttons or the toast itself is clicked, or on Dismiss().
 * \par
 *	Each toast has a window of its own: borderless, cut to the look's
 *	card (ControlLook::ToastPath()), and kept in front.  The fade is the
 *	window's shape mask made see-through, which needs the appserver's
 *	compositing (without it the toast only slides).  The animations and
 *	timeouts run on a timer of the stack's own looper; the on_*() handlers
 *	run on that looper's thread, never with a window locked.
 * \par
 *	For tests, a stack made with bWindows false makes no windows or
 *	looper: Advance() moves its clock, and the handlers run in the calls
 *	that cause them.
 *****************************************************************************/
class ToastStack
{
public:
	enum Corner { TOP_RIGHT, TOP_LEFT, BOTTOM_RIGHT, BOTTOM_LEFT };
	/** Why a toast went */
	enum DismissReason
	{
		TIMEOUT,	///< Its time ran out
		USER,		///< Closed, dragged away, or clicked (the toast or a button)
		PROGRAM		///< Dismiss() or DismissAll()
	};

	ToastStack( bool bWindows = true );
	~ToastStack();

	/** A stack for the whole application, made on first use */
	static ToastStack* Get();

	/** Put a toast up (or in the queue).  \return Its id (> 0) */
	int Show( const ToastInfo& sInfo );
	/** Change a toast that is up or queued; its timeout starts again.
	 *  \return False if there is no such toast */
	bool Update( int nId, const ToastInfo& sInfo );
	/** Just the progress bar (0 to 1; below 0 hides it) */
	bool SetProgress( int nId, float vProgress );
	/** Take a toast down (PROGRAM).  \return False if there is no such toast */
	bool Dismiss( int nId );
	/** Take every toast down, the queued ones too */
	void DismissAll();

	/** Whether toast nId is up (not queued, not gone or going) */
	bool IsShown( int nId ) const;
	/** Whether toast nId waits in the queue */
	bool IsQueued( int nId ) const;
	int GetShownCount() const;
	int GetQueuedCount() const;

	void SetCorner( Corner eCorner );
	Corner GetCorner() const;
	/** How many toasts are up at once (default 4); the rest wait */
	void SetMaxVisible( int nCount );
	int GetMaxVisible() const;
	/** The screen to stack in (default: the desktop's) */
	void SetScreen( const Rect& cScreen );

	/** A button was clicked: (id, button, 0 is the first) */
	HandlerId on_action( std::function<void( int nId, int nAction )> fnHandler );
	/** The toast itself was clicked */
	HandlerId on_clicked( std::function<void( int nId )> fnHandler );
	/** A toast went, and why */
	HandlerId on_dismissed( std::function<void( int nId, DismissReason eReason )> fnHandler );
	bool remove_handler( HandlerId nId );

	/** Where toasts of cSizes (oldest first) go in cScreen, from eCorner:
	 *  vMargin from the screen's edges, vSpacing apart, the newest nearest
	 *  the corner.  The frames are in the same order as cSizes */
	static std::vector<Rect> Place( const Rect& cScreen, Corner eCorner, const std::vector<Point>& cSizes,
					float vMargin = MARGIN, float vSpacing = SPACING );

	/** Run the clock to nNow (microseconds; any start) without windows,
	 *  for tests: timeouts, animations and the queue */
	void Advance( bigtime_t nNow );
	/** As the toast's view does, for tests without windows */
	void PointerOver( int nId, bool bInside );
	void Clicked( int nId );
	void ActionClicked( int nId, int nAction );
	void CloseClicked( int nId );
	void Dragged( int nId, float vDeltaX, bool bReleased );
	/** Where a shown toast is now (its window's frame), for tests */
	Rect GetFrame( int nId ) const;
	/** How far in a shown toast is: 0 hidden to 1 fully shown */
	float GetOpacity( int nId ) const;

	static const float MARGIN;
	static const float SPACING;
	static const bigtime_t ANIMATION_TIME;	///< Sliding and fading, in microseconds
	static const float DRAG_DISMISS;		///< How far a drag must go to dismiss

private:
	ToastStack( const ToastStack& );
	ToastStack& operator=( const ToastStack& );

	class Private;
	Private* m;
};

}	// namespace os

#endif	// __F_GUI_TOAST_H__
