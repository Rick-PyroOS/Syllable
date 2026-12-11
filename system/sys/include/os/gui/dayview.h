/*  DayView - one day's schedule: the hours down the side, the day's events
 *  as blocks beside them.
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#ifndef __F_GUI_DAYVIEW_H__
#define __F_GUI_DAYVIEW_H__

#include <gui/view.h>
#include <util/datetime.h>
#include <util/callbacklist.h>
#include <util/string.h>
#include <graphics/colour.h>

#include <functional>
#include <vector>

namespace os
{

/** One day's schedule.
 * \ingroup gui
 * \par Description:
 *	The hours of the day run down the left, with a line at each hour and a
 *	fainter one at each slot (SetSlotMinutes()).  The day's events are
 *	rounded blocks beside them, from their start to their end; events at
 *	the same time share the width, side by side.  All-day events go in a
 *	strip across the top.  When the day is today a line marks the time.
 * \par
 *	Clicking an empty slot calls the on_slot_clicked() handlers with its
 *	time; clicking an event selects it and calls on_event_clicked(), and a
 *	double click on_event_double_clicked().  The keyboard moves too: up and
 *	down a slot (or to the next event), Tab from one event to the next,
 *	Return as a double click, Escape to clear the selection.
 * \par
 *	The view scrolls (its own scroll bar, or the mouse wheel);
 *	ScrollToTime() shows a time.  The control look draws it
 *	(graphics::ControlLook::DrawScheduleGrid(), DrawEventBlock() and
 *	DrawNowLine()).
 * \sa os::CalendarView
 *****************************************************************************/
class DayView : public View
{
public:
	/** A slot was clicked: its time, on the shown day */
	typedef std::function<void( const os::DateTime& )> SlotHandler;
	/** An event was clicked (or double clicked): its id */
	typedef std::function<void( int )> EventHandler;

	DayView( const Rect& cFrame, const String& cName, const DateTime& cDate = DateTime::Now(),
		 uint32 nResizeMask = CF_FOLLOW_ALL, uint32 nFlags = WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE );
	~DayView();

	/** Show cDate's day (its time doesn't matter) */
	void SetDate( const DateTime& cDate );
	DateTime GetDate() const;

	/** Hours as 0-23 ("14:00") or 1-12 with AM and PM ("2 PM") */
	void Set24Hour( bool b24Hour );
	bool Is24Hour() const;

	/** The fainter lines, and what a click or the arrow keys step by: 15,
	 *  30 (the default) or 60 minutes */
	void SetSlotMinutes( int nMinutes );
	int GetSlotMinutes() const;

	/** How tall an hour is; 48 by default */
	void SetHourHeight( float vHeight );
	float GetHourHeight() const;

	/** Add an event from cStart to cEnd.  It shows on every day it covers.
	 *  \return Its id */
	int AddEvent( const DateTime& cStart, const DateTime& cEnd, const String& cTitle, const graphics::Colour& cColour );
	/** Add an event for the whole of cDate's day, shown in the strip at the top */
	int AddAllDayEvent( const DateTime& cDate, const String& cTitle, const graphics::Colour& cColour );
	bool RemoveEvent( int nId );
	void ClearEvents();
	int GetEventCount() const;
	/** The event's title, start and end; false when there is no such event */
	bool GetEvent( int nId, String* pcTitle, DateTime* pcStart, DateTime* pcEnd ) const;

	/** Select an event (-1: none), as a click would but without the handlers */
	void SelectEvent( int nId );
	int GetSelectedEvent() const;

	/** Scroll so nHour:nMinute is near the top */
	void ScrollToTime( int nHour, int nMinute = 0 );

	/** Disabled, the day is drawn faded and takes no clicks or keys */
	void SetEnabled( bool bEnabled );
	bool IsEnabled() const;

	HandlerId on_slot_clicked( SlotHandler fnHandler );
	HandlerId on_event_clicked( EventHandler fnHandler );
	HandlerId on_event_double_clicked( EventHandler fnHandler );
	/** Remove a handler added with one of the on_*() above, or View's */
	bool remove_handler( HandlerId nId );

	// The layout's maths, without a window (and for tests)

	/** An event's minutes on the shown day, from midnight */
	struct Span
	{
		int nId;
		double vStart;
		double vEnd;
	};
	/** Where an event goes across: column nColumn of nColumns */
	struct Column
	{
		int nId;
		int nColumn;
		int nColumns;
	};
	/** Side by side columns for events that overlap.  Events that overlap
	 *  one another, directly or through others, share the width: each takes
	 *  the first column free at its start.  Events touching end to start
	 *  don't overlap.  In the order of cSpans. */
	static std::vector<Column> PlaceEvents( const std::vector<Span>& cSpans );
	/** The y of vMinutes after midnight, from the top of the hours */
	static float MinutesToY( double vMinutes, float vHourHeight );
	/** The minutes after midnight at y from the top of the hours, down to a
	 *  multiple of nSnapMinutes (when > 0), inside the day */
	static double YToMinutes( float y, float vHourHeight, int nSnapMinutes );
	/** An hour's label: "09:00" or "9 AM" */
	static String HourLabel( int nHour, bool b24Hour );

	// View
	virtual void Paint( const Rect& cUpdateRect );
	virtual void Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );
	virtual void FrameSized( const Point& cDelta );
	virtual void AttachedToWindow();
	virtual void DetachedFromWindow();
	virtual void MouseDown( const Point& cPosition, uint32 nButtons );
	virtual void MouseMove( const Point& cPosition, int nCode, uint32 nButtons, Message* pcData );
	virtual void KeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers );
	virtual void WheelMoved( const Point& cDelta );
	virtual void Activated( bool bIsActive );
	virtual void HandleMessage( Message* pcMessage );
	virtual void TimerTick( int nID );
	virtual Point GetPreferredSize( bool bLargest ) const;

private:
	DayView( const DayView& );
	DayView& operator=( const DayView& );

	class Private;
	Private* m;
};

}

#endif
