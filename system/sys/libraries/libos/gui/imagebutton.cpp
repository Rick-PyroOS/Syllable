/*  libatheos.so - the highlevel API library for Syllable
 *  Copyright (C) 2002 - 2003 Rick Caudill
 *  Copyright (C) 2004 Syllable Team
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

#include <gui/imagebutton.h>

using namespace os;

static Button::IconPosition icon_position( uint32 nTextPosition )
{
	switch( nTextPosition )
	{
		case ImageButton::IB_TEXT_RIGHT:	return Button::ICON_LEFT;
		case ImageButton::IB_TEXT_LEFT:		return Button::ICON_RIGHT;
		case ImageButton::IB_TEXT_TOP:		return Button::ICON_BOTTOM;
		case ImageButton::IB_TEXT_BOTTOM:
		default:							return Button::ICON_TOP;
	}
}

/** Make an image button.
 * \param cFrame - The frame.
 * \param cName - The name.
 * \param cLabel - The label.
 * \param pcMessage - The message sent when it is clicked.
 * \param pcBitmap - The image; the button takes ownership of it.
 * \param nTextPosition - Where the label goes: IB_TEXT_RIGHT, IB_TEXT_LEFT,
 *	IB_TEXT_TOP or IB_TEXT_BOTTOM.
 * \param bShowFrames - Draw the button's frame; false for a flat button.
 * \param bShowText - Draw the label.
 * \param bMouse - Draw the frame only when the mouse is over it (a flat button).
 *****************************************************************************/
ImageButton::ImageButton( Rect cFrame, const String& cName, const String& cLabel, Message * pcMessage, Image * pcBitmap, uint32 nTextPosition, bool bShowFrames, bool bShowText, bool bMouse, uint32 nResizeMask, uint32 nFlags )
	: Button( cFrame, cName, cLabel, pcMessage, nResizeMask, nFlags )
{
	m_nTextPosition = nTextPosition;
	SetIcon( pcBitmap );
	SetIconPosition( icon_position( nTextPosition ) );
	SetLabelShown( bShowText );
	if( !bShowFrames || bMouse )
		SetStyle( STYLE_FLAT );
}

ImageButton::~ImageButton()
{
}

uint32 ImageButton::GetTextPosition( void ) const
{
	return m_nTextPosition;
}

void ImageButton::SetTextPosition( uint32 nTextPosition )
{
	m_nTextPosition = nTextPosition;
	SetIconPosition( icon_position( nTextPosition ) );
}

void ImageButton::SetImage( StreamableIO* pcStream )
{
	SetIcon( new BitmapImage( pcStream ) );
}

void ImageButton::SetImage( Image* pcImage )
{
	SetIcon( pcImage );
}

Image* ImageButton::GetImage( void ) const
{
	return GetIcon();
}

void ImageButton::ClearImage()
{
	SetIcon( NULL );
}
