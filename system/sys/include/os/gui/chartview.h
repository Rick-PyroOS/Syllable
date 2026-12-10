/*  libos - os::ChartView, line and area charts of numbers over time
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

#ifndef __F_GUI_CHARTVIEW_H__
#define __F_GUI_CHARTVIEW_H__

#include <gui/view.h>
#include <graphics/colour.h>

#include <functional>
#include <vector>

namespace os
{

/** A chart of one or more series of numbers: lines, filled or not.
 * \ingroup gui
 * \par Description:
 *	Each series has a name, a colour and an optional fill under its line.
 *	The data is either a rolling window (SetCapacity(), then AddSample()
 *	as each value comes: the oldest drops off the left) or a fixed set
 *	(SetData()).  The value axis has nice ticks (1, 2 or 5 times a power
 *	of ten) with a grid and a units suffix ("%", " MB/s"); its range is
 *	the data's unless SetRange() fixes it.  Optional: a legend, a footer
 *	with each series' current, minimum, average and maximum, and on hover a
 *	crosshair with the values there in a tooltip.
 * \par
 *	SetSparkline( true ) leaves only the lines: no axes, grid, legend or
 *	footer, for a small chart in a table cell or a status bar.
 * \code
 *	os::ChartView* pcCPU = new os::ChartView( Rect(), "cpu" );
 *	pcCPU->SetCapacity( 60 );
 *	pcCPU->SetRange( 0, 100 );
 *	pcCPU->SetUnits( "%" );
 *	int nUser = pcCPU->AddSeries( "User", graphics::Colour( 0.91, 0.26, 0.18 ), true );
 *	...each second: pcCPU->AddSample( nUser, vUserPercent );
 * \endcode
 * \par
 *	Colours from GetSeriesColour() (ControlLook::GetChartColour()) fit
 *	the theme.
 *****************************************************************************/
class ChartView : public View
{
public:
	/** What a series is now: its last value and the rest, over the data
	 *  there is */
	struct Stats
	{
		double vCurrent;
		double vMin;
		double vAverage;
		double vMax;
		int nCount;
	};
	typedef std::function<void( int nIndex )> HoverHandler;

	ChartView( const Rect& cFrame, const String& cName, uint32 nResizeMask = CF_FOLLOW_LEFT | CF_FOLLOW_TOP,
		   uint32 nFlags = WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE );
	~ChartView();

	// Series
	/** A new series; returns its number (from 0) */
	int AddSeries( const String& cName, const graphics::Colour& cColour, bool bFill = false );
	/** A new series in the theme's colour for its number */
	int AddSeries( const String& cName, bool bFill = false );
	int GetSeriesCount() const;
	void SetSeriesColour( int nSeries, const graphics::Colour& cColour );
	graphics::Colour GetSeriesColour( int nSeries ) const;
	void SetSeriesFill( int nSeries, bool bFill );
	void SetSeriesVisible( int nSeries, bool bVisible );
	String GetSeriesName( int nSeries ) const;
	/** Stack the series: each drawn on top of the ones before (for parts
	 *  of a whole, like user and system time) */
	void SetStacked( bool bStacked );

	// Data
	/** A rolling window of nCount samples per series (0: no limit) */
	void SetCapacity( int nCount );
	int GetCapacity() const;
	/** The next value of a series; past the capacity the oldest goes */
	void AddSample( int nSeries, double vValue );
	/** The next value of every series at once, in order */
	void AddSamples( const std::vector<double>& cValues );
	/** A whole series at once */
	void SetData( int nSeries, const std::vector<double>& cValues );
	const std::vector<double>& GetData( int nSeries ) const;
	void Clear();
	Stats GetStats( int nSeries ) const;

	// Axes
	/** A fixed value range; SetAutoRange() goes back to the data's */
	void SetRange( double vMin, double vMax );
	void SetAutoRange();
	/** The range drawn: the fixed one, or the data's widened to nice ticks */
	void GetDisplayRange( double* pvMin, double* pvMax ) const;
	void SetUnits( const String& cSuffix );
	String GetUnits() const;
	/** Digits after the point in labels (-1: as the ticks need) */
	void SetDecimals( int nDecimals );
	/** Seconds between samples, for the time labels under the chart ("60s
	 *  ago" to "now"); 0 labels nothing */
	void SetSampleInterval( double vSeconds );
	void SetTitle( const String& cTitle );

	// What shows
	void SetGrid( bool bGrid );
	void SetLegend( bool bLegend );
	void SetFooter( bool bFooter );
	void SetCrosshair( bool bCrosshair );
	void SetSparkline( bool bSparkline );
	bool IsSparkline() const;

	/** Called with the sample under the pointer, -1 when it leaves */
	HandlerId on_hover( HoverHandler fnHandler );
	bool remove_handler( HandlerId nId );

	// Geometry, for tests and for drawing over the chart
	/** Where the lines go, in the view */
	Rect GetPlotRect() const;
	/** Sample nIndex of nCount at vValue, in the view */
	Point ValueToPoint( int nIndex, int nCount, double vValue ) const;
	/** The sample nearest x, -1 outside the plot */
	int IndexAt( float x ) const;
	/** The sample under the crosshair, -1 for none */
	int GetHoverIndex() const;

	/** "Nice" tick values covering vMin to vMax, at most about nMaxTicks:
	 *  steps of 1, 2 or 5 times a power of ten.  *pvStep gets the step */
	static std::vector<double> NiceTicks( double vMin, double vMax, int nMaxTicks, double* pvStep = NULL );
	/** The nice number near vValue: rounded (bRound) or the next above */
	static double NiceNumber( double vValue, bool bRound );
	/** vValue as a label: nDecimals after the point and the suffix */
	static String FormatValue( double vValue, int nDecimals, const String& cUnits );

	virtual Point GetPreferredSize( bool bLargest ) const;
	virtual void Paint( const Rect& cUpdateRect );
	virtual void Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );
	virtual void MouseMove( const Point& cNewPos, int nCode, uint32 nButtons, Message* pcData );
	virtual void FrameSized( const Point& cDelta );
	virtual void DetachedFromWindow();

	class Private;
private:
	ChartView( const ChartView& );
	ChartView& operator=( const ChartView& );
	void _Changed();
	void _ShowTip();
	Private* m;
};

}	// namespace os

#endif	// __F_GUI_CHARTVIEW_H__
