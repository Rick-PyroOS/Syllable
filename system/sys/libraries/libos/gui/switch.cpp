/*  libos - os::Switch, an on/off switch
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

#include <gui/switch.h>
#include <gui/window.h>
#include <util/looper.h>
#include <util/shortcutkey.h>
#include <gui/animate.h>
#include "indicatorcontrol.h"

#include <math.h>
#include <algorithm>

using namespace os;

static const HandlerId FIRST_SWITCH_HANDLER = 0x51000000;
// How far a press must move before it drags the thumb
static const float DRAG_START = 3.0f;
// Room round the track for the focus ring
static const float RING_ROOM = 4.0f;

class Switch::Private
{
public:
	Private() : eSize( SIZE_REGULAR ), eLabel( LABEL_RIGHT ), vPosition( 0.0f ), bHover( false ), bPressed( false ),
		    bKeyPressed( false ), bDragging( false ), vPressX( 0.0f ), vPressPosition( 0.0f ),
		    nNextId( FIRST_SWITCH_HANDLER ) {}
	SwitchSize eSize;
	LabelPosition eLabel;
	float vPosition;		// Where the thumb is: 0 off, 1 on
	bool bHover;
	bool bPressed;
	bool bKeyPressed;
	bool bDragging;
	float vPressX;
	float vPressPosition;
	Animation cSlide;		// The thumb to its end
	HandlerId nNextId;
	CallbackList<bool> cToggleHandlers;
	CallbackList<> cClickHandlers;
};

Switch::Switch( const Rect& cFrame, const String& cName, const String& cLabel, Message* pcMessage, uint32 nResizeMask, uint32 nFlags )
	: Control( cFrame, cName, cLabel, pcMessage, nResizeMask, indicator::flags( nFlags ) )
{
	m = new Private;
	SetValue( false, false );
}

Switch::~Switch()
{
	delete m;
}

void Switch::SetSize( SwitchSize eSize )
{
	if( m->eSize == eSize )
		return;
	m->eSize = eSize;
	Invalidate();
	Flush();
}

Switch::SwitchSize Switch::GetSize() const
{
	return m->eSize;
}

void Switch::SetLabelPosition( LabelPosition ePosition )
{
	if( m->eLabel == ePosition )
		return;
	m->eLabel = ePosition;
	Invalidate();
	Flush();
}

Switch::LabelPosition Switch::GetLabelPosition() const
{
	return m->eLabel;
}

HandlerId Switch::on_toggled( ToggleHandler fnHandler )
{
	if( !fnHandler )
		return 0;
	return m->cToggleHandlers.Add( fnHandler, m->nNextId++ );
}

HandlerId Switch::on_click( ClickHandler fnHandler )
{
	if( !fnHandler )
		return 0;
	return m->cClickHandlers.Add( fnHandler, m->nNextId++ );
}

bool Switch::remove_handler( HandlerId nId )
{
	if( m->cToggleHandlers.Remove( nId ) || m->cClickHandlers.Remove( nId ) )
		return true;
	return View::remove_handler( nId );
}

float Switch::GetThumbPosition() const
{
	return m->vPosition;
}

Rect Switch::GetTrackRect() const
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	Switch* pcThis = const_cast<Switch*>( this );
	const Point cSize = pcLook->GetSwitchSize( pcThis, m->eSize == SIZE_SMALL );
	const Rect cBounds = GetBounds();
	const float vTop = floor( cBounds.top + ( cBounds.Height() + 1.0f - cSize.y ) / 2.0f );
	float vLeft = cBounds.left + RING_ROOM;
	if( m->eLabel == LABEL_LEFT && GetLabel().size() > 0 )
		vLeft = cBounds.right - RING_ROOM - cSize.x + 1.0f;
	return Rect( vLeft, vTop, vLeft + cSize.x - 1.0f, vTop + cSize.y - 1.0f );
}

uint32 Switch::GetLookState() const
{
	uint32 nState = indicator::base_state( const_cast<Switch*>( this ), m->bHover, ( m->bPressed && m->bHover ) || m->bKeyPressed );
	if( GetValue().AsBool() )
		nState |= graphics::ControlLook::STATE_CHECKED;
	return nState;
}

Point Switch::GetPreferredSize( bool bLargest ) const
{
	if( bLargest )
		return Point( COORD_MAX, COORD_MAX );
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	Switch* pcThis = const_cast<Switch*>( this );
	const Point cTrack = pcLook->GetSwitchSize( pcThis, m->eSize == SIZE_SMALL );
	Point cSize( cTrack.x + RING_ROOM * 2.0f, cTrack.y + RING_ROOM * 2.0f );
	const String cLabel = GetLabel();
	if( cLabel.size() > 0 )
	{
		const Point cText = graphics::MeasureText( cLabel );
		cSize.x += pcLook->GetIndicatorSpacing( pcThis ) + ceil( cText.x ) + 2.0f;
		cSize.y = std::max( cSize.y, ( float )ceil( cText.y ) + 4.0f );
	}
	return cSize;
}

void Switch::Paint( const Rect& cUpdateRect )
{
	// Drawn in Paint( const Rect&, graphics::Graphics& ), by the control look
}

void Switch::Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	const uint32 nState = GetLookState();
	const Rect cTrack = GetTrackRect();
	pcLook->DrawSwitch( cGraphics, this, cTrack, m->vPosition, nState );
	const String cLabel = GetLabel();
	if( cLabel.size() == 0 )
		return;
	Rect cText = GetBounds();
	const float vGap = pcLook->GetIndicatorSpacing( this );
	if( m->eLabel == LABEL_LEFT )
		cText.right = cTrack.left - RING_ROOM - vGap;
	else
		cText.left = cTrack.right + 1.0f + vGap;
	pcLook->DrawLabel( cGraphics, this, cText, cLabel, nState & graphics::ControlLook::STATE_DISABLED,
			   graphics::TEXTLAYOUT_ALIGN_LEFT,
			   graphics::TEXTLAYOUT_ALIGN_MIDDLE );
}

// The thumb's position for the pointer at x (the thumb's centre under it)
float Switch::_PositionAt( float x ) const
{
	const Rect cTrack = GetTrackRect();
	const float vRadius = ( cTrack.Height() + 1.0f ) / 2.0f;
	const float vRun = cTrack.Width() + 1.0f - 2.0f * vRadius;
	if( vRun <= 0.0f )
		return GetValue().AsBool() ? 1.0f : 0.0f;
	return std::max( 0.0f, std::min( 1.0f, ( x - cTrack.left - vRadius ) / vRun ) );
}

void Switch::_Flip()
{
	const bool bOn = !GetValue().AsBool();
	SetValue( bOn );	// Sends the message; PostValueChange() starts the slide
	m->cToggleHandlers( bOn );
}

void Switch::_Animate()
{
	m->cSlide.cancel();
	const float vTarget = GetValue().AsBool() ? 1.0f : 0.0f;
	if( m->vPosition == vTarget || m->bDragging )
		return;
	if( GetWindow() == NULL )
	{
		m->vPosition = vTarget;	// No window: no slide
		return;
	}
	// The rest of the way, in the look's time for the whole way
	const float vFrom = m->vPosition;
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	const int nWhole = pcLook->GetAnimationDuration( ANIM_TOGGLE );
	m->cSlide = animate( vFrom, vTarget, [this]( float v ) {
		m->vPosition = v;
		Invalidate();
	} ).on( Animator::ForLooper( GetLooper() ) ).owner( this ).kind( ANIM_TOGGLE ).over( int( float( nWhole ) * fabs( vTarget - vFrom ) + 0.5f ) );
}

void Switch::DetachedFromWindow()
{
	m->cSlide.cancel();
	m->vPosition = GetValue().AsBool() ? 1.0f : 0.0f;
	Control::DetachedFromWindow();
}

void Switch::PostValueChange( const Variant& cNewValue )
{
	_Animate();
	Invalidate();
	Flush();
}

void Switch::LabelChanged( const String& cNewLabel )
{
	Invalidate();
	Flush();
}

void Switch::EnableStatusChanged( bool bIsEnabled )
{
	if( !bIsEnabled )
	{
		m->bHover = m->bPressed = m->bKeyPressed = false;
		if( m->bDragging )
		{
			m->bDragging = false;
			_Animate();
		}
	}
	Invalidate();
	Flush();
}

bool Switch::Invoked( Message* pcMessage )
{
	Control::Invoked( pcMessage );
	return true;
}

void Switch::Activated( bool bIsActive )
{
	Invalidate();
	Flush();
}

void Switch::KeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers )
{
	if( !IsEnabled() )
	{
		View::KeyDown( pzString, pzRawString, nQualifiers );
		return;
	}
	if( indicator::is_press_key( pzString ) || GetShortcut() == ShortcutKey( pzRawString, nQualifiers ) )
	{
		m->bKeyPressed = true;
		MakeFocus();
		Invalidate();
		Flush();
	}
	else
		Control::KeyDown( pzString, pzRawString, nQualifiers );
}

void Switch::KeyUp( const char* pzString, const char* pzRawString, uint32 nQualifiers )
{
	if( !IsEnabled() )
	{
		View::KeyUp( pzString, pzRawString, nQualifiers );
		return;
	}
	if( indicator::is_press_key( pzString ) || GetShortcut() == ShortcutKey( pzRawString, nQualifiers ) )
	{
		if( m->bKeyPressed )
		{
			m->bKeyPressed = false;
			m->cClickHandlers();
			_Flip();
		}
	}
	else
		Control::KeyUp( pzString, pzRawString, nQualifiers );
}

void Switch::MouseMove( const Point& cPosition, int nCode, uint32 nButtons, Message* pcData )
{
	const bool bOver = IsEnabled() && ( nCode == MOUSE_INSIDE || nCode == MOUSE_ENTERED );
	if( bOver != m->bHover )
	{
		m->bHover = bOver;
		Invalidate();
		Flush();
	}
	if( m->bPressed && ( nButtons & 1 ) && IsEnabled() )
	{
		if( !m->bDragging && fabs( cPosition.x - m->vPressX ) >= DRAG_START )
		{
			m->bDragging = true;
			m->cSlide.cancel();
		}
		if( m->bDragging )
		{
			// The thumb follows the pointer from where it was pressed
			const Rect cTrack = GetTrackRect();
			const float vRun = cTrack.Width() + 1.0f - ( cTrack.Height() + 1.0f );
			if( vRun > 0.0f )
				m->vPosition = std::max( 0.0f, std::min( 1.0f, m->vPressPosition + ( cPosition.x - m->vPressX ) / vRun ) );
			Invalidate();
			Flush();
		}
	}
	View::MouseMove( cPosition, nCode, nButtons, pcData );
}

void Switch::MouseDown( const Point& cPosition, uint32 nButtons )
{
	if( nButtons != 1 || !IsEnabled() )
	{
		View::MouseDown( cPosition, nButtons );
		return;
	}
	MakeFocus( true );
	m->bPressed = GetBounds().DoIntersect( cPosition );
	m->bHover = m->bPressed;
	m->bDragging = false;
	m->vPressX = cPosition.x;
	m->vPressPosition = m->vPosition;
	Invalidate();
	Flush();
}

void Switch::MouseUp( const Point& cPosition, uint32 nButtons, Message* pcData )
{
	if( nButtons != 1 || !IsEnabled() )
	{
		View::MouseUp( cPosition, nButtons, pcData );
		return;
	}
	const bool bWasPressed = m->bPressed;
	m->bPressed = false;
	if( m->bDragging )
	{
		// Let go past the middle: it flips; else it goes back
		m->bDragging = false;
		const bool bOn = m->vPosition >= 0.5f;
		if( bOn != GetValue().AsBool() )
			_Flip();
		else
			_Animate();
		Invalidate();
		Flush();
		return;
	}
	if( bWasPressed && GetBounds().DoIntersect( cPosition ) )
	{
		m->cClickHandlers();
		_Flip();
	}
	else
	{
		Invalidate();
		Flush();
	}
}
