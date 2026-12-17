/*  libos - os::StepIndicator, the steps of a task
 *  Copyright (C) 2026 The Pyro team
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#include <algorithm>
#include <math.h>
#include <vector>
#include <gui/stepindicator.h>
#include <gui/font.h>
#include <graphics/controllook.h>

using namespace os;

static const HandlerId FIRST_STEP_HANDLER = 0x52000000;
// Spacing: round the whole, between a marker and its title, a vertical row's height over the marker
static const float PADDING = 8.0f;
static const float TITLE_GAP = 6.0f;
static const float ROW_EXTRA = 16.0f;

class StepIndicator::Private
{
public:
	Private()
	{
		m_nCurrent = -1;
		m_bClickable = false;
		m_nHover = -1;
		m_nNextId = FIRST_STEP_HANDLER;
	}
	std::vector<String> m_cTitles;
	std::vector<StepState> m_cStates;
	orientation m_eOrientation;
	int m_nCurrent;
	bool m_bClickable;
	int m_nHover;
	CallbackList<int> m_cClicked;
	HandlerId m_nNextId;
};

StepIndicator::StepIndicator( const Rect& cFrame, const String& cName, orientation eOrientation, uint32 nResizeMask, uint32 nFlags )
	: View( cFrame, cName, nResizeMask, nFlags )
{
	m = new Private;
	m->m_eOrientation = eOrientation;
}

StepIndicator::~StepIndicator()
{
	delete m;
}

int StepIndicator::AddStep( const String& cTitle )
{
	m->m_cTitles.push_back( cTitle );
	m->m_cStates.push_back( STEP_UPCOMING );
	InvalidateLayout();
	if( m->m_nCurrent < 0 )
		SetCurrent( 0 );
	Invalidate();
	return int( m->m_cTitles.size() ) - 1;
}

void StepIndicator::SetStepTitle( int nIndex, const String& cTitle )
{
	if( nIndex < 0 || nIndex >= GetStepCount() || m->m_cTitles[nIndex] == cTitle )
		return;
	m->m_cTitles[nIndex] = cTitle;
	InvalidateLayout();
	Invalidate();
	Flush();
}

String StepIndicator::GetStepTitle( int nIndex ) const
{
	return nIndex >= 0 && nIndex < GetStepCount() ? m->m_cTitles[nIndex] : String();
}

void StepIndicator::RemoveAllSteps()
{
	m->m_cTitles.clear();
	m->m_cStates.clear();
	m->m_nCurrent = -1;
	m->m_nHover = -1;
	Invalidate();
	Flush();
}

int StepIndicator::GetStepCount() const
{
	return int( m->m_cTitles.size() );
}

void StepIndicator::SetStepState( int nIndex, StepState eState )
{
	if( nIndex < 0 || nIndex >= GetStepCount() || m->m_cStates[nIndex] == eState )
		return;
	m->m_cStates[nIndex] = eState;
	if( eState == STEP_CURRENT )
		m->m_nCurrent = nIndex;
	Invalidate();
	Flush();
}

StepIndicator::StepState StepIndicator::GetStepState( int nIndex ) const
{
	return nIndex >= 0 && nIndex < GetStepCount() ? m->m_cStates[nIndex] : STEP_UPCOMING;
}

void StepIndicator::SetCurrent( int nIndex )
{
	if( nIndex < 0 || nIndex >= GetStepCount() )
		return;
	m->m_nCurrent = nIndex;
	for( int i = 0; i < GetStepCount(); ++i )
	{
		if( i < nIndex )
		{
			if( m->m_cStates[i] != STEP_ERROR )
				m->m_cStates[i] = STEP_DONE;
		}
		else if( i == nIndex )
			m->m_cStates[i] = STEP_CURRENT;
		else
			m->m_cStates[i] = STEP_UPCOMING;
	}
	Invalidate();
	Flush();
}

int StepIndicator::GetCurrent() const
{
	return m->m_nCurrent;
}

void StepIndicator::SetOrientation( orientation eOrientation )
{
	if( eOrientation == m->m_eOrientation )
		return;
	m->m_eOrientation = eOrientation;
	InvalidateLayout();
	Invalidate();
	Flush();
}

orientation StepIndicator::GetOrientation() const
{
	return m->m_eOrientation;
}

void StepIndicator::SetClickable( bool bClickable )
{
	m->m_bClickable = bClickable;
}

bool StepIndicator::IsClickable() const
{
	return m->m_bClickable;
}

HandlerId StepIndicator::on_step_clicked( std::function<void( int nIndex )> fnHandler )
{
	return m->m_cClicked.Add( fnHandler, fnHandler ? m->m_nNextId++ : 0 );
}

bool StepIndicator::remove_handler( HandlerId nId )
{
	return m->m_cClicked.Remove( nId ) || View::remove_handler( nId );
}

static float text_height( const View* pcView )
{
	font_height sHeight;
	pcView->GetFontMetrics( &sHeight );
	return ceil( sHeight.ascender + sHeight.descender + sHeight.line_gap );
}

Rect StepIndicator::GetStepFrame( int nIndex ) const
{
	const int nCount = GetStepCount();
	if( nIndex < 0 || nIndex >= nCount )
		return Rect();
	const Rect cBounds = GetBounds();
	const float vMarker = graphics::ControlLook::Get()->GetStepMarkerSize( const_cast<StepIndicator*>( this ) );
	if( m->m_eOrientation == VERTICAL )
	{
		const float vRow = vMarker + ROW_EXTRA;
		const float y = cBounds.top + PADDING + nIndex * vRow;
		return Rect( cBounds.left + PADDING, y, cBounds.right - PADDING, y + vMarker - 1.0f );
	}
	const float vColumn = ( cBounds.Width() + 1.0f - PADDING * 2.0f ) / nCount;
	const float x = cBounds.left + PADDING + nIndex * vColumn;
	return Rect( floor( x ), cBounds.top + PADDING, floor( x + vColumn ) - 1.0f, cBounds.top + PADDING + vMarker + TITLE_GAP + text_height( this ) );
}

Point StepIndicator::GetPreferredSize( bool bLargest ) const
{
	const float vMarker = graphics::ControlLook::Get()->GetStepMarkerSize( const_cast<StepIndicator*>( this ) );
	const int nCount = std::max( 1, GetStepCount() );
	float vTitle = 0.0f;
	for( int i = 0; i < GetStepCount(); ++i )
		vTitle = std::max( vTitle, MeasureText( m->m_cTitles[i] ).x );
	if( m->m_eOrientation == VERTICAL )
		return Point( ceil( PADDING * 2.0f + vMarker + TITLE_GAP + vTitle ), PADDING * 2.0f + nCount * ( vMarker + ROW_EXTRA ) - ROW_EXTRA );
	return Point( bLargest ? COORD_MAX : ceil( PADDING * 2.0f + nCount * std::max( vMarker, vTitle + 12.0f ) ),
				  PADDING * 2.0f + vMarker + TITLE_GAP + text_height( this ) );
}

Point StepIndicator::GetMaxSize() const
{
	const Point cPref = GetPreferredSize( false );
	return m->m_eOrientation == VERTICAL ? Point( cPref.x, COORD_MAX ) : Point( COORD_MAX, cPref.y );
}

// The marker in a step's frame, and where its title goes
static void step_rects( const Rect& cStep, orientation eOrientation, float vMarker, Rect* pcMarker, Rect* pcTitle )
{
	if( eOrientation == VERTICAL )
	{
		*pcMarker = Rect( cStep.left, cStep.top, cStep.left + vMarker - 1.0f, cStep.top + vMarker - 1.0f );
		*pcTitle = Rect( pcMarker->right + 1.0f + TITLE_GAP, cStep.top, cStep.right, cStep.bottom );
	}
	else
	{
		const float cx = floor( ( cStep.left + cStep.right + 1.0f - vMarker ) / 2.0f );
		*pcMarker = Rect( cx, cStep.top, cx + vMarker - 1.0f, cStep.top + vMarker - 1.0f );
		*pcTitle = Rect( cStep.left, pcMarker->bottom + 1.0f + TITLE_GAP, cStep.right, cStep.bottom );
	}
}

void StepIndicator::Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	if( !( GetFlags() & WID_TRANSPARENT ) )
		pcLook->DrawBackground( cGraphics, this, cUpdateRect, 0 );
	const float vMarker = pcLook->GetStepMarkerSize( this );
	Rect cPrevMarker;
	for( int i = 0; i < GetStepCount(); ++i )
	{
		Rect cMarker, cTitle;
		step_rects( GetStepFrame( i ), m->m_eOrientation, vMarker, &cMarker, &cTitle );
		// The line from the step before
		if( i > 0 )
		{
			const uint32 nLine = m->m_cStates[i - 1] == STEP_DONE ? graphics::ControlLook::STATE_CHECKED : 0;
			Rect cLine = m->m_eOrientation == VERTICAL
				? Rect( cMarker.left, cPrevMarker.bottom + 4.0f, cMarker.right, cMarker.top - 4.0f )
				: Rect( cPrevMarker.right + 6.0f, cMarker.top, cMarker.left - 6.0f, cMarker.bottom );
			if( cLine.IsValid() )
				pcLook->DrawStepConnector( cGraphics, this, cLine, m->m_eOrientation, nLine );
		}
		static const graphics::ControlLook::StepKind aeKinds[] = {
			graphics::ControlLook::STEP_KIND_UPCOMING, graphics::ControlLook::STEP_KIND_CURRENT,
			graphics::ControlLook::STEP_KIND_DONE, graphics::ControlLook::STEP_KIND_ERROR };
		uint32 nState = 0;
		if( i == m->m_nHover )
			nState |= graphics::ControlLook::STATE_HOVER;
		pcLook->DrawStep( cGraphics, this, cMarker, cTitle, i + 1, m->m_cTitles[i], aeKinds[m->m_cStates[i]], nState );
		cPrevMarker = cMarker;
	}
}

int StepIndicator::_StepAt( const Point& cPos ) const
{
	for( int i = 0; i < GetStepCount(); ++i )
		if( GetStepFrame( i ).DoIntersect( cPos ) )
			return i;
	return -1;
}

void StepIndicator::MouseMove( const Point& cNewPos, int nCode, uint32 nButtons, Message* pcData )
{
	int nHover = -1;
	if( m->m_bClickable && nCode != MOUSE_EXITED && nCode != MOUSE_OUTSIDE )
	{
		nHover = _StepAt( cNewPos );
		if( nHover >= 0 && m->m_cStates[nHover] != STEP_DONE )
			nHover = -1;
	}
	if( nHover != m->m_nHover )
	{
		m->m_nHover = nHover;
		Invalidate();
		Flush();
	}
	View::MouseMove( cNewPos, nCode, nButtons, pcData );
}

void StepIndicator::MouseDown( const Point& cPosition, uint32 nButtons )
{
	const int nStep = _StepAt( cPosition );
	if( nButtons == 1 && m->m_bClickable && nStep >= 0 && m->m_cStates[nStep] == STEP_DONE )
	{
		m->m_cClicked( nStep );
		return;
	}
	View::MouseDown( cPosition, nButtons );
}

void StepIndicator::FrameSized( const Point& cDelta )
{
	Invalidate();
	View::FrameSized( cDelta );
}
