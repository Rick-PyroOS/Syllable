/*  libos - os::GaugeView and os::RingGauge, dials for one number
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

#ifndef __F_GUI_GAUGEVIEW_H__
#define __F_GUI_GAUGEVIEW_H__

#include <gui/view.h>
#include <graphics/colour.h>

#include <vector>

namespace os
{

/** A dial with a needle, like a speedometer.
 * \ingroup gui
 * \par Description:
 *	The scale runs from GetMin() to GetMax() between two angles, in
 *	degrees clockwise from 12 o'clock: -135 to 135 by default, open at the
 *	bottom.  Major ticks (every SetTicks() step) carry labels, minor
 *	ticks fall between them.  Coloured bands mark ranges ("green to 60,
 *	amber to 85, red above").  Under the hub: the value with its units,
 *	and a caption.
 * \par
 *	SetValue() swings the needle there with os::animate (ANIM_COUNT from
 *	the control look; at once with motion off or without a window).
 *	Values outside the range pin the needle at the ends.
 * \par
 *	Both dials are transparent views (WID_TRANSPARENT): the parent shows
 *	round them.
 * \code
 *	os::GaugeView* pcCPU = new os::GaugeView( Rect(), "cpu" );
 *	pcCPU->SetRange( 0, 100 );
 *	pcCPU->SetTicks( 10, 1 );
 *	pcCPU->AddBand( 85, 100, graphics::Colour( 0.9, 0.26, 0.2 ) );
 *	pcCPU->SetUnits( "%" );
 *	pcCPU->SetCaption( "CPU" );
 *	pcCPU->SetValue( 42 );
 * \endcode
 *****************************************************************************/
class GaugeView : public View
{
public:
	struct Band
	{
		double vFrom;
		double vTo;
		graphics::Colour cColour;
	};

	GaugeView( const Rect& cFrame, const String& cName, uint32 nResizeMask = CF_FOLLOW_LEFT | CF_FOLLOW_TOP,
		   uint32 nFlags = WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE );
	~GaugeView();

	void SetRange( double vMin, double vMax );
	double GetMin() const;
	double GetMax() const;
	/** The ends of the scale, in degrees clockwise from 12 o'clock */
	void SetAngles( float vStart, float vEnd );
	/** The value: the needle swings to it (bAnimate) or jumps */
	void SetValue( double vValue, bool bAnimate = true );
	double GetValue() const;
	/** Where the needle points now, while it swings */
	double GetShownValue() const;

	void AddBand( double vFrom, double vTo, const graphics::Colour& cColour );
	void ClearBands();
	/** A labelled tick every vMajor, nMinor ticks between */
	void SetTicks( double vMajor, int nMinor );
	void SetUnits( const String& cUnits );
	void SetCaption( const String& cCaption );
	/** Digits after the point in the value (the labels have as many as
	 *  the ticks need) */
	void SetDecimals( int nDecimals );

	/** The needle's angle for vValue, degrees from 12 o'clock, clamped */
	float ValueToAngle( double vValue ) const;
	static float MapValueToAngle( double vValue, double vMin, double vMax, float vStart, float vEnd );

	virtual Point GetPreferredSize( bool bLargest ) const;
	virtual void Paint( const Rect& cUpdateRect );
	virtual void Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );
	virtual void FrameSized( const Point& cDelta );

	class Private;
private:
	GaugeView( const GaugeView& );
	GaugeView& operator=( const GaugeView& );
	Private* m;
};

/** A ring that fills to a value, with the value in the middle.
 * \ingroup gui
 * \par Description:
 *	A track (the whole sweep, faint) and over it the value's arc, round
 *	ended.  The sweep starts at SetAngles()' start (degrees clockwise from
 *	12 o'clock; 0 by default) and goes round SetAngles()' sweep (360: a
 *	full ring; 270 leaves a gap).  In the middle: the value large, its
 *	units, and a caption.
 * \par
 *	The arc is the colour SetColour() gives, or with SetThresholds() the
 *	look's level colours: fine, warning past the first, bad past the
 *	second (ControlLook::GetLevelColour()).  SetNeedle() adds a marker
 *	at the value.  SetValue() animates as GaugeView's does.
 *****************************************************************************/
class RingGauge : public View
{
public:
	RingGauge( const Rect& cFrame, const String& cName, uint32 nResizeMask = CF_FOLLOW_LEFT | CF_FOLLOW_TOP,
		   uint32 nFlags = WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE );
	~RingGauge();

	void SetRange( double vMin, double vMax );
	double GetMin() const;
	double GetMax() const;
	/** Where the ring starts (degrees clockwise from 12 o'clock) and how
	 *  far round it goes (up to 360) */
	void SetAngles( float vStart, float vSweep );
	void SetValue( double vValue, bool bAnimate = true );
	double GetValue() const;
	double GetShownValue() const;

	/** The ring's width; 0: a tenth of its size */
	void SetThickness( float vThickness );
	void SetColour( const graphics::Colour& cColour );
	/** Coloured by level: warning from vWarning, bad from vBad */
	void SetThresholds( double vWarning, double vBad );
	void ClearThresholds();
	/** 0 fine, 1 warning, 2 bad (0 without thresholds) */
	int GetLevel() const;
	void SetNeedle( bool bNeedle );
	void SetUnits( const String& cUnits );
	void SetCaption( const String& cCaption );
	void SetDecimals( int nDecimals );

	/** The end of the value's arc for vValue, degrees from 12 o'clock */
	float ValueToAngle( double vValue ) const;

	virtual Point GetPreferredSize( bool bLargest ) const;
	virtual void Paint( const Rect& cUpdateRect );
	virtual void Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics );
	virtual void FrameSized( const Point& cDelta );

	class Private;
private:
	RingGauge( const RingGauge& );
	RingGauge& operator=( const RingGauge& );
	Private* m;
};

}	// namespace os

#endif	// __F_GUI_GAUGEVIEW_H__
