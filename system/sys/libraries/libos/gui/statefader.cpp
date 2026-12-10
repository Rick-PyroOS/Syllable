/*  libos - os::StateFader, short fades between a control's states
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

#include <gui/statefader.h>
#include <gui/view.h>
#include <util/locker.h>
#include <util/looper.h>
#include <graphics/controllook.h>

#include <math.h>
#include <map>

using namespace os;

namespace
{

typedef graphics::ControlLook CL;

// The states that fade, and how: the kind (its length and curve, from the
// look) going on and going off, and which way is at once
struct Channel
{
	uint32			nFlag;
	animation_kind	eOn;
	animation_kind	eOff;
	bool			bInstantOn;
	bool			bInstantOff;
};

const Channel g_asChannels[] =
{
	{ CL::STATE_HOVER,		ANIM_HOVER_IN,	ANIM_HOVER_OUT,	false,	false },
	// Pressed shows at mouse-down, at once; the release fades
	{ CL::STATE_ACTIVE,		ANIM_PRESS,		ANIM_PRESS,		true,	false },
	// The ring fades in, and goes at once so tabbing leaves no trail
	{ CL::STATE_FOCUSED,	ANIM_FOCUS,		ANIM_FOCUS,		false,	true },
	{ CL::STATE_CHECKED,	ANIM_CHECK,		ANIM_CHECK,		false,	false },
	// Disabling is at once; coming alive fades, so it is seen
	{ CL::STATE_DISABLED,	ANIM_ENABLE,	ANIM_ENABLE,	true,	false }
};
const int CHANNELS = sizeof( g_asChannels ) / sizeof( g_asChannels[0] );

int channel_of( uint32 nFlag )
{
	for( int i = 0; i < CHANNELS; ++i )
		if( g_asChannels[i].nFlag == nFlag )
			return i;
	return -1;
}

// Windows paint from their own threads, and the look asks for the levels
// as it draws: the registry and the levels are under this lock
Locker* fader_lock()
{
	static Locker* s_pcLock = new Locker( "state_fader_lock" );
	return s_pcLock;
}

}	// namespace

class StateFader::Private
{
public:
	Private( View* pcView ) : m_pcView( pcView ), m_bKnown( false )
	{
		for( int i = 0; i < CHANNELS; ++i )
			m_avLevel[i] = m_avTarget[i] = 0.0f;
	}

	View*		m_pcView;
	bool		m_bKnown;			// Update() or Reset() has been called
	float		m_avLevel[CHANNELS];
	float		m_avTarget[CHANNELS];
	Animation	m_acFade[CHANNELS];
};

typedef std::map<const View*, StateFader::Private*> FaderMap;
static FaderMap& faders()
{
	static FaderMap* s_pcMap = new FaderMap;
	return *s_pcMap;
}

StateFader::StateFader( View* pcView )
{
	m = new Private( pcView );
	AutoLocker cLock( fader_lock() );
	faders()[pcView] = m;
}

StateFader::~StateFader()
{
	for( int i = 0; i < CHANNELS; ++i )
		m->m_acFade[i].cancel();
	{
		AutoLocker cLock( fader_lock() );
		FaderMap::iterator i = faders().find( m->m_pcView );
		if( i != faders().end() && i->second == m )
			faders().erase( i );
	}
	delete m;
}

static float target_of( uint32 nState, uint32 nFlag )
{
	// A disabled control is neither hovered, pressed nor focused
	if( ( nState & CL::STATE_DISABLED ) && nFlag != CL::STATE_DISABLED && nFlag != CL::STATE_CHECKED )
		return 0.0f;
	return ( nState & nFlag ) ? 1.0f : 0.0f;
}

void StateFader::Reset( uint32 nState )
{
	AutoLocker cLock( fader_lock() );
	for( int i = 0; i < CHANNELS; ++i )
	{
		m->m_acFade[i].cancel();
		m->m_avLevel[i] = m->m_avTarget[i] = target_of( nState, g_asChannels[i].nFlag );
	}
	m->m_bKnown = true;
}

void StateFader::Update( uint32 nState )
{
	if( !m->m_bKnown )
	{
		Reset( nState );
		return;
	}

	Looper* pcLooper = m->m_pcView->GetLooper();
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	for( int i = 0; i < CHANNELS; ++i )
	{
		const Channel& sChannel = g_asChannels[i];
		const float vTarget = target_of( nState, sChannel.nFlag );
		float vFrom;
		{
			AutoLocker cLock( fader_lock() );
			// Already there, or on the way (a fade cancelled half way, as
			// when the view left its window, starts again from where it is)
			if( vTarget == m->m_avTarget[i] && ( m->m_avLevel[i] == vTarget || m->m_acFade[i].is_running() ) )
				continue;
			m->m_avTarget[i] = vTarget;
			vFrom = m->m_avLevel[i];
		}
		m->m_acFade[i].cancel();

		const bool bOn = vTarget > vFrom;
		const animation_kind eKind = bOn ? sChannel.eOn : sChannel.eOff;
		const bool bInstant = bOn ? sChannel.bInstantOn : sChannel.bInstantOff;
		// The rest of the way, in the look's time for the whole way
		const int nLength = ( bInstant || pcLooper == NULL || !animations_enabled() ) ? 0 :
			int( float( pcLook->GetAnimationDuration( eKind ) ) * fabsf( vTarget - vFrom ) + 0.5f );
		if( nLength <= 0 )
		{
			// We are painting: no need to repaint
			AutoLocker cLock( fader_lock() );
			m->m_avLevel[i] = vTarget;
			continue;
		}

		Private* pcPrivate = m;
		m->m_acFade[i] = animate( vFrom, vTarget, [pcPrivate, i]( float v ) {
			{
				AutoLocker cLock( fader_lock() );
				pcPrivate->m_avLevel[i] = v;
			}
			pcPrivate->m_pcView->Invalidate();
		} ).on( Animator::ForLooper( pcLooper ) ).owner( m->m_pcView ).kind( eKind ).ease( pcLook->GetAnimationEase( eKind ) ).over( nLength );
	}
}

float StateFader::GetLevel( uint32 nFlag ) const
{
	const int i = channel_of( nFlag );
	if( i < 0 )
		return 0.0f;
	AutoLocker cLock( fader_lock() );
	return m->m_avLevel[i];
}

float StateFader::Level( const View* pcView, uint32 nFlag, uint32 nState )
{
	const int i = channel_of( nFlag );
	if( i >= 0 && pcView != NULL )
	{
		AutoLocker cLock( fader_lock() );
		FaderMap::const_iterator it = faders().find( pcView );
		// Only while the fader heads where nState says: a part drawn
		// with a state of its own (a glyph, a row) gets its own flags
		const float vTarget = target_of( nState, nFlag );
		if( it != faders().end() && it->second->m_bKnown && it->second->m_avTarget[i] == vTarget )
			return it->second->m_avLevel[i];
		return vTarget;
	}
	return target_of( nState, nFlag );
}
