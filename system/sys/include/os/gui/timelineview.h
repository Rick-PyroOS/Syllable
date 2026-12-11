/*  libos - os::TimelineView, tracks of samples over time with a ruler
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

#ifndef __F_GUI_TIMELINEVIEW_H__
#define __F_GUI_TIMELINEVIEW_H__

#include <gui/view.h>
#include <graphics/colour.h>

#include <functional>
#include <vector>

namespace os
{

class Bitmap;

/** Tracks of samples along a time ruler, as a profiler shows them.
 * \ingroup gui
 * \par Description:
 *	Each track is one row: a label column on the left (an icon and a
 *	name) and its samples as density bars, one bar per sample, taller
 *	where the value is higher.  A track's samples are spread evenly over
 *	the timeline's whole time (SetDuration()), so a track of 1000 samples
 *	over 10 seconds has one every 10 ms.  The tracks stack down the view
 *	in the order they were added.
 * \par
 *	Along the top: a ruler of nice time ticks ("0 s", "250 ms", ...).
 *	The wheel zooms in and out about the pointer; Shift and the wheel, or
 *	a drag on the ruler, pans.  A drag over the tracks selects a time
 *	range, drawn in the selection colour; on_range_selected() gets it when
 *	the button comes up.  A click without a drag clears it.
 * \code
 *	os::TimelineView* pcTime = new os::TimelineView( Rect(), "time" );
 *	pcTime->SetDuration( 12.0 );
 *	int nMain = pcTime->AddTrack( "Main thread" );
 *	pcTime->SetTrackData( nMain, cSamples );
 *	pcTime->on_range_selected( []( double vStart, double vEnd ) { ... } );
 * \endcode
 *****************************************************************************/
class TimelineView : public View
{
public:
	typedef std::function<void( double vStart, double vEnd )> RangeHandler;

	TimelineView( const Rect& cFrame, const String& cName, uint32 nResizeMask = CF_FOLLOW_LEFT | CF_FOLLOW_TOP,
		      uint32 nFlags = WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE );
	~TimelineView();

	// Tracks
	/** A new track at the bottom; returns its number.  pcIcon is not
	 *  owned (and may be NULL) */
	int AddTrack( const String& cName, Bitmap* pcIcon = NULL );
	int AddTrack( const String& cName, const graphics::Colour& cColour, Bitmap* pcIcon = NULL );
	int GetTrackCount() const;
	void SetTrackData( int nTrack, const std::vector<double>& cSamples );
	const std::vector<double>& GetTrackData( int nTrack ) const;
	/** The value a full-height bar stands for; 0 (the default): the
	 *  track's own largest */
	void SetTrackMax( int nTrack, double vMax );
	void SetTrackColour( int nTrack, const graphics::Colour& cColour );
	void SetTrackHeight( float vHeight );
	void ClearTracks();
	/** The track at a y position, -1 for none */
	int TrackAt( float y ) const;

	// Time
	/** The whole time, in seconds, from 0 */
	void SetDuration( double vSeconds );
	double GetDuration() const;
	/** What is shown, clamped to the duration and to at most 2000 times
	 *  closer than the whole */
	void SetVisibleRange( double vStart, double vEnd );
	void GetVisibleRange( double* pvStart, double* pvEnd ) const;
	/** Zoom by vFactor (>1: closer) keeping the time at vAnchor where it is */
	void Zoom( double vFactor, double vAnchor );
	/** Move the visible range by vSeconds */
	void Pan( double vSeconds );
	void ShowAll();

	// Selection
	void SetSelection( double vStart, double vEnd );
	/** False when nothing is selected */
	bool GetSelection( double* pvStart, double* pvEnd ) const;
	void ClearSelection();
	HandlerId on_range_selected( RangeHandler fnHandler );
	bool remove_handler( HandlerId nId );

	// Geometry
	float GetLabelWidth() const;
	void SetLabelWidth( float vWidth );
	/** Where the bars go: right of the labels, under the ruler */
	Rect GetTrackArea() const;
	/** A time to an x position in the view, and back */
	float TimeToX( double vTime ) const;
	double XToTime( float x ) const;
	/** The same, for any visible range and track area */
	static float MapTimeToX( double vTime, double vStart, double vEnd, float vLeft, float vRight );
	static double MapXToTime( float x, double vStart, double vEnd, float vLeft, float vRight );
	/** A time as a ruler label: "1.5 s", "250 ms", "40 µs" */
	static String FormatTime( double vSeconds, double vStep );

	virtual Point GetPreferredSize( bool bLargest ) const;
	virtual void Paint( const Rect& cUpdateRect );
	virtual void Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );
	virtual void MouseDown( const Point& cPosition, uint32 nButtons );
	virtual void MouseMove( const Point& cNewPos, int nCode, uint32 nButtons, Message* pcData );
	virtual void MouseUp( const Point& cPosition, uint32 nButtons, Message* pcData );
	virtual void WheelMoved( const Point& cDelta );
	virtual void FrameSized( const Point& cDelta );

	class Private;
private:
	TimelineView( const TimelineView& );
	TimelineView& operator=( const TimelineView& );
	Private* m;
};

}	// namespace os

#endif	// __F_GUI_TIMELINEVIEW_H__
