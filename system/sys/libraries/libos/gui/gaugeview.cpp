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

#include <gui/gaugeview.h>
#include <gui/chartview.h>
#include <gui/animate.h>
#include <gui/window.h>
#include <graphics/controllook.h>
#include "chartsupport.h"

#include <stdio.h>
#include <math.h>
#include <algorithm>

using namespace os;
using namespace os_priv;

namespace
{

// Degrees from 12 o'clock, clockwise, to cairo's radians from 3 o'clock
double to_radians( float vDegrees )
{
	return ( double( vDegrees ) - 90.0 ) * M_PI / 180.0;
}

Point on_circle( const Point& c, float r, float vDegrees )
{
	const double a = to_radians( vDegrees );
	return Point( float( c.x + r * cos( a ) ), float( c.y + r * sin( a ) ) );
}

// The needle to a new value: animated in a window, at once out of one
void swing( View* pcView, Animation& cSwing, double& vShown, double vTarget, bool bAnimate )
{
	cSwing.cancel();
	if( !bAnimate || pcView->GetWindow() == NULL || vShown == vTarget )
	{
		vShown = vTarget;
		pcView->Invalidate();
		pcView->Flush();
		return;
	}
	double* pvShown = &vShown;
	cSwing = animate( vShown, vTarget, [pcView, pvShown]( double v ) {
		*pvShown = v;
		pcView->Invalidate();
	} ).on( Animator::ForLooper( pcView->GetLooper() ) ).owner( pcView ).kind( ANIM_COUNT );
}

// Dials are round: what is behind them shows in the corners
uint32 dial_flags( uint32 nFlags )
{
	return ( nFlags | WID_TRANSPARENT ) & ~WID_CLEAR_BACKGROUND;
}

String value_text( double v, int nDecimals )
{
	if( fabs( v ) < 1e-9 )
		v = 0.0;	// Not "-0"
	return ChartView::FormatValue( v, nDecimals, "" );
}

}	// namespace

// ---------------------------------------------------------------------------
// GaugeView
// ---------------------------------------------------------------------------

class GaugeView::Private
{
public:
	double vMin = 0.0, vMax = 100.0;
	float vStart = -135.0f, vEnd = 135.0f;
	double vValue = 0.0;
	double vShown = 0.0;
	std::vector<Band> cBands;
	double vMajor = 0.0;	// 0: nice ticks for the range
	int nMinor = 4;
	String cUnits;
	String cCaption;
	int nDecimals = 0;
	Animation cSwing;
};

GaugeView::GaugeView( const Rect& cFrame, const String& cName, uint32 nResizeMask, uint32 nFlags )
	: View( cFrame, cName, nResizeMask, dial_flags( nFlags ) )
{
	m = new Private;
}

GaugeView::~GaugeView()
{
	delete m;
}

void GaugeView::SetRange( double vMin, double vMax )
{
	if( vMax < vMin )
		std::swap( vMin, vMax );
	if( vMax == vMin )
		vMax = vMin + 1.0;
	m->vMin = vMin;
	m->vMax = vMax;
	Invalidate();
	Flush();
}

double GaugeView::GetMin() const
{
	return m->vMin;
}

double GaugeView::GetMax() const
{
	return m->vMax;
}

void GaugeView::SetAngles( float vStart, float vEnd )
{
	m->vStart = vStart;
	m->vEnd = vEnd;
	Invalidate();
	Flush();
}

void GaugeView::SetValue( double vValue, bool bAnimate )
{
	m->vValue = vValue;
	swing( this, m->cSwing, m->vShown, vValue, bAnimate );
}

double GaugeView::GetValue() const
{
	return m->vValue;
}

double GaugeView::GetShownValue() const
{
	return m->vShown;
}

void GaugeView::AddBand( double vFrom, double vTo, const graphics::Colour& cColour )
{
	Band s = { std::min( vFrom, vTo ), std::max( vFrom, vTo ), cColour };
	m->cBands.push_back( s );
	Invalidate();
	Flush();
}

void GaugeView::ClearBands()
{
	m->cBands.clear();
	Invalidate();
	Flush();
}

void GaugeView::SetTicks( double vMajor, int nMinor )
{
	m->vMajor = std::max( 0.0, vMajor );
	m->nMinor = std::max( 0, nMinor );
	Invalidate();
	Flush();
}

void GaugeView::SetUnits( const String& cUnits )
{
	m->cUnits = cUnits;
	Invalidate();
	Flush();
}

void GaugeView::SetCaption( const String& cCaption )
{
	m->cCaption = cCaption;
	Invalidate();
	Flush();
}

void GaugeView::SetDecimals( int nDecimals )
{
	m->nDecimals = std::max( 0, nDecimals );
	Invalidate();
	Flush();
}

float GaugeView::MapValueToAngle( double vValue, double vMin, double vMax, float vStart, float vEnd )
{
	if( vMax <= vMin )
		return vStart;
	const double t = std::max( 0.0, std::min( 1.0, ( vValue - vMin ) / ( vMax - vMin ) ) );
	return float( vStart + ( vEnd - vStart ) * t );
}

float GaugeView::ValueToAngle( double vValue ) const
{
	return MapValueToAngle( vValue, m->vMin, m->vMax, m->vStart, m->vEnd );
}

Point GaugeView::GetPreferredSize( bool bLargest ) const
{
	return bLargest ? Point( COORD_MAX, COORD_MAX ) : Point( 100.0f, 100.0f );
}

void GaugeView::Paint( const Rect& cUpdateRect )
{
	// Drawn in Paint( const Rect&, graphics::Graphics& )
}

void GaugeView::Paint( const Rect& cUpdateRect, graphics::Graphics& g )
{
	const Rect cBounds = GetBounds();
	const graphics::Colour cFace( graphics::Colour::COL_TEXT_BACKGROUND );
	const graphics::Colour cText( graphics::Colour::COL_TEXT );
	const graphics::Colour cAccent( graphics::Colour::COL_SELECTION );
	g.SetOperator( graphics::OPERATOR_OVER );	// Over the parent: the view is transparent

	const float vSize = std::min( cBounds.Width(), cBounds.Height() ) + 1.0f;
	const Point c( floor( ( cBounds.left + cBounds.right + 1.0f ) * 0.5f ), floor( ( cBounds.top + cBounds.bottom + 1.0f ) * 0.5f ) );
	const float r = vSize * 0.5f - 3.0f;
	if( r < 10.0f )
		return;

	// The face and its rim
	graphics::Shape cFaceShape;
	cFaceShape.Arc( c, r, 0.0, 2.0 * M_PI );
	fill( g, cFace );
	g.FillShape( cFaceShape );
	pen( g, with_alpha( cText, 0.18 ), 1.0 );
	g.DrawShape( cFaceShape );

	// The bands, a band inside the rim
	const float vBandWidth = std::max( 3.0f, r * 0.07f );
	const float vBandR = r - 4.0f - vBandWidth * 0.5f;
	for( const Band& b : m->cBands )
	{
		const float a0 = ValueToAngle( b.vFrom ), a1 = ValueToAngle( b.vTo );
		if( a1 <= a0 )
			continue;
		graphics::Shape cArc;
		cArc.Arc( c, vBandR, to_radians( a0 ), to_radians( a1 ) );
		pen( g, b.cColour, vBandWidth );
		g.DrawShape( cArc );
	}

	// Ticks and their labels
	double vStep = m->vMajor;
	if( vStep <= 0.0 )
		ChartView::NiceTicks( m->vMin, m->vMax, 7, &vStep );
	const float vOuter = r - 4.0f;
	const graphics::GFont cFont = chart_font( std::max( 0.7, std::min( 1.0, r / 90.0 ) ) );
	const int nLabelDecimals = vStep >= 1.0 || vStep <= 0.0 ? 0 : int( ceil( -log10( vStep ) - 1e-9 ) );
	if( vStep > 0.0 )
	{
		const double vFirst = ceil( m->vMin / vStep - 1e-9 ) * vStep;
		for( double v = vFirst; v <= m->vMax + vStep * 1e-6; v += vStep )
		{
			const float a = ValueToAngle( v );
			pen( g, with_alpha( cText, 0.8 ), 1.6 );
			g.DrawLine( on_circle( c, vOuter, a ), on_circle( c, vOuter - std::max( 6.0f, r * 0.12f ), a ) );
			const Point p = on_circle( c, vOuter - std::max( 6.0f, r * 0.12f ) - text_height( cFont ) * 0.85f, a );
			draw_text( g, Rect( p.x - 30.0f, p.y - 10.0f, p.x + 30.0f, p.y + 10.0f ), value_text( v, nLabelDecimals ), cFont,
				   with_alpha( cText, 0.75 ), graphics::TEXTLAYOUT_ALIGN_CENTER );
			// The minor ticks up to the next
			for( int i = 1; i <= m->nMinor && v + vStep * i / ( m->nMinor + 1 ) < m->vMax; ++i )
			{
				const float am = ValueToAngle( v + vStep * i / ( m->nMinor + 1 ) );
				pen( g, with_alpha( cText, 0.45 ), 1.0 );
				g.DrawLine( on_circle( c, vOuter, am ), on_circle( c, vOuter - std::max( 3.0f, r * 0.06f ), am ) );
			}
		}
	}

	// The value and the caption, under the hub
	const graphics::GFont cBig = chart_font( std::max( 0.9, std::min( 1.8, r / 55.0 ) ), true );
	const float vBigH = text_height( cBig );
	const String cValue = value_text( m->vValue, m->nDecimals ) + m->cUnits;
	draw_text( g, Rect( c.x - r, c.y + r * 0.28f, c.x + r, c.y + r * 0.28f + vBigH ), cValue, cBig, cText, graphics::TEXTLAYOUT_ALIGN_CENTER );
	if( m->cCaption != "" )
		draw_text( g, Rect( c.x - r, c.y + r * 0.28f + vBigH, c.x + r, c.y + r * 0.28f + vBigH + text_height( cFont ) + 2.0f ), m->cCaption, cFont,
			   with_alpha( cText, 0.7 ), graphics::TEXTLAYOUT_ALIGN_CENTER );

	// The needle: a long thin taper from the hub, and the hub over it
	const float a = ValueToAngle( m->vShown );
	const float vLength = vOuter - std::max( 4.0f, r * 0.05f );
	const float vHalf = std::max( 2.0f, r * 0.035f );
	graphics::Shape cNeedle;
	cNeedle.MoveTo( on_circle( c, vLength, a ) );
	cNeedle.LineTo( on_circle( c, vHalf, a + 90.0f ) );
	cNeedle.LineTo( on_circle( c, r * 0.12f, a + 180.0f ) );
	cNeedle.LineTo( on_circle( c, vHalf, a - 90.0f ) );
	cNeedle.CloseShape();
	fill( g, cAccent );
	g.FillShape( cNeedle );
	graphics::Shape cHub;
	cHub.Arc( c, std::max( 4.0f, r * 0.08f ), 0.0, 2.0 * M_PI );
	fill( g, mix( cAccent, graphics::Colour( 0, 0, 0 ), 0.25 ) );
	g.FillShape( cHub );
}

void GaugeView::FrameSized( const Point& cDelta )
{
	Invalidate();
	Flush();
}

// ---------------------------------------------------------------------------
// RingGauge
// ---------------------------------------------------------------------------

class RingGauge::Private
{
public:
	double vMin = 0.0, vMax = 100.0;
	float vStart = 0.0f, vSweep = 360.0f;
	double vValue = 0.0;
	double vShown = 0.0;
	float vThickness = 0.0f;
	bool bColour = false;
	graphics::Colour cColour;
	bool bThresholds = false;
	double vWarning = 0.0, vBad = 0.0;
	bool bNeedle = false;
	String cUnits;
	String cCaption;
	int nDecimals = 0;
	Animation cSwing;

	int Level( double v ) const
	{
		if( !bThresholds )
			return 0;
		return v >= vBad ? 2 : v >= vWarning ? 1 : 0;
	}
};

RingGauge::RingGauge( const Rect& cFrame, const String& cName, uint32 nResizeMask, uint32 nFlags )
	: View( cFrame, cName, nResizeMask, dial_flags( nFlags ) )
{
	m = new Private;
}

RingGauge::~RingGauge()
{
	delete m;
}

void RingGauge::SetRange( double vMin, double vMax )
{
	if( vMax < vMin )
		std::swap( vMin, vMax );
	if( vMax == vMin )
		vMax = vMin + 1.0;
	m->vMin = vMin;
	m->vMax = vMax;
	Invalidate();
	Flush();
}

double RingGauge::GetMin() const
{
	return m->vMin;
}

double RingGauge::GetMax() const
{
	return m->vMax;
}

void RingGauge::SetAngles( float vStart, float vSweep )
{
	m->vStart = vStart;
	m->vSweep = std::max( 1.0f, std::min( 360.0f, vSweep ) );
	Invalidate();
	Flush();
}

void RingGauge::SetValue( double vValue, bool bAnimate )
{
	m->vValue = vValue;
	swing( this, m->cSwing, m->vShown, vValue, bAnimate );
}

double RingGauge::GetValue() const
{
	return m->vValue;
}

double RingGauge::GetShownValue() const
{
	return m->vShown;
}

void RingGauge::SetThickness( float vThickness )
{
	m->vThickness = std::max( 0.0f, vThickness );
	Invalidate();
	Flush();
}

void RingGauge::SetColour( const graphics::Colour& cColour )
{
	m->cColour = cColour;
	m->bColour = true;
	Invalidate();
	Flush();
}

void RingGauge::SetThresholds( double vWarning, double vBad )
{
	m->vWarning = vWarning;
	m->vBad = std::max( vWarning, vBad );
	m->bThresholds = true;
	Invalidate();
	Flush();
}

void RingGauge::ClearThresholds()
{
	m->bThresholds = false;
	Invalidate();
	Flush();
}

int RingGauge::GetLevel() const
{
	return m->Level( m->vValue );
}

void RingGauge::SetNeedle( bool bNeedle )
{
	m->bNeedle = bNeedle;
	Invalidate();
	Flush();
}

void RingGauge::SetUnits( const String& cUnits )
{
	m->cUnits = cUnits;
	Invalidate();
	Flush();
}

void RingGauge::SetCaption( const String& cCaption )
{
	m->cCaption = cCaption;
	Invalidate();
	Flush();
}

void RingGauge::SetDecimals( int nDecimals )
{
	m->nDecimals = std::max( 0, nDecimals );
	Invalidate();
	Flush();
}

float RingGauge::ValueToAngle( double vValue ) const
{
	return GaugeView::MapValueToAngle( vValue, m->vMin, m->vMax, m->vStart, m->vStart + m->vSweep );
}

Point RingGauge::GetPreferredSize( bool bLargest ) const
{
	return bLargest ? Point( COORD_MAX, COORD_MAX ) : Point( 72.0f, 72.0f );
}

void RingGauge::Paint( const Rect& cUpdateRect )
{
	// Drawn in Paint( const Rect&, graphics::Graphics& )
}

void RingGauge::Paint( const Rect& cUpdateRect, graphics::Graphics& g )
{
	const Rect cBounds = GetBounds();
	const graphics::Colour cText( graphics::Colour::COL_TEXT );
	g.SetOperator( graphics::OPERATOR_OVER );	// Over the parent: the view is transparent

	const float vSize = std::min( cBounds.Width(), cBounds.Height() ) + 1.0f;
	const Point c( ( cBounds.left + cBounds.right + 1.0f ) * 0.5f, ( cBounds.top + cBounds.bottom + 1.0f ) * 0.5f );
	const float vThick = m->vThickness > 0.0f ? m->vThickness : std::max( 4.0f, floor( vSize * 0.1f ) );
	const float r = vSize * 0.5f - vThick * 0.5f - 2.0f;
	if( r < 6.0f )
		return;

	// The track
	graphics::Shape cTrack;
	cTrack.Arc( c, r, to_radians( m->vStart ), to_radians( m->vStart + m->vSweep ) );
	pen( g, with_alpha( cText, 0.1 ), vThick, m->vSweep >= 360.0f ? graphics::LINE_CAP_BUTT : graphics::LINE_CAP_ROUND );
	g.DrawShape( cTrack );

	// The value's arc, in its level's colour
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	graphics::Colour cArcColour = m->bThresholds ? pcLook->GetLevelColour( this, m->Level( m->vShown ) )
						     : m->bColour ? m->cColour : graphics::Colour( graphics::Colour::COL_SELECTION );
	const float a = ValueToAngle( m->vShown );
	if( a > m->vStart + 0.2f )
	{
		graphics::Shape cArc;
		cArc.Arc( c, r, to_radians( m->vStart ), to_radians( a ) );
		pen( g, cArcColour, vThick, graphics::LINE_CAP_ROUND );
		g.DrawShape( cArc );
	}
	if( m->bNeedle )
	{
		pen( g, cText, 2.0, graphics::LINE_CAP_ROUND );
		g.DrawLine( on_circle( c, r - vThick * 0.5f - 3.0f, a ), on_circle( c, r + vThick * 0.5f + 1.0f, a ) );
	}

	// The value, its units and the caption in the middle
	const float vInner = r - vThick * 0.5f - 4.0f;
	const graphics::GFont cBig = chart_font( std::max( 0.9, std::min( 2.2, vInner / 30.0 ) ), true );
	const graphics::GFont cSmall = chart_font( std::max( 0.7, std::min( 1.0, vInner / 45.0 ) ) );
	const String cValue = value_text( m->vValue, m->nDecimals );
	const float vBigW = text_width( cValue, cBig );
	const float vUnitW = m->cUnits != "" ? text_width( m->cUnits, cSmall ) + 2.0f : 0.0f;
	const float vBigH = text_height( cBig );
	const float vSmallH = text_height( cSmall );
	const float vBlock = vBigH + ( m->cCaption != "" ? vSmallH : 0.0f );
	const float y = floor( c.y - vBlock * 0.5f );
	const float x = floor( c.x - ( vBigW + vUnitW ) * 0.5f );
	draw_text( g, Rect( x, y, x + vBigW, y + vBigH ), cValue, cBig, cText );
	if( vUnitW > 0.0f )
		draw_text( g, Rect( x + vBigW + 2.0f, y, x + vBigW + vUnitW + 2.0f, y + vBigH - 3.0f ), m->cUnits, cSmall, with_alpha( cText, 0.7 ),
			   graphics::TEXTLAYOUT_ALIGN_LEFT, graphics::TEXTLAYOUT_ALIGN_BOTTOM );
	if( m->cCaption != "" )
		draw_text( g, Rect( c.x - vInner, y + vBigH, c.x + vInner, y + vBigH + vSmallH ), m->cCaption, cSmall, with_alpha( cText, 0.7 ),
			   graphics::TEXTLAYOUT_ALIGN_CENTER );
}

void RingGauge::FrameSized( const Point& cDelta )
{
	Invalidate();
	Flush();
}
