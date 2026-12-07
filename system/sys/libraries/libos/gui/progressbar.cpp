/*  libsyllable.so - the highlevel API library for Syllable
 *  Copyright (C) 1999 - 2001 Kurt Skauen
 *  Copyright (C) 2003 Syllable Team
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
 *
 *  You should have received a copy of the GNU Library General Public
 *  License along with this library; if not, write to the Free
 *  Software Foundation, Inc., 59 Temple Place - Suite 330, Boston,
 *  MA 02111-1307, USA
 */

#include <gui/progressbar.h>
#include <gui/window.h>
#include <gui/font.h>
#include <util/looper.h>
#include <graphics/controllook.h>
#include <graphics/graphics.h>
#include <graphics/textmetrics.h>

#include <math.h>
#include <stdio.h>
#include <algorithm>

using namespace os;

// The busy band's timer: 30 steps a second, once along in 1.6 seconds
static const int BUSY_TIMER = 1;
static const bigtime_t BUSY_PERIOD = 33333;
static const float BUSY_STEP = 1.0f / 48.0f;
static const float TEXT_GAP = 4.0f;

class ProgressBar::Private {
public:
	Private() : m_vValue( 0.0f ), m_bBusy( false ), m_bTimer( false ), m_vPhase( 0.0f ), m_bPercent( false ), m_vThickness( 6.0f ) {}
	float	m_vValue;
	orientation m_eOrientation;
	bool	m_bBusy;
	bool	m_bTimer;
	float	m_vPhase;
	String	m_cText;
	bool	m_bPercent;
	float	m_vThickness;
};

static float line_height()
{
	os::font_height sHeight;
	graphics::GetFontHeight( &sHeight );
	return ceil( sHeight.ascender + sHeight.descender + sHeight.line_gap );
}

/* Transparent: it draws on its parent's background */
ProgressBar::ProgressBar( const Rect & cFrame, const String & cTitle, orientation eOrientation, uint32 nResizeMask, uint32 nFlags )
	: View( cFrame, cTitle, nResizeMask, ( nFlags | WID_TRANSPARENT | WID_FULL_UPDATE_ON_RESIZE ) & ~WID_CLEAR_BACKGROUND )
{
	m = new Private;
	m->m_eOrientation = eOrientation;
}

ProgressBar::~ProgressBar()
{
	delete m;
}

void ProgressBar::SetProgress( float vValue )
{
	vValue = std::max( 0.0f, std::min( 1.0f, vValue ) );
	if( vValue == m->m_vValue )
		return;
	m->m_vValue = vValue;
	Invalidate();
	Flush();
}

float ProgressBar::GetProgress() const
{
	return m->m_vValue;
}

void ProgressBar::_StartTimer()
{
	Looper* pcLooper = GetLooper();
	if( m->m_bTimer || pcLooper == NULL )
		return;
	pcLooper->AddTimer( this, BUSY_TIMER, BUSY_PERIOD, false );
	m->m_bTimer = true;
}

void ProgressBar::_StopTimer()
{
	Looper* pcLooper = GetLooper();
	if( m->m_bTimer && pcLooper != NULL )
		pcLooper->RemoveTimer( this, BUSY_TIMER );
	m->m_bTimer = false;
}

void ProgressBar::SetBusy( bool bBusy )
{
	if( bBusy == m->m_bBusy )
		return;
	m->m_bBusy = bBusy;
	m->m_vPhase = 0.0f;
	if( bBusy )
		_StartTimer();
	else
		_StopTimer();
	Invalidate();
	Flush();
}

bool ProgressBar::IsBusy() const
{
	return m->m_bBusy;
}

float ProgressBar::GetBusyPhase() const
{
	return m->m_vPhase;
}

void ProgressBar::SetText( const String& cText )
{
	m->m_cText = cText;
	Invalidate();
	Flush();
}

const String& ProgressBar::GetText() const
{
	return m->m_cText;
}

void ProgressBar::SetShowPercent( bool bShow )
{
	m->m_bPercent = bShow;
	Invalidate();
	Flush();
}

bool ProgressBar::GetShowPercent() const
{
	return m->m_bPercent;
}

void ProgressBar::SetBarThickness( float vThickness )
{
	m->m_vThickness = std::max( 2.0f, vThickness );
	Invalidate();
	Flush();
}

float ProgressBar::GetBarThickness() const
{
	return m->m_vThickness;
}

void ProgressBar::TimerTick( int nID )
{
	if( nID != BUSY_TIMER )
	{
		View::TimerTick( nID );
		return;
	}
	m->m_vPhase += BUSY_STEP;
	if( m->m_vPhase >= 1.0f )
		m->m_vPhase -= 1.0f;
	Invalidate();
	Flush();
}

void ProgressBar::AttachedToWindow()
{
	View::AttachedToWindow();
	if( m->m_bBusy )
		_StartTimer();
}

void ProgressBar::DetachedFromWindow()
{
	_StopTimer();
	View::DetachedFromWindow();
}

static bool has_text_line( const String& cText, bool bPercent, orientation eOrientation )
{
	return eOrientation == HORIZONTAL && ( cText.size() > 0 || bPercent );
}

Point ProgressBar::GetPreferredSize( bool bLargest ) const
{
	if( m->m_eOrientation == HORIZONTAL )
	{
		float vHeight = m->m_vThickness;
		if( has_text_line( m->m_cText, m->m_bPercent, m->m_eOrientation ) )
			vHeight += line_height() + TEXT_GAP;
		return Point( bLargest ? COORD_MAX : 120.0f, ceil( vHeight ) );
	}
	return Point( m->m_vThickness, bLargest ? COORD_MAX : 120.0f );
}

void ProgressBar::FrameSized( const Point & cDelta )
{
	Invalidate();
	Flush();
}

void ProgressBar::Paint( const Rect & cUpdateRect )
{
	// Drawn in Paint( const Rect&, graphics::Graphics& ), by the control look
}

void ProgressBar::Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	const Rect cBounds = GetBounds();
	Rect cBar = cBounds;

	if( has_text_line( m->m_cText, m->m_bPercent, m->m_eOrientation ) )
	{
		const float vLine = line_height();
		const Rect cLine( cBounds.left, cBounds.top, cBounds.right, cBounds.top + vLine - 1.0f );
		if( m->m_cText.size() )
			pcLook->DrawLabel( cGraphics, this, cLine, m->m_cText, 0, graphics::TEXTLAYOUT_ALIGN_LEFT, graphics::TEXTLAYOUT_ALIGN_MIDDLE );
		if( m->m_bPercent && !m->m_bBusy )
		{
			char azPercent[16];
			snprintf( azPercent, sizeof( azPercent ), "%d%%", int( m->m_vValue * 100.0f + 0.5f ) );
			pcLook->DrawLabel( cGraphics, this, cLine, azPercent, 0, graphics::TEXTLAYOUT_ALIGN_RIGHT, graphics::TEXTLAYOUT_ALIGN_MIDDLE );
		}
		cBar.top = cLine.bottom + 1.0f + TEXT_GAP;
	}

	// The bar: centred across the view, m_vThickness thick
	if( m->m_eOrientation == HORIZONTAL )
	{
		const float vTop = floor( cBar.top + ( cBar.Height() + 1.0f - m->m_vThickness ) / 2.0f );
		cBar = Rect( cBar.left, vTop, cBar.right, vTop + m->m_vThickness - 1.0f );
	}
	else
	{
		const float vLeft = floor( cBar.left + ( cBar.Width() + 1.0f - m->m_vThickness ) / 2.0f );
		cBar = Rect( vLeft, cBar.top, vLeft + m->m_vThickness - 1.0f, cBar.bottom );
	}
	if( m->m_bBusy )
		pcLook->DrawProgressBarBusy( cGraphics, this, cBar, m->m_vPhase, m->m_eOrientation, 0 );
	else
		pcLook->DrawProgressBar( cGraphics, this, cBar, m->m_vValue, m->m_eOrientation, 0 );
}
