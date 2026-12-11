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

#include <gui/timelineview.h>
#include <gui/chartview.h>
#include <gui/bitmap.h>
#include <gui/window.h>
#include <graphics/controllook.h>
#include <util/callbacklist.h>
#include "chartsupport.h"

#include <stdio.h>
#include <math.h>
#include <algorithm>

using namespace os;
using namespace os_priv;

static const HandlerId FIRST_TIMELINE_HANDLER = 0x54000000;
static const float RULER_HEIGHT = 24.0f;
static const float DRAG_START = 3.0f;
static const double MAX_ZOOM = 2000.0;

namespace
{

struct Track
{
	String cName;
	Bitmap* pcIcon;
	graphics::Colour cColour;
	std::vector<double> cSamples;
	double vMax;
};

enum DragKind
{
	DRAG_NONE,
	DRAG_SELECT,
	DRAG_PAN
};

}	// namespace

class TimelineView::Private
{
public:
	std::vector<Track> cTracks;
	double vDuration = 1.0;
	double vStart = 0.0, vEnd = 1.0;
	float vTrackHeight = 34.0f;
	float vLabelWidth = 150.0f;
	bool bSelection = false;
	double vSelStart = 0.0, vSelEnd = 0.0;
	DragKind eDrag = DRAG_NONE;
	bool bPressed = false;
	bool bMoved = false;
	Point cPress;
	double vPressTime = 0.0;
	double vPressStart = 0.0, vPressEnd = 0.0;
	CallbackList<double, double> cRangeHandlers;
	HandlerId nNextId = FIRST_TIMELINE_HANDLER;

	void Clamp()
	{
		double vSpan = vEnd - vStart;
		const double vLeast = vDuration / MAX_ZOOM;
		if( vSpan < vLeast )
		{
			const double c = ( vStart + vEnd ) * 0.5;
			vStart = c - vLeast * 0.5;
			vEnd = c + vLeast * 0.5;
			vSpan = vLeast;
		}
		if( vSpan > vDuration )
		{
			vStart = 0.0;
			vEnd = vDuration;
			return;
		}
		if( vStart < 0.0 )
		{
			vEnd -= vStart;
			vStart = 0.0;
		}
		if( vEnd > vDuration )
		{
			vStart -= vEnd - vDuration;
			vEnd = vDuration;
		}
	}
};

TimelineView::TimelineView( const Rect& cFrame, const String& cName, uint32 nResizeMask, uint32 nFlags )
	: View( cFrame, cName, nResizeMask, nFlags )
{
	m = new Private;
}

TimelineView::~TimelineView()
{
	delete m;
}

// --- Tracks -------------------------------------------------------------------

int TimelineView::AddTrack( const String& cName, Bitmap* pcIcon )
{
	return AddTrack( cName, graphics::ControlLook::Get()->GetChartColour( this, int( m->cTracks.size() ) ), pcIcon );
}

int TimelineView::AddTrack( const String& cName, const graphics::Colour& cColour, Bitmap* pcIcon )
{
	Track s;
	s.cName = cName;
	s.pcIcon = pcIcon;
	s.cColour = cColour;
	s.vMax = 0.0;
	m->cTracks.push_back( s );
	Invalidate();
	Flush();
	return int( m->cTracks.size() ) - 1;
}

int TimelineView::GetTrackCount() const
{
	return int( m->cTracks.size() );
}

void TimelineView::SetTrackData( int nTrack, const std::vector<double>& cSamples )
{
	if( nTrack < 0 || nTrack >= GetTrackCount() )
		return;
	m->cTracks[nTrack].cSamples = cSamples;
	Invalidate();
	Flush();
}

const std::vector<double>& TimelineView::GetTrackData( int nTrack ) const
{
	static const std::vector<double> s_cNone;
	if( nTrack < 0 || nTrack >= GetTrackCount() )
		return s_cNone;
	return m->cTracks[nTrack].cSamples;
}

void TimelineView::SetTrackMax( int nTrack, double vMax )
{
	if( nTrack < 0 || nTrack >= GetTrackCount() )
		return;
	m->cTracks[nTrack].vMax = std::max( 0.0, vMax );
	Invalidate();
	Flush();
}

void TimelineView::SetTrackColour( int nTrack, const graphics::Colour& cColour )
{
	if( nTrack < 0 || nTrack >= GetTrackCount() )
		return;
	m->cTracks[nTrack].cColour = cColour;
	Invalidate();
	Flush();
}

void TimelineView::SetTrackHeight( float vHeight )
{
	m->vTrackHeight = std::max( 12.0f, vHeight );
	Invalidate();
	Flush();
}

void TimelineView::ClearTracks()
{
	m->cTracks.clear();
	Invalidate();
	Flush();
}

int TimelineView::TrackAt( float y ) const
{
	const Rect cArea = GetTrackArea();
	if( y < cArea.top )
		return -1;
	const int n = int( ( y - cArea.top ) / m->vTrackHeight );
	return n < GetTrackCount() ? n : -1;
}

// --- Time ---------------------------------------------------------------------

void TimelineView::SetDuration( double vSeconds )
{
	m->vDuration = vSeconds > 0.0 ? vSeconds : 1.0;
	m->vStart = 0.0;
	m->vEnd = m->vDuration;
	m->bSelection = false;
	Invalidate();
	Flush();
}

double TimelineView::GetDuration() const
{
	return m->vDuration;
}

void TimelineView::SetVisibleRange( double vStart, double vEnd )
{
	if( vEnd < vStart )
		std::swap( vStart, vEnd );
	m->vStart = vStart;
	m->vEnd = vEnd;
	m->Clamp();
	Invalidate();
	Flush();
}

void TimelineView::GetVisibleRange( double* pvStart, double* pvEnd ) const
{
	*pvStart = m->vStart;
	*pvEnd = m->vEnd;
}

void TimelineView::Zoom( double vFactor, double vAnchor )
{
	if( vFactor <= 0.0 )
		return;
	const double vStart = vAnchor - ( vAnchor - m->vStart ) / vFactor;
	const double vEnd = vAnchor + ( m->vEnd - vAnchor ) / vFactor;
	SetVisibleRange( vStart, vEnd );
}

void TimelineView::Pan( double vSeconds )
{
	SetVisibleRange( m->vStart + vSeconds, m->vEnd + vSeconds );
}

void TimelineView::ShowAll()
{
	SetVisibleRange( 0.0, m->vDuration );
}

// --- Selection ----------------------------------------------------------------

void TimelineView::SetSelection( double vStart, double vEnd )
{
	if( vEnd < vStart )
		std::swap( vStart, vEnd );
	m->vSelStart = std::max( 0.0, vStart );
	m->vSelEnd = std::min( m->vDuration, vEnd );
	m->bSelection = m->vSelEnd > m->vSelStart;
	Invalidate();
	Flush();
}

bool TimelineView::GetSelection( double* pvStart, double* pvEnd ) const
{
	if( !m->bSelection )
		return false;
	if( pvStart != NULL )
		*pvStart = m->vSelStart;
	if( pvEnd != NULL )
		*pvEnd = m->vSelEnd;
	return true;
}

void TimelineView::ClearSelection()
{
	m->bSelection = false;
	Invalidate();
	Flush();
}

HandlerId TimelineView::on_range_selected( RangeHandler fnHandler )
{
	if( !fnHandler )
		return 0;
	return m->cRangeHandlers.Add( fnHandler, m->nNextId++ );
}

bool TimelineView::remove_handler( HandlerId nId )
{
	if( m->cRangeHandlers.Remove( nId ) )
		return true;
	return View::remove_handler( nId );
}

// --- Geometry -----------------------------------------------------------------

float TimelineView::GetLabelWidth() const
{
	return m->vLabelWidth;
}

void TimelineView::SetLabelWidth( float vWidth )
{
	m->vLabelWidth = std::max( 0.0f, vWidth );
	Invalidate();
	Flush();
}

Rect TimelineView::GetTrackArea() const
{
	const Rect cBounds = GetBounds();
	return Rect( cBounds.left + m->vLabelWidth, cBounds.top + RULER_HEIGHT, cBounds.right, cBounds.bottom );
}

float TimelineView::MapTimeToX( double vTime, double vStart, double vEnd, float vLeft, float vRight )
{
	if( vEnd <= vStart )
		return vLeft;
	return float( vLeft + ( vTime - vStart ) / ( vEnd - vStart ) * ( vRight + 1.0f - vLeft ) );
}

double TimelineView::MapXToTime( float x, double vStart, double vEnd, float vLeft, float vRight )
{
	if( vRight + 1.0f <= vLeft )
		return vStart;
	return vStart + ( x - vLeft ) / ( vRight + 1.0f - vLeft ) * ( vEnd - vStart );
}

float TimelineView::TimeToX( double vTime ) const
{
	const Rect cArea = GetTrackArea();
	return MapTimeToX( vTime, m->vStart, m->vEnd, cArea.left, cArea.right );
}

double TimelineView::XToTime( float x ) const
{
	const Rect cArea = GetTrackArea();
	return MapXToTime( x, m->vStart, m->vEnd, cArea.left, cArea.right );
}

String TimelineView::FormatTime( double vSeconds, double vStep )
{
	// The unit the step fits, and as many decimals as the step needs
	double vScale = 1.0;
	const char* pzUnit = " s";
	const double vAbsStep = vStep > 0.0 ? vStep : fabs( vSeconds );
	if( vAbsStep > 0.0 && vAbsStep < 1e-4 )
	{
		vScale = 1e6;
		pzUnit = " µs";
	}
	else if( vAbsStep > 0.0 && vAbsStep < 0.1 )
	{
		vScale = 1e3;
		pzUnit = " ms";
	}
	const double vScaledStep = vAbsStep * vScale;
	int nDecimals = 0;
	if( vScaledStep > 0.0 && vScaledStep < 1.0 )
		nDecimals = std::min( 3, int( ceil( -log10( vScaledStep ) - 1e-9 ) ) );
	return ChartView::FormatValue( vSeconds * vScale, nDecimals, pzUnit );
}

Point TimelineView::GetPreferredSize( bool bLargest ) const
{
	if( bLargest )
		return Point( COORD_MAX, COORD_MAX );
	return Point( 480.0f, RULER_HEIGHT + m->vTrackHeight * std::max( 1, GetTrackCount() ) + 1.0f );
}

// --- Drawing ------------------------------------------------------------------

void TimelineView::Paint( const Rect& cUpdateRect )
{
	// Drawn in Paint( const Rect&, graphics::Graphics& )
}

void TimelineView::Paint( const Rect& cUpdateRect, graphics::Graphics& g )
{
	const Rect cBounds = GetBounds();
	const graphics::Colour cBack( graphics::Colour::COL_TEXT_BACKGROUND );
	const graphics::Colour cPanel( graphics::Colour::COL_NORMAL );
	const graphics::Colour cText( graphics::Colour::COL_TEXT );
	const graphics::Colour cAccent( graphics::Colour::COL_SELECTION );
	const graphics::Colour cQuiet = with_alpha( cText, 0.6 );
	const graphics::GFont cFont = chart_font( 0.88 );
	const graphics::GFont cSmall = chart_font( 0.8 );
	const Rect cArea = GetTrackArea();

	fill( g, cBack );
	g.FillRectangle( cBounds );
	g.SetOperator( graphics::OPERATOR_OVER );

	// The label column and the ruler's band
	fill( g, cPanel );
	g.FillRectangle( Rect( cBounds.left, cBounds.top, cArea.left - 1.0f, cBounds.bottom ) );
	fill( g, mix( cPanel, cBack, 0.4 ) );
	g.FillRectangle( Rect( cArea.left, cBounds.top, cBounds.right, cArea.top - 1.0f ) );

	// The ruler: ticks a nice step apart, labelled, and lines down the tracks
	double vStep = 0.0;
	const int nMaxTicks = std::max( 2, int( ( cArea.Width() + 1.0f ) / 90.0f ) );
	std::vector<double> cTicks = ChartView::NiceTicks( m->vStart, m->vEnd, nMaxTicks, &vStep );
	for( double t : cTicks )
	{
		if( t < m->vStart - vStep * 1e-6 || t > m->vEnd + vStep * 1e-6 )
			continue;
		const float x = floor( TimeToX( t ) ) + 0.5f;
		pen( g, with_alpha( cText, 0.35 ), 1.0 );
		g.DrawLine( Point( x, cArea.top - 6.0f ), Point( x, cArea.top - 1.0f ) );
		pen( g, with_alpha( cText, 0.07 ), 1.0 );
		g.DrawLine( Point( x, cArea.top ), Point( x, cBounds.bottom ) );
		draw_text( g, Rect( x + 3.0f, cBounds.top + 2.0f, x + 90.0f, cArea.top - 6.0f ), FormatTime( t, vStep ), cSmall, cQuiet );
		// Minor ticks: five a step
		pen( g, with_alpha( cText, 0.2 ), 1.0 );
		for( int i = 1; i < 5; ++i )
		{
			const float xm = floor( TimeToX( t + vStep * i / 5.0 ) ) + 0.5f;
			if( xm > cArea.left && xm < cArea.right )
				g.DrawLine( Point( xm, cArea.top - 3.0f ), Point( xm, cArea.top - 1.0f ) );
		}
	}
	pen( g, with_alpha( cText, 0.2 ), 1.0 );
	g.DrawLine( Point( cBounds.left, cArea.top - 0.5f ), Point( cBounds.right, cArea.top - 0.5f ) );
	g.DrawLine( Point( cArea.left - 0.5f, cBounds.top ), Point( cArea.left - 0.5f, cBounds.bottom ) );

	// The tracks
	for( size_t k = 0; k < m->cTracks.size(); ++k )
	{
		const Track& t = m->cTracks[k];
		const float y0 = cArea.top + m->vTrackHeight * float( k );
		const float y1 = y0 + m->vTrackHeight - 1.0f;
		if( y0 > cBounds.bottom )
			break;
		// Its label
		float x = cBounds.left + 10.0f;
		if( t.pcIcon != NULL )
		{
			const float vIcon = std::min( 16.0f, m->vTrackHeight - 8.0f );
			const float vTop = floor( ( y0 + y1 + 1.0f - vIcon ) * 0.5f );
			g.DrawBitmap( t.pcIcon, t.pcIcon->GetBounds(), Rect( x, vTop, x + vIcon - 1.0f, vTop + vIcon - 1.0f ) );
			x += vIcon + 6.0f;
		}
		else
		{
			const float cy = floor( ( y0 + y1 ) * 0.5f );
			fill( g, t.cColour );
			g.FillRoundRectangle( Rect( x, cy - 4.0f, x + 7.0f, cy + 3.0f ), 2 );
			x += 14.0f;
		}
		draw_text( g, Rect( x, y0, cArea.left - 8.0f, y1 ), t.cName, cFont, cText );
		pen( g, with_alpha( cText, 0.08 ), 1.0 );
		g.DrawLine( Point( cBounds.left, y1 + 0.5f ), Point( cBounds.right, y1 + 0.5f ) );

		// Its bars: one per sample, or per pixel where they are closer (the
		// largest in the pixel, so short spikes still show)
		const int n = int( t.cSamples.size() );
		if( n == 0 )
			continue;
		double vMax = t.vMax;
		if( vMax <= 0.0 )
			for( double v : t.cSamples )
				vMax = std::max( vMax, v );
		if( vMax <= 0.0 )
			continue;
		const double vPer = m->vDuration / n;	// Seconds a sample
		const int nFirst = std::max( 0, int( floor( m->vStart / vPer ) ) );
		const int nLast = std::min( n - 1, int( ceil( m->vEnd / vPer ) ) );
		const float vBarTop = y0 + 4.0f;
		const float vBarHeight = y1 - 3.0f - vBarTop;
		fill( g, t.cColour );
		float vPixel = -1.0f;
		double vPeak = 0.0;
		auto fnFlush = [&]() {
			if( vPixel < 0.0f || vPeak <= 0.0 )
				return;
			const float h = std::max( 1.0f, float( std::min( 1.0, vPeak / vMax ) * vBarHeight ) );
			g.FillRectangle( Rect( vPixel, y1 - 3.0f - h, vPixel, y1 - 3.0f ) );
		};
		for( int i = nFirst; i <= nLast; ++i )
		{
			const float xa = TimeToX( i * vPer );
			const float xb = TimeToX( ( i + 1 ) * vPer );
			if( xb - xa >= 2.0f )
			{
				// Wide: a bar of its own, a pixel apart from the next
				fnFlush();
				vPixel = -1.0f;
				const double v = t.cSamples[i];
				if( v <= 0.0 )
					continue;
				const float h = std::max( 1.0f, float( std::min( 1.0, v / vMax ) * vBarHeight ) );
				const float l = std::max( cArea.left, floor( xa ) );
				const float r = std::min( cArea.right, floor( xb ) - 2.0f );
				if( r >= l )
					g.FillRectangle( Rect( l, y1 - 3.0f - h, r, y1 - 3.0f ) );
			}
			else
			{
				const float px = floor( xa );
				if( px < cArea.left || px > cArea.right )
					continue;
				if( px != vPixel )
				{
					fnFlush();
					vPixel = px;
					vPeak = 0.0;
				}
				vPeak = std::max( vPeak, t.cSamples[i] );
			}
		}
		fnFlush();
	}

	// The selection, over the tracks and in the ruler
	if( m->bSelection && m->vSelEnd > m->vStart && m->vSelStart < m->vEnd )
	{
		const float xa = std::max( cArea.left, TimeToX( m->vSelStart ) );
		const float xb = std::min( cArea.right, TimeToX( m->vSelEnd ) );
		fill( g, with_alpha( cAccent, 0.18 ) );
		g.FillRectangle( Rect( xa, cBounds.top, xb, cBounds.bottom ) );
		pen( g, cAccent, 1.0 );
		g.DrawLine( Point( floor( xa ) + 0.5f, cBounds.top ), Point( floor( xa ) + 0.5f, cBounds.bottom ) );
		g.DrawLine( Point( floor( xb ) + 0.5f, cBounds.top ), Point( floor( xb ) + 0.5f, cBounds.bottom ) );
		// Its length, in the ruler
		const String cLength = FormatTime( m->vSelEnd - m->vSelStart, ( m->vSelEnd - m->vSelStart ) / 10.0 );
		const float w = text_width( cLength, cSmall ) + 12.0f;
		const float cx = floor( ( xa + xb ) * 0.5f );
		Rect cTag( cx - w * 0.5f, cBounds.top + 3.0f, cx + w * 0.5f, cArea.top - 4.0f );
		fill( g, cAccent );
		g.FillRoundRectangle( cTag, 4 );
		draw_text( g, cTag, cLength, cSmall, graphics::Colour( graphics::Colour::COL_SELECTION_TEXT ), graphics::TEXTLAYOUT_ALIGN_CENTER );
	}
}

// --- Mouse --------------------------------------------------------------------

void TimelineView::MouseDown( const Point& cPosition, uint32 nButtons )
{
	if( nButtons != 1 )
	{
		View::MouseDown( cPosition, nButtons );
		return;
	}
	MakeFocus( true );
	const Rect cArea = GetTrackArea();
	if( cPosition.x < cArea.left )
		return;
	m->bPressed = true;
	m->bMoved = false;
	m->cPress = cPosition;
	m->vPressTime = XToTime( std::max( cArea.left, std::min( cArea.right, cPosition.x ) ) );
	m->vPressStart = m->vStart;
	m->vPressEnd = m->vEnd;
	m->eDrag = cPosition.y < cArea.top ? DRAG_PAN : DRAG_SELECT;
}

void TimelineView::MouseMove( const Point& cNewPos, int nCode, uint32 nButtons, Message* pcData )
{
	View::MouseMove( cNewPos, nCode, nButtons, pcData );
	if( !m->bPressed )
		return;
	if( !m->bMoved && fabs( cNewPos.x - m->cPress.x ) < DRAG_START )
		return;
	m->bMoved = true;
	const Rect cArea = GetTrackArea();
	if( m->eDrag == DRAG_PAN )
	{
		// The time under the press stays under the pointer
		const double vPerPixel = ( m->vPressEnd - m->vPressStart ) / ( cArea.Width() + 1.0f );
		const double vShift = -( cNewPos.x - m->cPress.x ) * vPerPixel;
		SetVisibleRange( m->vPressStart + vShift, m->vPressEnd + vShift );
	}
	else
	{
		const double t = XToTime( std::max( cArea.left, std::min( cArea.right, cNewPos.x ) ) );
		SetSelection( std::min( m->vPressTime, t ), std::max( m->vPressTime, t ) );
	}
}

void TimelineView::MouseUp( const Point& cPosition, uint32 nButtons, Message* pcData )
{
	if( !m->bPressed )
	{
		View::MouseUp( cPosition, nButtons, pcData );
		return;
	}
	m->bPressed = false;
	if( m->eDrag == DRAG_SELECT )
	{
		if( !m->bMoved )
			ClearSelection();
		else if( m->bSelection )
			m->cRangeHandlers( m->vSelStart, m->vSelEnd );
	}
	m->eDrag = DRAG_NONE;
}

void TimelineView::WheelMoved( const Point& cDelta )
{
	Point cPos;
	uint32 nButtons;
	GetMouse( &cPos, &nButtons );
	const Rect cArea = GetTrackArea();
	if( GetQualifiers() & QUAL_SHIFT )
	{
		Pan( ( m->vEnd - m->vStart ) * 0.1 * cDelta.y );
		return;
	}
	const double vAnchor = XToTime( std::max( cArea.left, std::min( cArea.right, cPos.x ) ) );
	Zoom( pow( 1.25, -cDelta.y ), vAnchor );
}

void TimelineView::FrameSized( const Point& cDelta )
{
	Invalidate();
	Flush();
}
