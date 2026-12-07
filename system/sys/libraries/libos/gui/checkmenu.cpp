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

#include <string.h>
#include <gui/checkmenu.h>
#include <util/message.h>
#include <graphics/controllook.h>
#include <graphics/graphics.h>
#include <math.h>

using namespace os;

Bitmap *CheckMenu::s_pcCheckBitmap = NULL;

#define CHECK_W 10
#define CHECK_H 10

static uint8 nCheckData[] = {
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0x00, 0x00, 0x00, 0x00,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0x00, 0x00, 0x00, 0x00,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00,
	0xff, 0xff, 0xff, 0xff,
	0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00,
	0x00, 0x00, 0x00, 0x00,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0x00, 0x00, 0x00, 0x00,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff
};

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

CheckMenu::CheckMenu( const String& cLabel, Message * pcMsg, bool bChecked )
:MenuItem( cLabel, pcMsg )
{
	m_Highlighted = false;
	m_Enabled = true;
	m_IsChecked = bChecked;
	m_bIsSelectable = true;

	if( s_pcCheckBitmap == NULL )
	{
		Rect cCheckBitmapRect;

		cCheckBitmapRect.left = 0;
		cCheckBitmapRect.top = 0;
		cCheckBitmapRect.right = CHECK_W;
		cCheckBitmapRect.bottom = CHECK_H;

		s_pcCheckBitmap = new Bitmap( (int)cCheckBitmapRect.Width(), (int)cCheckBitmapRect.Height(  ), CS_RGBA32, Bitmap::SHARE_FRAMEBUFFER );
		memcpy( s_pcCheckBitmap->LockRaster(), nCheckData, ( unsigned int )( cCheckBitmapRect.Width(  ) * cCheckBitmapRect.Height(  ) * 4 ) );
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

CheckMenu::CheckMenu( Menu * pcMenu, Message * pcMsg, bool bChecked )
:MenuItem( pcMenu, pcMsg )
{
	m_Highlighted = false;
	m_Enabled = true;
	m_IsChecked = bChecked;
	m_bIsSelectable = true;

	if( s_pcCheckBitmap == NULL )
	{
		Rect cCheckBitmapRect;

		cCheckBitmapRect.left = 0;
		cCheckBitmapRect.top = 0;
		cCheckBitmapRect.right = CHECK_W;
		cCheckBitmapRect.bottom = CHECK_H;

		s_pcCheckBitmap = new Bitmap( (int)cCheckBitmapRect.Width(), (int)cCheckBitmapRect.Height(  ), CS_RGBA32, Bitmap::SHARE_FRAMEBUFFER );
		memcpy( s_pcCheckBitmap->LockRaster(), nCheckData, ( unsigned int )( cCheckBitmapRect.Width(  ) * cCheckBitmapRect.Height(  ) * 4 ) );
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

CheckMenu::~CheckMenu()
{
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

/** Draw the item, then a check box in the gutter when it is checked: a
 *  small accent box with a tick, as CheckBox draws it */
void CheckMenu::DrawItem( graphics::Graphics& cGraphics )
{
	MenuItem::DrawItem( cGraphics );
	if( !m_IsChecked || GetSuperMenu() == NULL )
		return;
	const Rect cGutter = GetGutterFrame();
	const float s = 14.0f;
	const float x = floor( cGutter.left + ( cGutter.Width() + 1.0f - s ) / 2.0f );
	const float y = floor( cGutter.top + ( cGutter.Height() + 1.0f - s ) / 2.0f );
	uint32 nState = graphics::ControlLook::STATE_CHECKED;
	if( !IsEnabled() )
		nState |= graphics::ControlLook::STATE_DISABLED;
	graphics::ControlLook::Get()->DrawCheckBox( cGraphics, GetSuperMenu(), Rect( x, y, x + s - 1.0f, y + s - 1.0f ), nState );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void CheckMenu::SetHighlighted( bool bHighlighted )
{
	m_Highlighted = bHighlighted;
	MenuItem::SetHighlighted( bHighlighted );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

Point CheckMenu::GetContentSize() const
{
	Menu *pcMenu = GetSuperMenu();

	if( pcMenu != NULL )
	{
		font_height sHeight;

		pcMenu->GetFontHeight( &sHeight );

		return ( Point( pcMenu->GetStringWidth( GetLabel() ) + 16, sHeight.ascender + sHeight.descender + sHeight.line_gap ) );
	}

	return ( Point( 0.0f, 0.0f ) );
}

/** Find out if the menu is currently selected
 * \par Description:
 *	Find out if a menu is checked
 * \return
 * true if the menu is checked, false if the menu is unchecked
 * \sa void SetChecked(bool bChecked)
 * \author Kristian Van Der Vliet (vanders@blueyonder.co.uk)
 *****************************************************************************/

bool CheckMenu::IsChecked() const
{
	return ( m_IsChecked );
}

/** Check or uncheck a menu
 * \par Description:
 *	Set a menu as checked, or uncheck a checked menu
 * \param bChecked - True to check the menu, or false to uncheck
 * \sa bool IsChecked( )
 * \author Kristian Van Der Vliet (vanders@blueyonder.co.uk)
 *****************************************************************************/

void CheckMenu::SetChecked( bool bChecked )
{
	m_IsChecked = bChecked;
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

bool CheckMenu::Invoked( Message * pcMessage )
{
	if( m_IsChecked )
		m_IsChecked = false;
	else
		m_IsChecked = true;

	pcMessage->AddBool( "status", m_IsChecked );
	return true;
}


bool CheckMenu::IsSelectable() const
{
	return m_bIsSelectable;
}


