/*  libsyllable.so - the highlevel API library for Syllable
 *  Copyright (C) 1999 - 2001 Kurt Skauen
 *  Copyright (C) 2003 - 2004 Syllable Team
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

#include <atheos/types.h>

#include <gui/checkbox.h>
#include <util/shortcutkey.h>
#include <gui/font.h>
#include <gui/window.h>

#include <gui/statefader.h>
#include "indicatorcontrol.h"

#include <macros.h>

using namespace os;

static const HandlerId FIRST_CHECKBOX_HANDLER = 0x50000000;

class CheckBox::Private {
	public:
	Private() : m_bHover( false ), m_bPressed( false ), m_bPartial( false ), m_nNextId( FIRST_CHECKBOX_HANDLER ) {}
	StateFader* m_pcFader = nullptr;	// Hover, check, focus and enable fades
	bool m_bHover;
	bool m_bPressed;
	bool m_bPartial;
	HandlerId m_nNextId;
	CallbackList<bool> m_cToggleHandlers;
};

CheckBox::CheckBox( Rect cFrame, const String& cName, const String& cLabel, Message * pcMessage, uint32 nResizeMask, uint32 nFlags )
	: Control( cFrame, cName, cLabel, pcMessage, nResizeMask, indicator::flags( nFlags ) )
{
	m = new Private;
	m->m_pcFader = new StateFader( this );
}

CheckBox::~CheckBox()
{
	delete m->m_pcFader;
	delete m;
}

void CheckBox::PostValueChange( const Variant & cNewValue )
{
	Invalidate();
	Flush();
}

void CheckBox::LabelChanged( const String & cNewLabel )
{
	Invalidate();
	Flush();
}

void CheckBox::EnableStatusChanged( bool bIsEnabled )
{
	if( !bIsEnabled )
		m->m_bHover = m->m_bPressed = false;
	Invalidate();
	Flush();
}

bool CheckBox::Invoked( Message * pcMessage )
{
	Control::Invoked( pcMessage );
	return ( true );
}

void CheckBox::Activated( bool bIsActive )
{
	Invalidate();
	Flush();
}

Point CheckBox::GetPreferredSize( bool bLargest ) const
{
	if( bLargest )
		return Point( COORD_MAX, COORD_MAX );
	return indicator::preferred_size( this );
}

void CheckBox::_Toggle()
{
	// A mixed box turns on; otherwise it flips
	const bool bOn = m->m_bPartial ? true : !GetValue().AsBool();
	const bool bWasPartial = m->m_bPartial;
	m->m_bPartial = false;
	if( bOn != GetValue().AsBool() )
		SetValue( bOn );
	else if( bWasPartial )
	{
		Invalidate();
		Flush();
	}
	m->m_cToggleHandlers( bOn );
}

void CheckBox::KeyDown( const char *pzString, const char *pzRawString, uint32 nQualifiers )
{
	if( IsEnabled() == false )
	{
		View::KeyDown( pzString, pzRawString, nQualifiers );
		return;
	}
	if( indicator::is_press_key( pzString ) || ( GetShortcut() == ShortcutKey( pzRawString, nQualifiers ) ) )
	{
		m->m_bPressed = true;
		MakeFocus();
		Invalidate();
		Flush();
	}
	else
		Control::KeyDown( pzString, pzRawString, nQualifiers );
}

void CheckBox::KeyUp( const char *pzString, const char *pzRawString, uint32 nQualifiers )
{
	if( IsEnabled() == false )
	{
		View::KeyUp( pzString, pzRawString, nQualifiers );
		return;
	}
	if( indicator::is_press_key( pzString ) || ( GetShortcut() == ShortcutKey( pzRawString, nQualifiers ) ) )
	{
		if( m->m_bPressed )
		{
			m->m_bPressed = false;
			_Toggle();
		}
	}
	else
		Control::KeyUp( pzString, pzRawString, nQualifiers );
}

void CheckBox::MouseMove( const Point& cPosition, int nCode, uint32 nButtons, Message* pcData )
{
	const bool bOver = IsEnabled() && ( nCode == MOUSE_INSIDE || nCode == MOUSE_ENTERED );
	if( bOver != m->m_bHover )
	{
		m->m_bHover = bOver;
		Invalidate();
		Flush();
	}
	View::MouseMove( cPosition, nCode, nButtons, pcData );
}

void CheckBox::MouseDown( const Point & cPosition, uint32 nButtons )
{
	if( nButtons != 1 || IsEnabled() == false )
	{
		View::MouseDown( cPosition, nButtons );
		return;
	}
	MakeFocus( true );
	m->m_bPressed = GetBounds().DoIntersect( cPosition );
	Invalidate();
	Flush();
}

void CheckBox::MouseUp( const Point & cPosition, uint32 nButtons, Message * pcData )
{
	if( nButtons != 1 || IsEnabled() == false )
	{
		View::MouseUp( cPosition, nButtons, pcData );
		return;
	}
	const bool bClick = m->m_bPressed && GetBounds().DoIntersect( cPosition );
	m->m_bPressed = false;
	if( bClick )
		_Toggle();
	else
	{
		Invalidate();
		Flush();
	}
}

uint32 CheckBox::GetLookState() const
{
	uint32 nState = indicator::base_state( const_cast<CheckBox*>( this ), m->m_bHover, m->m_bPressed && m->m_bHover );
	if( m->m_bPartial )
		nState |= graphics::ControlLook::STATE_PARTIAL;
	else if( GetValue().AsBool() )
		nState |= graphics::ControlLook::STATE_CHECKED;
	return nState;
}

void CheckBox::Paint( const Rect & cUpdateRect )
{
	// Drawn in Paint( const Rect&, graphics::Graphics& ), by the control look
}

void CheckBox::Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
{
	const uint32 nState = GetLookState();
	m->m_pcFader->Update( nState );
	const Rect cIndicator = indicator::indicator_rect( this );
	graphics::ControlLook::Get()->DrawCheckBox( cGraphics, this, cIndicator, nState );
	indicator::paint_label( cGraphics, this, cIndicator, nState );
}

void CheckBox::SetPartial( bool bPartial )
{
	if( m->m_bPartial == bPartial )
		return;
	m->m_bPartial = bPartial;
	Invalidate();
	Flush();
}

bool CheckBox::IsPartial() const
{
	return m->m_bPartial;
}

HandlerId CheckBox::on_toggled( ToggleHandler fnHandler )
{
	if( !fnHandler )
		return 0;
	return m->m_cToggleHandlers.Add( fnHandler, m->m_nNextId++ );
}

bool CheckBox::remove_handler( HandlerId nId )
{
	if( m->m_cToggleHandlers.Remove( nId ) )
		return true;
	return View::remove_handler( nId );
}
