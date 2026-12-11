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

#include <gui/chartview.h>
#include <gui/tooltip.h>
#include <gui/window.h>
#include <graphics/controllook.h>
#include <util/callbacklist.h>
#include "chartsupport.h"

#include <stdio.h>
#include <string.h>
#include <math.h>
#include <float.h>
#include <algorithm>

using namespace os;
using namespace os_priv;

static const HandlerId FIRST_CHART_HANDLER = 0x52000000;
static const float PAD = 8.0f;
static const float SWATCH = 10.0f;

namespace
{

struct Series
{
	String cName;
	graphics::Colour cColour;
	bool bFill;
	bool bVisible;
	std::vector<double> cData;
};

}	// namespace

class ChartView::Private
{
public:
	std::vector<Series> cSeries;
	int nCapacity = 0;
	bool bFixedRange = false;
	double vMin = 0.0, vMax = 1.0;
	String cUnits;
	int nDecimals = -1;
	double vInterval = 0.0;
	String cTitle;
	bool bGrid = true;
	bool bLegend = true;
	bool bFooter = false;
	bool bCrosshair = true;
	bool bSparkline = false;
	bool bStacked = false;
	int nHover = -1;
	float vHoverX = 0.0f;	// The pointer's x, while nHover >= 0
	CallbackList<int> cHoverHandlers;
	HandlerId nNextId = FIRST_CHART_HANDLER;

	int Count() const
	{
		size_t n = 0;
		for( const Series& s : cSeries )
			n = std::max( n, s.cData.size() );
		return int( n );
	}
	// The value drawn for a series at i: stacked on the ones before
	double ValueAt( int nSeries, int i ) const
	{
		const Series& s = cSeries[nSeries];
		const int nOffset = Count() - int( s.cData.size() );	// Shorter series end at the right
		const int j = i - nOffset;
		double v = ( j >= 0 && j < int( s.cData.size() ) ) ? s.cData[j] : 0.0;
		if( bStacked )
			for( int k = 0; k < nSeries; ++k )
				if( cSeries[k].bVisible )
				{
					const Series& t = cSeries[k];
					const int jj = i - ( Count() - int( t.cData.size() ) );
					if( jj >= 0 && jj < int( t.cData.size() ) )
						v += t.cData[jj];
				}
		return v;
	}
	bool Has( int nSeries, int i ) const
	{
		const Series& s = cSeries[nSeries];
		return i - ( Count() - int( s.cData.size() ) ) >= 0;
	}
	void Range( double* pvMin, double* pvMax, std::vector<double>* pcTicks, double* pvStep ) const
	{
		double vLow, vHigh;
		if( bFixedRange )
		{
			vLow = vMin;
			vHigh = vMax;
		}
		else
		{
			vLow = DBL_MAX;
			vHigh = -DBL_MAX;
			const int n = Count();
			for( size_t k = 0; k < cSeries.size(); ++k )
			{
				if( !cSeries[k].bVisible )
					continue;
				for( int i = 0; i < n; ++i )
				{
					if( !Has( int( k ), i ) )
						continue;
					const double v = ValueAt( int( k ), i );
					vLow = std::min( vLow, v );
					vHigh = std::max( vHigh, v );
				}
			}
			if( vLow > vHigh )
			{
				vLow = 0.0;
				vHigh = 1.0;
			}
			if( vLow > 0.0 && vLow < vHigh * 0.5 )
				vLow = 0.0;		// From zero when the data is mostly above it
			if( vLow == vHigh )
			{
				vLow -= 1.0;
				vHigh += 1.0;
			}
		}
		double vStep = 0.0;
		std::vector<double> cTicks = ChartView::NiceTicks( vLow, vHigh, 5, &vStep );
		if( !bFixedRange && !cTicks.empty() )
		{
			vLow = cTicks.front();
			vHigh = cTicks.back();
		}
		*pvMin = vLow;
		*pvMax = vHigh;
		if( pcTicks != NULL )
			*pcTicks = cTicks;
		if( pvStep != NULL )
			*pvStep = vStep;
	}
	int Decimals( double vStep ) const
	{
		if( nDecimals >= 0 )
			return nDecimals;
		if( vStep <= 0.0 || vStep >= 1.0 )
			return 0;
		return std::min( 6, int( ceil( -log10( vStep ) - 1e-9 ) ) );
	}
};

ChartView::ChartView( const Rect& cFrame, const String& cName, uint32 nResizeMask, uint32 nFlags )
	: View( cFrame, cName, nResizeMask, nFlags )
{
	m = new Private;
}

ChartView::~ChartView()
{
	ToolTip::Hide( this );
	delete m;
}

// --- Series -------------------------------------------------------------------

int ChartView::AddSeries( const String& cName, const graphics::Colour& cColour, bool bFill )
{
	Series s;
	s.cName = cName;
	s.cColour = cColour;
	s.bFill = bFill;
	s.bVisible = true;
	m->cSeries.push_back( s );
	_Changed();
	return int( m->cSeries.size() ) - 1;
}

int ChartView::AddSeries( const String& cName, bool bFill )
{
	return AddSeries( cName, graphics::ControlLook::Get()->GetChartColour( this, int( m->cSeries.size() ) ), bFill );
}

int ChartView::GetSeriesCount() const
{
	return int( m->cSeries.size() );
}

void ChartView::SetSeriesColour( int nSeries, const graphics::Colour& cColour )
{
	if( nSeries < 0 || nSeries >= GetSeriesCount() )
		return;
	m->cSeries[nSeries].cColour = cColour;
	_Changed();
}

graphics::Colour ChartView::GetSeriesColour( int nSeries ) const
{
	if( nSeries < 0 || nSeries >= GetSeriesCount() )
		return graphics::Colour();
	return m->cSeries[nSeries].cColour;
}

void ChartView::SetSeriesFill( int nSeries, bool bFill )
{
	if( nSeries < 0 || nSeries >= GetSeriesCount() )
		return;
	m->cSeries[nSeries].bFill = bFill;
	_Changed();
}

void ChartView::SetSeriesVisible( int nSeries, bool bVisible )
{
	if( nSeries < 0 || nSeries >= GetSeriesCount() )
		return;
	m->cSeries[nSeries].bVisible = bVisible;
	_Changed();
}

String ChartView::GetSeriesName( int nSeries ) const
{
	if( nSeries < 0 || nSeries >= GetSeriesCount() )
		return String();
	return m->cSeries[nSeries].cName;
}

void ChartView::SetStacked( bool bStacked )
{
	m->bStacked = bStacked;
	_Changed();
}

// --- Data ---------------------------------------------------------------------

void ChartView::SetCapacity( int nCount )
{
	m->nCapacity = std::max( 0, nCount );
	if( m->nCapacity > 0 )
		for( Series& s : m->cSeries )
			if( int( s.cData.size() ) > m->nCapacity )
				s.cData.erase( s.cData.begin(), s.cData.begin() + ( s.cData.size() - m->nCapacity ) );
	_Changed();
}

int ChartView::GetCapacity() const
{
	return m->nCapacity;
}

void ChartView::AddSample( int nSeries, double vValue )
{
	if( nSeries < 0 || nSeries >= GetSeriesCount() )
		return;
	std::vector<double>& cData = m->cSeries[nSeries].cData;
	cData.push_back( vValue );
	if( m->nCapacity > 0 && int( cData.size() ) > m->nCapacity )
		cData.erase( cData.begin() );
	_Changed();
}

void ChartView::AddSamples( const std::vector<double>& cValues )
{
	for( size_t i = 0; i < cValues.size() && i < m->cSeries.size(); ++i )
	{
		std::vector<double>& cData = m->cSeries[i].cData;
		cData.push_back( cValues[i] );
		if( m->nCapacity > 0 && int( cData.size() ) > m->nCapacity )
			cData.erase( cData.begin() );
	}
	_Changed();
}

void ChartView::SetData( int nSeries, const std::vector<double>& cValues )
{
	if( nSeries < 0 || nSeries >= GetSeriesCount() )
		return;
	m->cSeries[nSeries].cData = cValues;
	_Changed();
}

const std::vector<double>& ChartView::GetData( int nSeries ) const
{
	static const std::vector<double> s_cNone;
	if( nSeries < 0 || nSeries >= GetSeriesCount() )
		return s_cNone;
	return m->cSeries[nSeries].cData;
}

void ChartView::Clear()
{
	for( Series& s : m->cSeries )
		s.cData.clear();
	_Changed();
}

ChartView::Stats ChartView::GetStats( int nSeries ) const
{
	Stats s = { 0.0, 0.0, 0.0, 0.0, 0 };
	if( nSeries < 0 || nSeries >= GetSeriesCount() )
		return s;
	const std::vector<double>& cData = m->cSeries[nSeries].cData;
	if( cData.empty() )
		return s;
	s.vCurrent = cData.back();
	s.vMin = DBL_MAX;
	s.vMax = -DBL_MAX;
	double vSum = 0.0;
	for( double v : cData )
	{
		s.vMin = std::min( s.vMin, v );
		s.vMax = std::max( s.vMax, v );
		vSum += v;
	}
	s.nCount = int( cData.size() );
	s.vAverage = vSum / s.nCount;
	return s;
}

// --- Axes ---------------------------------------------------------------------

void ChartView::SetRange( double vMin, double vMax )
{
	if( vMax < vMin )
		std::swap( vMin, vMax );
	if( vMax == vMin )
		vMax = vMin + 1.0;
	m->bFixedRange = true;
	m->vMin = vMin;
	m->vMax = vMax;
	_Changed();
}

void ChartView::SetAutoRange()
{
	m->bFixedRange = false;
	_Changed();
}

void ChartView::GetDisplayRange( double* pvMin, double* pvMax ) const
{
	m->Range( pvMin, pvMax, NULL, NULL );
}

void ChartView::SetUnits( const String& cSuffix )
{
	m->cUnits = cSuffix;
	_Changed();
}

String ChartView::GetUnits() const
{
	return m->cUnits;
}

void ChartView::SetDecimals( int nDecimals )
{
	m->nDecimals = nDecimals;
	_Changed();
}

void ChartView::SetSampleInterval( double vSeconds )
{
	m->vInterval = std::max( 0.0, vSeconds );
	_Changed();
}

void ChartView::SetTitle( const String& cTitle )
{
	m->cTitle = cTitle;
	_Changed();
}

void ChartView::SetGrid( bool bGrid )
{
	m->bGrid = bGrid;
	_Changed();
}

void ChartView::SetLegend( bool bLegend )
{
	m->bLegend = bLegend;
	_Changed();
}

void ChartView::SetFooter( bool bFooter )
{
	m->bFooter = bFooter;
	_Changed();
}

void ChartView::SetCrosshair( bool bCrosshair )
{
	m->bCrosshair = bCrosshair;
	if( !bCrosshair && m->nHover >= 0 )
	{
		m->nHover = -1;
		ToolTip::Hide( this );
	}
	_Changed();
}

void ChartView::SetSparkline( bool bSparkline )
{
	m->bSparkline = bSparkline;
	_Changed();
}

bool ChartView::IsSparkline() const
{
	return m->bSparkline;
}

HandlerId ChartView::on_hover( HoverHandler fnHandler )
{
	if( !fnHandler )
		return 0;
	return m->cHoverHandlers.Add( fnHandler, m->nNextId++ );
}

bool ChartView::remove_handler( HandlerId nId )
{
	if( m->cHoverHandlers.Remove( nId ) )
		return true;
	return View::remove_handler( nId );
}

// --- Numbers ------------------------------------------------------------------

double ChartView::NiceNumber( double vValue, bool bRound )
{
	if( vValue <= 0.0 || !std::isfinite( vValue ) )
		return 0.0;
	const double vExp = floor( log10( vValue ) );
	const double vPow = pow( 10.0, vExp );
	const double f = vValue / vPow;
	double vNice;
	if( bRound )
		vNice = f < 1.5 ? 1.0 : f < 3.0 ? 2.0 : f < 7.0 ? 5.0 : 10.0;
	else
		vNice = f <= 1.0 ? 1.0 : f <= 2.0 ? 2.0 : f <= 5.0 ? 5.0 : 10.0;
	return vNice * vPow;
}

std::vector<double> ChartView::NiceTicks( double vMin, double vMax, int nMaxTicks, double* pvStep )
{
	std::vector<double> cTicks;
	if( vMax < vMin )
		std::swap( vMin, vMax );
	if( vMax == vMin || nMaxTicks < 2 )
	{
		cTicks.push_back( vMin );
		if( pvStep != NULL )
			*pvStep = 0.0;
		return cTicks;
	}
	const double vRange = NiceNumber( vMax - vMin, false );
	const double vStep = NiceNumber( vRange / ( nMaxTicks - 1 ), true );
	const double vFirst = floor( vMin / vStep + 1e-9 ) * vStep;
	const double vLast = ceil( vMax / vStep - 1e-9 ) * vStep;
	for( double v = vFirst; v <= vLast + vStep * 0.5; v += vStep )
		cTicks.push_back( fabs( v ) < vStep * 1e-9 ? 0.0 : v );
	if( pvStep != NULL )
		*pvStep = vStep;
	return cTicks;
}

String ChartView::FormatValue( double vValue, int nDecimals, const String& cUnits )
{
	const bool bAuto = nDecimals < 0;
	if( bAuto )
		nDecimals = ( fabs( vValue ) >= 100.0 || vValue == floor( vValue ) ) ? 0 : fabs( vValue ) >= 10.0 ? 1 : 2;
	char z[64];
	snprintf( z, sizeof( z ), "%.*f", nDecimals, vValue );
	if( bAuto && nDecimals > 0 )
	{
		// "1.50" -> "1.5"
		size_t n = strlen( z );
		while( n > 0 && z[n - 1] == '0' )
			z[--n] = '\0';
		if( n > 0 && z[n - 1] == '.' )
			z[--n] = '\0';
	}
	return String( z ) + cUnits;
}

// --- Geometry -----------------------------------------------------------------

namespace
{

struct ChartLayout
{
	Rect cTitle;
	Rect cLegend;
	Rect cPlot;
	Rect cTimes;
	Rect cFooter;
	float vLabelWidth;
};

}	// namespace

static ChartLayout layout_chart( const ChartView* pcView, const ChartView::Private* m )
{
	ChartLayout s;
	const Rect cBounds = pcView->GetBounds();
	if( m->bSparkline )
	{
		s.cPlot = Rect( cBounds.left + 1.0f, cBounds.top + 2.0f, cBounds.right - 1.0f, cBounds.bottom - 2.0f );
		s.vLabelWidth = 0.0f;
		return s;
	}
	const graphics::GFont cFont = chart_font( 0.88 );
	const float vLine = text_height( cFont );
	float y = cBounds.top + PAD;
	if( m->cTitle != "" || ( m->bLegend && !m->cSeries.empty() ) )
	{
		s.cTitle = Rect( cBounds.left + PAD, y, cBounds.right - PAD, y + vLine );
		s.cLegend = s.cTitle;
		y += vLine + 6.0f;
	}
	float vBottom = cBounds.bottom - PAD;
	if( m->bFooter && !m->cSeries.empty() )
	{
		const float vHeight = vLine * float( m->cSeries.size() ) + 2.0f;
		s.cFooter = Rect( cBounds.left + PAD, vBottom - vHeight + 1.0f, cBounds.right - PAD, vBottom );
		vBottom -= vHeight + 6.0f;
	}
	if( m->vInterval > 0.0 && m->nCapacity > 1 )
	{
		s.cTimes = Rect( cBounds.left + PAD, vBottom - vLine + 1.0f, cBounds.right - PAD, vBottom );
		vBottom -= vLine + 4.0f;
	}
	// Room on the left for the widest label
	double vMin, vMax, vStep;
	std::vector<double> cTicks;
	m->Range( &vMin, &vMax, &cTicks, &vStep );
	float vWidest = 0.0f;
	for( double v : cTicks )
		vWidest = std::max( vWidest, text_width( ChartView::FormatValue( v, m->Decimals( vStep ), m->cUnits ), cFont ) );
	s.vLabelWidth = vWidest;
	s.cPlot = Rect( cBounds.left + PAD + vWidest + 6.0f, y + vLine * 0.5f, cBounds.right - PAD, vBottom - vLine * 0.5f );
	if( s.cTimes.IsValid() )
	{
		s.cTimes.left = s.cPlot.left;
		s.cTimes.right = s.cPlot.right;
	}
	return s;
}

Rect ChartView::GetPlotRect() const
{
	return layout_chart( this, m ).cPlot;
}

// x of sample i of n: a rolling window keeps its newest at the right and
// spaces samples for its whole capacity
static float sample_x( const Rect& cPlot, int i, int n, int nCapacity )
{
	const int nSlots = std::max( nCapacity > 0 ? nCapacity : n, 2 );
	const float vStep = ( cPlot.Width() ) / float( nSlots - 1 );
	if( nCapacity > 0 )
		return cPlot.right - float( n - 1 - i ) * vStep;
	return cPlot.left + float( i ) * vStep;
}

Point ChartView::ValueToPoint( int nIndex, int nCount, double vValue ) const
{
	const Rect cPlot = GetPlotRect();
	double vMin, vMax;
	m->Range( &vMin, &vMax, NULL, NULL );
	const double t = ( vValue - vMin ) / ( vMax - vMin );
	return Point( sample_x( cPlot, nIndex, nCount, m->nCapacity ), float( cPlot.bottom - t * cPlot.Height() ) );
}

int ChartView::IndexAt( float x ) const
{
	const Rect cPlot = GetPlotRect();
	const int n = m->Count();
	if( n == 0 || x < cPlot.left - 2.0f || x > cPlot.right + 2.0f )
		return -1;
	const int nSlots = std::max( m->nCapacity > 0 ? m->nCapacity : n, 2 );
	const float vStep = cPlot.Width() / float( nSlots - 1 );
	int i;
	if( m->nCapacity > 0 )
		i = n - 1 - int( floor( ( cPlot.right - x ) / vStep + 0.5f ) );
	else
		i = int( floor( ( x - cPlot.left ) / vStep + 0.5f ) );
	return ( i >= 0 && i < n ) ? i : -1;
}

int ChartView::GetHoverIndex() const
{
	return m->nHover;
}

Point ChartView::GetPreferredSize( bool bLargest ) const
{
	if( bLargest )
		return Point( COORD_MAX, COORD_MAX );
	return m->bSparkline ? Point( 80.0f, 20.0f ) : Point( 320.0f, 180.0f );
}

// --- Drawing ------------------------------------------------------------------

void ChartView::Paint( const Rect& cUpdateRect )
{
	// Drawn in Paint( const Rect&, graphics::Graphics& )
}

void ChartView::Paint( const Rect& cUpdateRect, graphics::Graphics& g )
{
	const Rect cBounds = GetBounds();
	const graphics::Colour cBack( graphics::Colour::COL_TEXT_BACKGROUND );
	const graphics::Colour cText( graphics::Colour::COL_TEXT );
	fill( g, cBack );
	g.FillRectangle( cBounds );
	g.SetOperator( graphics::OPERATOR_OVER );

	const ChartLayout s = layout_chart( this, m );
	const graphics::GFont cFont = chart_font( 0.88 );
	const graphics::Colour cQuiet = with_alpha( cText, 0.6 );
	double vMin, vMax, vStep;
	std::vector<double> cTicks;
	m->Range( &vMin, &vMax, &cTicks, &vStep );
	const int nDecimals = m->Decimals( vStep );
	const Rect& cPlot = s.cPlot;
	auto fnY = [&]( double v ) { return float( cPlot.bottom - ( v - vMin ) / ( vMax - vMin ) * cPlot.Height() ); };

	if( !m->bSparkline )
	{
		// Title and legend
		if( m->cTitle != "" )
			draw_text( g, s.cTitle, m->cTitle, chart_font( 0.88, true ), cText );
		if( m->bLegend )
		{
			float x = s.cLegend.right;
			for( int k = int( m->cSeries.size() ) - 1; k >= 0; --k )
			{
				const Series& t = m->cSeries[k];
				const float w = text_width( t.cName, cFont );
				x -= w;
				draw_text( g, Rect( x, s.cLegend.top, x + w, s.cLegend.bottom ), t.cName, cFont, t.bVisible ? cText : cQuiet );
				x -= SWATCH + 5.0f;
				const float cy = floor( ( s.cLegend.top + s.cLegend.bottom ) * 0.5f );
				fill( g, t.cColour );
				g.FillRoundRectangle( Rect( x, cy - SWATCH * 0.5f, x + SWATCH - 1.0f, cy + SWATCH * 0.5f - 1.0f ), 2 );
				x -= 14.0f;
			}
		}
		// Grid and value labels
		for( double v : cTicks )
		{
			if( v < vMin - 1e-9 || v > vMax + 1e-9 )
				continue;
			const float y = floor( fnY( v ) ) + 0.5f;
			if( m->bGrid )
			{
				pen( g, with_alpha( cText, v == vMin ? 0.25 : 0.1 ), 1.0 );
				g.DrawLine( Point( cPlot.left, y ), Point( cPlot.right, y ) );
			}
			draw_text( g, Rect( cBounds.left + PAD, y - 8.0f, cPlot.left - 6.0f, y + 8.0f ), FormatValue( v, nDecimals, m->cUnits ), cFont, cQuiet,
				   graphics::TEXTLAYOUT_ALIGN_RIGHT );
		}
		if( m->bGrid )
		{
			// Six columns
			pen( g, with_alpha( cText, 0.06 ), 1.0 );
			for( int i = 1; i < 6; ++i )
			{
				const float x = floor( cPlot.left + cPlot.Width() * float( i ) / 6.0f ) + 0.5f;
				g.DrawLine( Point( x, cPlot.top ), Point( x, cPlot.bottom ) );
			}
		}
		// Time labels: how long ago
		if( s.cTimes.IsValid() )
		{
			const double vSpan = m->vInterval * double( m->nCapacity - 1 );
			for( int i = 0; i <= 3; ++i )
			{
				const double vAgo = vSpan * double( 3 - i ) / 3.0;
				char z[32];
				if( i == 3 )
					snprintf( z, sizeof( z ), "now" );
				else if( vAgo >= 120.0 )
					snprintf( z, sizeof( z ), "%.0fm ago", vAgo / 60.0 );
				else
					snprintf( z, sizeof( z ), "%.0fs ago", vAgo );
				const float x = s.cTimes.left + s.cTimes.Width() * float( i ) / 3.0f;
				const graphics::eAlignmentMode eAlign = i == 0 ? graphics::TEXTLAYOUT_ALIGN_LEFT : i == 3 ? graphics::TEXTLAYOUT_ALIGN_RIGHT : graphics::TEXTLAYOUT_ALIGN_CENTER;
				const float vHalf = 60.0f;
				Rect r = i == 0 ? Rect( x, s.cTimes.top, x + vHalf * 2, s.cTimes.bottom ) : i == 3 ? Rect( x - vHalf * 2, s.cTimes.top, x, s.cTimes.bottom )
										      : Rect( x - vHalf, s.cTimes.top, x + vHalf, s.cTimes.bottom );
				draw_text( g, r, z, cFont, cQuiet, eAlign );
			}
		}
	}

	// The series: fills first (bottom to top), then the lines over them
	const int n = m->Count();
	graphics::Shape cClip;
	cClip.Rectangle( Rect( cPlot.left, cPlot.top - 2.0f, cPlot.right + 1.0f, cPlot.bottom + 1.0f ) );
	g.SetClip( cClip );
	for( int nPass = 0; nPass < 2; ++nPass )
	{
		for( size_t k = 0; k < m->cSeries.size(); ++k )
		{
			const Series& t = m->cSeries[k];
			const int nSeries = int( k );
			if( !t.bVisible || t.cData.empty() )
				continue;
			if( nPass == 0 && !t.bFill )
				continue;
			graphics::Shape cLine;
			int nFirst = -1, nLast = -1;
			for( int i = 0; i < n; ++i )
			{
				if( !m->Has( nSeries, i ) )
					continue;
				const Point p( sample_x( cPlot, i, n, m->nCapacity ), fnY( m->ValueAt( nSeries, i ) ) );
				if( nFirst < 0 )
				{
					cLine.MoveTo( p );
					nFirst = i;
				}
				else
					cLine.LineTo( p );
				nLast = i;
			}
			if( nFirst < 0 )
				continue;
			if( nPass == 0 )
			{
				// Down to the series below (stacked) or the bottom
				if( m->bStacked && nSeries > 0 )
				{
					int nBelow = nSeries - 1;
					while( nBelow >= 0 && !m->cSeries[nBelow].bVisible )
						--nBelow;
					for( int i = nLast; i >= nFirst; --i )
					{
						const double v = nBelow >= 0 ? m->ValueAt( nBelow, i ) : vMin;
						cLine.LineTo( Point( sample_x( cPlot, i, n, m->nCapacity ), fnY( v ) ) );
					}
				}
				else
				{
					cLine.LineTo( Point( sample_x( cPlot, nLast, n, m->nCapacity ), cPlot.bottom ) );
					cLine.LineTo( Point( sample_x( cPlot, nFirst, n, m->nCapacity ), cPlot.bottom ) );
				}
				cLine.CloseShape();
				fill( g, with_alpha( t.cColour, m->bSparkline ? 0.18 : 0.22 ) );
				g.FillShape( cLine );
			}
			else
			{
				pen( g, t.cColour, m->bSparkline ? 1.25 : 1.6, graphics::LINE_CAP_ROUND );
				g.DrawShape( cLine );
			}
		}
	}
	g.RemoveClip();

	// The crosshair and the points under it
	if( m->nHover >= 0 && m->nHover < n && !m->bSparkline )
	{
		const float x = floor( sample_x( cPlot, m->nHover, n, m->nCapacity ) ) + 0.5f;
		pen( g, with_alpha( cText, 0.45 ), 1.0 );
		g.DrawLine( Point( x, cPlot.top ), Point( x, cPlot.bottom ) );
		for( size_t k = 0; k < m->cSeries.size(); ++k )
		{
			if( !m->cSeries[k].bVisible || !m->Has( int( k ), m->nHover ) )
				continue;
			const float y = fnY( m->ValueAt( int( k ), m->nHover ) );
			graphics::Shape cDot;
			cDot.Arc( Point( x, y ), 3.5, 0.0, 2.0 * M_PI );
			fill( g, cBack );
			g.FillShape( cDot );
			pen( g, m->cSeries[k].cColour, 2.0 );
			g.DrawShape( cDot );
		}
	}

	// The footer: now, least, average and most of each series
	if( s.cFooter.IsValid() )
	{
		const float vLine = text_height( cFont );
		const float vColumn = std::max( 70.0f, ( s.cFooter.Width() - 120.0f ) / 4.0f );
		for( size_t k = 0; k < m->cSeries.size(); ++k )
		{
			const Series& t = m->cSeries[k];
			const Stats st = GetStats( int( k ) );
			const float y = s.cFooter.top + vLine * float( k );
			const float cy = floor( y + vLine * 0.5f );
			fill( g, t.cColour );
			g.FillRoundRectangle( Rect( s.cFooter.left, cy - 4.0f, s.cFooter.left + 7.0f, cy + 3.0f ), 2 );
			draw_text( g, Rect( s.cFooter.left + 12.0f, y, s.cFooter.left + 118.0f, y + vLine ), t.cName, cFont, cText );
			const char* apzWhat[] = { "Now", "Min", "Avg", "Max" };
			const double avValue[] = { st.vCurrent, st.vMin, st.vAverage, st.vMax };
			for( int c = 0; c < 4; ++c )
			{
				const float x = s.cFooter.left + 120.0f + vColumn * float( c );
				const String cValue = st.nCount > 0 ? FormatValue( avValue[c], nDecimals, m->cUnits ) : String( "-" );
				draw_text( g, Rect( x, y, x + vColumn - 4.0f, y + vLine ), String( apzWhat[c] ) + " " + cValue, cFont, c == 0 ? cText : cQuiet );
			}
		}
	}
}

// --- Hover --------------------------------------------------------------------

void ChartView::_ShowTip()
{
	if( m->nHover < 0 || GetWindow() == NULL )
	{
		ToolTip::Hide( this );
		return;
	}
	double vMin, vMax, vStep;
	std::vector<double> cTicks;
	m->Range( &vMin, &vMax, &cTicks, &vStep );
	const int nDecimals = m->Decimals( vStep );
	String cText;
	if( m->vInterval > 0.0 )
	{
		char z[48];
		const double vAgo = m->vInterval * double( m->Count() - 1 - m->nHover );
		if( vAgo <= 0.0 )
			snprintf( z, sizeof( z ), "Now" );
		else
			snprintf( z, sizeof( z ), "%.0f s ago", vAgo );
		cText = z;
	}
	for( size_t k = 0; k < m->cSeries.size(); ++k )
	{
		const Series& t = m->cSeries[k];
		if( !t.bVisible || !m->Has( int( k ), m->nHover ) )
			continue;
		const int j = m->nHover - ( m->Count() - int( t.cData.size() ) );
		if( cText != "" )
			cText += "\n";
		cText += t.cName + ": " + FormatValue( t.cData[j], nDecimals, m->cUnits );
	}
	const Rect cPlot = GetPlotRect();
	const float x = sample_x( cPlot, m->nHover, m->Count(), m->nCapacity );
	Rect cAnchor( x - 1.0f, cPlot.top, x + 1.0f, cPlot.bottom );
	ConvertToScreen( &cAnchor );
	Point cPointer( x, cPlot.top );
	ConvertToScreen( &cPointer );
	ToolTip::Show( this, [cText]() { return ( View* )new ToolTipView( Rect(), "chart_tip", cText ); }, TIP_RIGHT, TIP_STYLE_ARROW, cAnchor, cPointer );
}

void ChartView::MouseMove( const Point& cNewPos, int nCode, uint32 nButtons, Message* pcData )
{
	View::MouseMove( cNewPos, nCode, nButtons, pcData );
	if( !m->bCrosshair || m->bSparkline )
		return;
	const int nIndex = nCode == MOUSE_EXITED ? -1 : IndexAt( cNewPos.x );
	m->vHoverX = cNewPos.x;
	if( nIndex == m->nHover )
		return;
	m->nHover = nIndex;
	Invalidate();
	Flush();
	_ShowTip();
	m->cHoverHandlers( nIndex );
}

void ChartView::FrameSized( const Point& cDelta )
{
	Invalidate();
	Flush();
}

void ChartView::DetachedFromWindow()
{
	ToolTip::Hide( this );
	m->nHover = -1;
	View::DetachedFromWindow();
}

void ChartView::_Changed()
{
	// The hover stays on the sample under the pointer, not on the sample it
	// was: while the data moves, the tip stays put and its readout changes
	const int nOld = m->nHover;
	if( m->nHover >= 0 )
		m->nHover = IndexAt( m->vHoverX );
	Invalidate();
	Flush();
	if( m->nHover >= 0 )
		_ShowTip();
	else if( nOld >= 0 )
		ToolTip::Hide( this );
	if( m->nHover != nOld )
		m->cHoverHandlers( m->nHover );
}
