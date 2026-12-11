/*  libsyllable.so - the highlevel API library for Syllable
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#ifndef __F_GUI_TIMEFIELD_H__
#define __F_GUI_TIMEFIELD_H__

#include <gui/view.h>
#include <util/invoker.h>
#include <util/callbacklist.h>

#include <functional>

namespace os
{
#if 0	// Fool Emacs auto-indent
}
#endif

/** A time of day, in a field: hours, minutes, optionally seconds and AM/PM.
 * \ingroup gui
 * \par Description:
 *	The field shows each part of the time as its own segment.  A click or
 *	the left and right arrow keys pick a segment; the up and down arrow
 *	keys, the mouse wheel and the stepper at the right change it; digits
 *	type it, moving to the next segment when it is complete; A and P pick
 *	AM and PM.  The hour is kept from 0 to 23 whether or not the field
 *	shows it on a 12 hour clock.
 *
 *	When the time changes, the Invoker message (if any) is sent with
 *	"hour", "minute" and "second" (int32), and on_time_changed() handlers
 *	run.
 * \sa DateView, CalendarView
 *****************************************************************************/
class TimeField : public View, public Invoker
{
public:
	/** The parts of the time, in the order they show. */
	enum Segment
	{
		SEGMENT_HOUR,
		SEGMENT_MINUTE,
		SEGMENT_SECOND,
		SEGMENT_AMPM
	};

	typedef std::function<void( int nHour, int nMinute, int nSecond )> ChangeHandler;

	TimeField( const Rect& cFrame, const String& cName, Message* pcMessage = NULL,
			   uint32 nResizeMask = CF_FOLLOW_LEFT | CF_FOLLOW_TOP,
			   uint32 nFlags = WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE );
	~TimeField();

	/** Set the time.  Out of range values are wrapped into range.
	 *  Only with bNotify are the message sent and the handlers run. */
	void	SetTime( int nHour, int nMinute, int nSecond = 0, bool bNotify = false );
	int		GetHour() const;	///< 0 to 23
	int		GetMinute() const;
	int		GetSecond() const;

	/** Show (and edit) seconds.  Off by default. */
	void	SetShowSeconds( bool bShow );
	bool	GetShowSeconds() const;

	/** Show a 12 hour clock with AM/PM, or a 24 hour one (the default). */
	void	Set24Hour( bool b24Hour );
	bool	Is24Hour() const;

	/** How far a step (arrow key, wheel, stepper) moves the minutes: 1 by default. */
	void	SetMinuteStep( int nStep );
	int		GetMinuteStep() const;

	void	SetEnable( bool bEnable = true );
	bool	IsEnabled() const;

	/** The segment the keys change. */
	void	SetSegment( Segment eSegment );
	Segment	GetSegment() const;
	/** Where a segment is drawn, in the field's coordinates (an empty
	 *  rectangle for one that doesn't show). */
	Rect	GetSegmentFrame( Segment eSegment ) const;

	/** Step the current segment by nSteps, as the up arrow key does for 1.
	 *  Notifies. */
	void	Step( int nSteps );

	/** Call fnHandler when the user changes the time (or SetTime( ..., true )).
	 * \return An id for remove_handler(). */
	HandlerId	on_time_changed( ChangeHandler fnHandler );
	bool		remove_handler( HandlerId nId );

	uint32	GetLookState() const;

	virtual Point	GetPreferredSize( bool bLargest ) const;
	virtual void	Paint( const Rect& cUpdateRect );
	virtual void	Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );
	virtual void	MouseMove( const Point& cNewPos, int nCode, uint32 nButtons, Message* pcData );
	virtual void	MouseDown( const Point& cPosition, uint32 nButtons );
	virtual void	MouseUp( const Point& cPosition, uint32 nButtons, Message* pcData );
	virtual void	KeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers );
	virtual void	WheelMoved( const Point& cDelta );
	virtual void	Activated( bool bIsActive );
	virtual void	AllAttached();

private:
	TimeField( const TimeField& );
	TimeField& operator=( const TimeField& );

	class Private;
	Private* m;
};

}

#endif // __F_GUI_TIMEFIELD_H__
