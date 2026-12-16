/*  libos - the highlevel API library for Pyro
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
 *
 *  You should have received a copy of the GNU Library General Public
 *  License along with this library; if not, write to the Free
 *  Software Foundation, Inc., 59 Temple Place - Suite 330, Boston,
 *  MA 02111-1307, USA
 */

#include <gui/busyindicator.h>
#include <gui/animate.h>
#include <gui/font.h>
#include <util/looper.h>
#include <graphics/controllook.h>
#include <graphics/graphics.h>
#include <math.h>
#include <algorithm>

using namespace os;

// 30 steps a second, a turn a second at the look's pulse speed
static const int SPIN_TIMER = 1;
static const bigtime_t SPIN_PERIOD = 33333;

class BusyIndicator::Private
{
public:
	Private() : m_bRunning( false ), m_bTimer( false ), m_vPhase( 0.0f ), m_vSize( 0.0f ) {}
	bool m_bRunning;
	bool m_bTimer;
	float m_vPhase;
	float m_vSize;
};

/* Transparent: it draws on its parent's background */
BusyIndicator::BusyIndicator( const Rect& cFrame, const String& cName, uint32 nResizeMask, uint32 nFlags )
	: View( cFrame, cName, nResizeMask, ( nFlags | WID_WILL_DRAW | WID_TRANSPARENT ) & ~WID_CLEAR_BACKGROUND )
{
	m = new Private;
}

BusyIndicator::~BusyIndicator()
{
	delete m;
}

void BusyIndicator::_StartTimer()
{
	Looper* pcLooper = GetLooper();
	if( m->m_bTimer || pcLooper == NULL )
		return;
	pcLooper->AddTimer( this, SPIN_TIMER, SPIN_PERIOD, false );
	m->m_bTimer = true;
}

void BusyIndicator::_StopTimer()
{
	Looper* pcLooper = GetLooper();
	if( m->m_bTimer && pcLooper != NULL )
		pcLooper->RemoveTimer( this, SPIN_TIMER );
	m->m_bTimer = false;
}

void BusyIndicator::Start()
{
	if( m->m_bRunning )
		return;
	m->m_bRunning = true;
	_StartTimer();
	Invalidate();
	Flush();
}

void BusyIndicator::Stop()
{
	if( !m->m_bRunning )
		return;
	m->m_bRunning = false;
	_StopTimer();
	Invalidate();
	Flush();
}

bool BusyIndicator::IsRunning() const
{
	return m->m_bRunning;
}

void BusyIndicator::SetIndicatorSize( float vSize )
{
	m->m_vSize = std::max( 0.0f, vSize );
	Invalidate();
	Flush();
}

float BusyIndicator::GetIndicatorSize() const
{
	return m->m_vSize;
}

Point BusyIndicator::GetPreferredSize( bool bLargest ) const
{
	float vSize = m->m_vSize;
	if( vSize <= 0.0f )
	{
		font_height sHeight;
		GetFontMetrics( &sHeight );
		vSize = floor( sHeight.ascender + sHeight.descender );
	}
	return Point( vSize, vSize );
}

void BusyIndicator::Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
{
	if( !m->m_bRunning )
		return;
	const Rect cBounds = GetBounds();
	float vSize = std::min( cBounds.Width(), cBounds.Height() ) + 1.0f;
	if( m->m_vSize > 0.0f )
		vSize = std::min( vSize, m->m_vSize );
	const float x = floor( cBounds.left + ( cBounds.Width() + 1.0f - vSize ) / 2.0f );
	const float y = floor( cBounds.top + ( cBounds.Height() + 1.0f - vSize ) / 2.0f );
	graphics::ControlLook::Get()->DrawBusySpinner( cGraphics, this, Rect( x, y, x + vSize - 1.0f, y + vSize - 1.0f ), m->m_vPhase, 0 );
}

void BusyIndicator::TimerTick( int nID )
{
	if( nID != SPIN_TIMER )
	{
		View::TimerTick( nID );
		return;
	}
	const int nPulse = graphics::ControlLook::Get()->GetAnimationDuration( ANIM_PULSE );
	if( nPulse <= 0 )
		return;
	m->m_vPhase += ( 1.0f / 30.0f ) * ( 600.0f / nPulse );
	m->m_vPhase -= floor( m->m_vPhase );
	Invalidate();
	Flush();
}

void BusyIndicator::AttachedToWindow()
{
	View::AttachedToWindow();
	if( m->m_bRunning )
		_StartTimer();
}

void BusyIndicator::DetachedFromWindow()
{
	_StopTimer();
	View::DetachedFromWindow();
}
