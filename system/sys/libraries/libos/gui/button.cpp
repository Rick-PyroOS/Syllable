/*  libsyllable.so - the highlevel API library for Syllable
 *  Copyright (C) 1999 - 2001 Kurt Skauen
 *  Copyright (C) 2003 - 2004 The Syllable Team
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

#include <util/looper.h>
#include <util/message.h>
#include <util/shortcutkey.h>
#include <gui/button.h>
#include <gui/window.h>
#include <gui/font.h>
#include <graphics/controllook.h>

#include <macros.h>

using namespace os;

class Button::Private {
	public:
	bool m_bClicked;
	bool m_bMouseOver;
	InputMode m_eInputMode;
};

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

/* A Button is a transparent view: the appserver draws its parent first and
   the button over it, so the rounded corners and antialiased edges of the
   control look show what is behind it (a gradient, an image, a toolbar), not
   a rectangle of COL_NORMAL.  Nothing to clear, then: Paint() covers what it
   draws. */
static uint32 button_flags( uint32 nFlags )
{
	return ( ( nFlags | WID_TRANSPARENT ) & ~WID_CLEAR_BACKGROUND );
}

Button::Button( Rect cFrame, const String& cName, const String& cLabel, Message * pcMessage, uint32 nResizeMask, uint32 nFlags )
 : Control( cFrame, cName, cLabel, pcMessage, nResizeMask, button_flags( nFlags ) )
{
	m = new Private;
	m->m_bClicked = m->m_bMouseOver = false;
	m->m_eInputMode = InputModeNormal;
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

Button::~Button()
{
	delete m;
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

Point Button::GetPreferredSize( bool bLargest ) const
{
	if( bLargest )
	{
		return Point( COORD_MAX, COORD_MAX );
	} else {
		font_height sHeight;
		GetFontHeight( &sHeight );
		Point cStringExt = GetTextExtent( GetLabel() );
		Rect cPadding = graphics::ControlLook::Get()->GetButtonPadding( const_cast<Button*>( this ) );
		return Point( cStringExt.x + cPadding.left + cPadding.right,
					  cStringExt.y + cPadding.top + cPadding.bottom + 2 + sHeight.line_gap );
	}
}

void Button::PostValueChange( const Variant & cNewValue )
{
	Invalidate();
	Flush();
}

void Button::LabelChanged( const String & cNewLabel )
{
	Invalidate();
	Flush();
}

void Button::EnableStatusChanged( bool bIsEnabled )
{
	Invalidate();
	Flush();
}

bool Button::Invoked( Message * pcMessage )
{
	Control::Invoked( pcMessage );
	return ( true );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Button::KeyDown( const char *pzString, const char *pzRawString, uint32 nQualifiers )
{
	if( IsEnabled() == false )
	{
		View::KeyDown( pzString, pzRawString, nQualifiers );
		return;
	}
	if( ( pzString[1] == '\0' && ( pzString[0] == VK_ENTER || pzString[0] == ' ' ) ) ||
		( GetShortcut() == ShortcutKey( pzRawString, nQualifiers ) ) )
	{
		if( m->m_eInputMode == InputModeToggle ) {
			SetValue( GetValue().AsBool() ? 0 : 1, false );
		} else {
			SetValue( 1, false );
		}
		MakeFocus();
	}
	else
	{
		if( m->m_eInputMode == InputModeNormal ) SetValue( 0, false );
		Control::KeyDown( pzString, pzRawString, nQualifiers );
	}
}

void Button::KeyUp( const char *pzString, const char *pzRawString, uint32 nQualifiers )
{
	if( IsEnabled() == false )
	{
		View::KeyUp( pzString, pzRawString, nQualifiers );
		return;
	}
	if( ( pzString[1] == '\0' && ( pzString[0] == VK_ENTER || pzString[0] == ' ' ) ) ||
		( GetShortcut() == ShortcutKey( pzRawString, nQualifiers ) ) )
	{
		if( m->m_eInputMode == InputModeNormal && GetValue().AsBool(  ) == true )
		{
			SetValue( false );
		}
	}
	else
	{
		Control::KeyDown( pzString, pzRawString, nQualifiers );
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Button::MouseDown( const Point & cPosition, uint32 nButton )
{
	if( nButton != 1 || IsEnabled() == false )
	{
		View::MouseDown( cPosition, nButton );
		return;
	}

	MakeFocus( true );

	m->m_bClicked = GetBounds().DoIntersect( cPosition );
	if( m->m_eInputMode == InputModeToggle ) {
		if( m->m_bClicked ) {
			SetValue( GetValue().AsBool() ? 0 : 1 );
		}
	} else if( m->m_eInputMode == InputModeRadio ) {
		SetValue( m->m_bClicked );
	} else {
		SetValue( m->m_bClicked, false );
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Button::MouseUp( const Point & cPosition, uint32 nButton, Message * pcData )
{
	if( nButton != 1 || IsEnabled() == false )
	{
		View::MouseUp( cPosition, nButton, pcData );
		return;
	}
	if( m->m_eInputMode == InputModeNormal ) {
		if( GetValue().AsBool(  ) != false )
		{
			SetValue( false );
		}
	}
	m->m_bClicked = false;
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void Button::MouseMove( const Point & cPosition, int nCode, uint32 nButtons, Message * pcData )
{
	if( IsEnabled())
	{

		if( m->m_bClicked && m->m_eInputMode == InputModeNormal )
		{
			uint32 nButtons;

			GetMouse( NULL, &nButtons );

			if( nButtons == 0 )
			{
				return;
			}

			if( nCode == MOUSE_OUTSIDE )
			{
				SetValue( false, false );
			}
			else
			{
				SetValue( true, false );
			}
		}
	
		else
		{
			/* Repaint only when the hover state changes: a move inside
			   the button would otherwise redraw it (and, as it is
			   transparent, its parent behind it) on every pointer event */
			bool bOver = ( nCode == MOUSE_INSIDE || nCode == MOUSE_ENTERED );

			if( bOver != m->m_bMouseOver )
			{
				m->m_bMouseOver = bOver;
				Invalidate();
				Flush();
			}
		}
	}
	View::MouseMove( cPosition, nCode, nButtons, pcData );
}

void Button::Activated( bool bIsActive )
{
	Invalidate();
	Flush();
}

void Button::Paint( const Rect & cUpdateRect )
{
	// Drawn in Paint( const Rect&, graphics::Graphics& ), by the control look
}

/** Draw the button with the current graphics::ControlLook.
 * \par Description:
 *	Works out the button's state (disabled, hovered, pressed, toggled on,
 *	focused, default button) and has the look draw the button, the label
 *	and the focus ring over what the parent view drew.
 * \sa graphics::ControlLook::DrawButton()
 *****************************************************************************/
void Button::Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	const Rect cBounds = GetBounds();
	uint32 nState = graphics::ControlLook::STATE_NORMAL;

	if( !IsEnabled() )
		nState |= graphics::ControlLook::STATE_DISABLED;
	else
	{
		if( m->m_bMouseOver )
			nState |= graphics::ControlLook::STATE_HOVER;
		if( HasFocus() )
			nState |= graphics::ControlLook::STATE_FOCUSED;
	}

	// The value is true while a normal button is held down, and while a
	// toggle or radio button is on
	if( GetValue().AsBool() )
	{
		if( m->m_eInputMode == InputModeNormal )
			nState |= graphics::ControlLook::STATE_ACTIVE;
		else
			nState |= graphics::ControlLook::STATE_CHECKED;
	}

	Window* pcWindow = GetWindow();
	if( pcWindow != NULL && pcWindow->GetDefaultButton() == this )
		nState |= graphics::ControlLook::STATE_DEFAULT;

	// No DrawBackground(): the button is transparent (see the constructor),
	// so the parent's own drawing shows round the corners
	pcLook->DrawButton( cGraphics, this, cBounds, nState );

	Rect cPadding = pcLook->GetButtonPadding( this );
	Rect cLabel = cBounds;
	cLabel.Resize( cPadding.left, cPadding.top, -cPadding.right, -cPadding.bottom );
	pcLook->DrawLabel( cGraphics, this, cLabel, GetLabel(), nState,
					   graphics::TEXTLAYOUT_ALIGN_CENTER, graphics::TEXTLAYOUT_ALIGN_MIDDLE );

	if( nState & graphics::ControlLook::STATE_FOCUSED )
		pcLook->DrawFocusRing( cGraphics, this, cBounds, nState );
}

void Button::SetInputMode( InputMode eInputMode )
{
	m->m_eInputMode = eInputMode;
	Flush();
}

Button::InputMode Button::GetInputMode() const
{
	return m->m_eInputMode;
}

