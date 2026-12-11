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

#include <gui/radiobutton.h>
#include <util/shortcutkey.h>
#include <gui/window.h>

#include <gui/statefader.h>
#include "indicatorcontrol.h"

#include <macros.h>
#include <vector>

using namespace os;

static const HandlerId FIRST_RADIO_HANDLER = 0x50000000;

class RadioButton::Private {
	public:
	Private() : m_bHover( false ), m_bPressed( false ), m_nNextId( FIRST_RADIO_HANDLER ) {}
	StateFader* m_pcFader = nullptr;	// Hover, check, focus and enable fades
	bool m_bHover;
	bool m_bPressed;
	String m_cGroup;
	HandlerId m_nNextId;
	CallbackList<bool> m_cToggleHandlers;
};

RadioButton::RadioButton( Rect cFrame, const String& cName, const String& cLabel, Message * pcMessage, uint32 nResizeMask, uint32 nFlags )
	: Control( cFrame, cName, cLabel, pcMessage, nResizeMask, indicator::flags( nFlags ) )
{
	m = new Private;
	m->m_pcFader = new StateFader( this );
}

RadioButton::~RadioButton()
{
	delete m->m_pcFader;
	delete m;
}

// The radio buttons of pcRadio's group, in the parent's order (itself too)
static std::vector<RadioButton*> group_of( RadioButton* pcRadio )
{
	std::vector<RadioButton*> cGroup;
	View* pcParent = pcRadio->GetParent();
	if( pcParent == NULL )
	{
		cGroup.push_back( pcRadio );
		return cGroup;
	}
	View* pcSibling;
	int i = 0;
	while( ( pcSibling = pcParent->GetChildAt( i++ ) ) != NULL )
	{
		RadioButton* pcOther = dynamic_cast<RadioButton*>( pcSibling );
		if( pcOther != NULL && pcOther->GetGroup() == pcRadio->GetGroup() )
			cGroup.push_back( pcOther );
	}
	return cGroup;
}

void RadioButton::PostValueChange( const Variant & cNewValue )
{
	if( cNewValue.AsBool() )
	{
		std::vector<RadioButton*> cGroup = group_of( this );
		for( size_t i = 0; i < cGroup.size(); ++i )
		{
			if( cGroup[i] != this && cGroup[i]->GetValue().AsBool() )
			{
				cGroup[i]->SetValue( false, false );
				cGroup[i]->m->m_cToggleHandlers( false );
			}
		}
	}
	Invalidate();
	Flush();
}

void RadioButton::LabelChanged( const String & cNewLabel )
{
	Invalidate();
	Flush();
}

void RadioButton::EnableStatusChanged( bool bIsEnabled )
{
	if( !bIsEnabled )
		m->m_bHover = m->m_bPressed = false;
	Invalidate();
	Flush();
}

bool RadioButton::Invoked( Message * pcMessage )
{
	Control::Invoked( pcMessage );
	return ( true );
}

void RadioButton::Activated( bool bIsActive )
{
	Invalidate();
	Flush();
}

Point RadioButton::GetPreferredSize( bool bLargest ) const
{
	if( bLargest )
		return Point( COORD_MAX, COORD_MAX );
	return indicator::preferred_size( this );
}

void RadioButton::_Select()
{
	if( GetValue().AsBool() )
		return;
	SetValue( true );
	m->m_cToggleHandlers( true );
}

void RadioButton::MouseMove( const Point& cPosition, int nCode, uint32 nButtons, Message* pcData )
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

void RadioButton::MouseDown( const Point & cPosition, uint32 nButtons )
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

void RadioButton::MouseUp( const Point & cPosition, uint32 nButtons, Message * pcData )
{
	if( nButtons != 1 || IsEnabled() == false )
	{
		View::MouseUp( cPosition, nButtons, pcData );
		return;
	}
	const bool bClick = m->m_bPressed && GetBounds().DoIntersect( cPosition );
	m->m_bPressed = false;
	if( bClick )
		_Select();
	Invalidate();
	Flush();
}

void RadioButton::KeyDown( const char *pzString, const char *pzRawString, uint32 nQualifiers )
{
	if( IsEnabled() == false )
	{
		View::KeyDown( pzString, pzRawString, nQualifiers );
		return;
	}
	if( indicator::is_press_key( pzString ) || ( GetShortcut() == ShortcutKey( pzRawString, nQualifiers ) ) )
	{
		MakeFocus();
		_Select();
		return;
	}
	if( pzString[0] != '\0' && pzString[1] == '\0' &&
		( pzString[0] == VK_UP_ARROW || pzString[0] == VK_DOWN_ARROW || pzString[0] == VK_LEFT_ARROW || pzString[0] == VK_RIGHT_ARROW ) )
	{
		// The next (down, right) or previous (up, left) enabled button of
		// the group, wrapping round: focus it and turn it on
		std::vector<RadioButton*> cGroup = group_of( this );
		const int nCount = (int)cGroup.size();
		int nSelf = 0;
		for( int i = 0; i < nCount; ++i )
			if( cGroup[i] == this )
				nSelf = i;
		const int nStep = ( pzString[0] == VK_DOWN_ARROW || pzString[0] == VK_RIGHT_ARROW ) ? 1 : -1;
		for( int n = 1; n < nCount; ++n )
		{
			RadioButton* pcNext = cGroup[( nSelf + nStep * n + nCount * n ) % nCount];
			if( pcNext->IsEnabled() )
			{
				pcNext->MakeFocus();
				pcNext->_Select();
				break;
			}
		}
		return;
	}
	Control::KeyDown( pzString, pzRawString, nQualifiers );
}

uint32 RadioButton::GetLookState() const
{
	uint32 nState = indicator::base_state( const_cast<RadioButton*>( this ), m->m_bHover, m->m_bPressed && m->m_bHover );
	if( GetValue().AsBool() )
		nState |= graphics::ControlLook::STATE_CHECKED;
	return nState;
}

void RadioButton::Paint( const Rect & cUpdateRect )
{
	// Drawn in Paint( const Rect&, graphics::Graphics& ), by the control look
}

void RadioButton::Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
{
	const uint32 nState = GetLookState();
	m->m_pcFader->Update( nState );
	const Rect cIndicator = indicator::indicator_rect( this );
	graphics::ControlLook::Get()->DrawRadioButton( cGraphics, this, cIndicator, nState );
	indicator::paint_label( cGraphics, this, cIndicator, nState );
}

void RadioButton::SetGroup( const String& cGroup )
{
	m->m_cGroup = cGroup;
}

const String& RadioButton::GetGroup() const
{
	return m->m_cGroup;
}

HandlerId RadioButton::on_toggled( ToggleHandler fnHandler )
{
	if( !fnHandler )
		return 0;
	return m->m_cToggleHandlers.Add( fnHandler, m->m_nNextId++ );
}

bool RadioButton::remove_handler( HandlerId nId )
{
	if( m->m_cToggleHandlers.Remove( nId ) )
		return true;
	return View::remove_handler( nId );
}
