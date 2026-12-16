/*  libsyllable.so - the highlevel API library for Syllable
 *  Copyright (C) 1999 - 2001 Kurt Skauen
 *  Copyright (C) 2003 The Syllable Team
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

#include <algorithm>
#include <cmath>
#include <string.h>
#include <stdio.h>
#include <atheos/types.h>

#include <gui/window.h>
#include <gui/view.h>
#include <gui/scrollbar.h>
#include <util/application.h>
#include <util/message.h>
#include <util/string.h>
#include <atheos/time.h>
#include <gui/stringview.h>
#include <gui/font.h>
#include <gui/bitmap.h>
#include <gui/tooltip.h>
#include <appserver/protocol.h>
#include <util/appserverconfig.h>
#include <macros.h>
#include <util/locker.h>

#include <map>
#include <memory>
#include <gui/animate.h>
#include <graphics/textmetrics.h>
#include <string>

using namespace os;
#include "view_private.h"


void View::_ReleaseFont()
{
	m->m_pcFont->Release();
}

/** Change the views text font.
 * \par Description:
 *	Replace the font used when rendering text and notify the view
 *	itself about the change by calling the View::FontChanged()
 *	hook function.
 * \par
 *	Font's are reference counted and SetFont() will call
 *	Font::AddRef() on the new font and Font::Release() on the old
 *	font. This means that you retain ownership on the font even
 *	after View::SetFont() returns. You must therefor normally call
 *	Font::Release() on the font after setting it.
 * \par
 *	The view will be affected by changes applied to the font after
 *	it is set. If someone change the properties of the font later
 *	the view will again be notified through the View::FontChanged()
 *	hook
 *
 * \param pcFont
 *	Pointer to the new font. It's reference count will be
 *	increased by one.
 * 
 * \sa DrawString(), os::Font
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void View::SetFont( Font * pcFont )
{
	Window *pcWindow = GetWindow();

	if( pcFont == m->m_pcFont )
	{
		return;
	}
	if( m->m_pcFont != NULL )
	{
		_ReleaseFont();
	}
	if( NULL != pcFont )
	{
		m->m_pcFont = pcFont;
		m->m_pcFont->AddRef();
	}
	else
	{
		m->m_pcFont = new Font();
		if( m->m_pcFont->SetFamilyAndStyle( SYS_FONT_FAMILY, SYS_FONT_PLAIN ) == 0 )
		{
			m->m_pcFont->SetProperties( 8.0f, 0.0f, 0.0f );
		}
	}

	if( pcWindow != NULL )
	{
		GRndSetFont_s *psCmd = static_cast < GRndSetFont_s * >( pcWindow->_AllocRenderCmd( DRC_SET_FONT, this, sizeof( GRndSetFont_s ) ) );

		if( psCmd != NULL )
		{
			psCmd->hFontID = m->m_pcFont->GetFontID();
		}
		pcWindow->_PutRenderCmd();
	}
	FontChanged( m->m_pcFont );
}

Font *View::GetFont() const
{
	return ( m->m_pcFont );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

float View::GetStringWidth( const String & cString ) const
{
	if( m->m_pcFont == NULL )
	{
		dbprintf( "Warning: %s() View %s has no font\n", __FUNCTION__, m->m_cTitle.c_str() );
		return ( 0 );
	}
	return ( m->m_pcFont->GetStringWidth( cString ) );
}

float View::GetStringWidth( const char* pzString, int nLen ) const
{
	if( m->m_pcFont == NULL )
	{
		dbprintf( "Warning: %s() View %s has no font\n", __FUNCTION__, m->m_cTitle.c_str() );
		return ( 0 );
	}
	return ( m->m_pcFont->GetStringWidth( pzString, nLen ) );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void View::GetStringWidths( const char *apzStringArray[], const int *anLengthArray, int nStringCount, float *avWidthArray ) const
{
	if( m->m_pcFont == NULL )
	{
		dbprintf( "Warning: %s() View %s has no font\n", __FUNCTION__, m->m_cTitle.c_str() );
		return;
	}
	m->m_pcFont->GetStringWidths( apzStringArray, anLengthArray, nStringCount, avWidthArray );
}

Point View::GetTextExtent( const String & cString, uint32 nFlags, int nTargetWidth ) const
{
	if( m->m_pcFont == NULL )
	{
		dbprintf( "Warning: %s() View %s has no font\n", __FUNCTION__, m->m_cTitle.c_str() );
		return Point();
	}
	return ( m->m_pcFont->GetTextExtent( cString, nFlags, nTargetWidth ) );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

int View::GetStringLength( const String & cString, float vWidth, bool bIncludeLast ) const
{
	if( m->m_pcFont == NULL )
	{
		dbprintf( "Warning: %s() View %s has no font\n", __FUNCTION__, m->m_cTitle.c_str() );
		return ( 0 );
	}
	return ( m->m_pcFont->GetStringLength( cString, vWidth, bIncludeLast ) );
}

int View::GetStringLength( const char* pzString, int nLen, float vWidth, bool bIncludeLast ) const
{
	if( m->m_pcFont == NULL )
	{
		dbprintf( "Warning: %s() View %s has no font\n", __FUNCTION__, m->m_cTitle.c_str() );
		return ( 0 );
	}
	return ( m->m_pcFont->GetStringLength( pzString, nLen, vWidth, bIncludeLast ) );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void View::GetStringLengths( const char **apzStringArray, const int *anLengthArray, int nStringCount, float vWidth, int *anMaxLengthArray, bool bIncludeLast ) const
{
	if( m->m_pcFont == NULL )
	{
		dbprintf( "Warning: %s() View %s has no font\n", __FUNCTION__, m->m_cTitle.c_str() );
		return;
	}
	m->m_pcFont->GetStringLengths( apzStringArray, anLengthArray, nStringCount, vWidth, anMaxLengthArray, bIncludeLast );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void View::GetFontHeight( font_height * psHeight ) const
{
	if( m->m_pcFont == NULL )
	{
		dbprintf( "Warning: %s() View %s has no font\n", __FUNCTION__, m->m_cTitle.c_str() );
		return;
	}
	m->m_pcFont->GetHeight( psHeight );
}

/** Called to notify the view that the font has changed
 * \par Description:
 *	FontChanged() is a virtual hook function that can be
 *	overloaded by inheriting classes to track changes to the
 *	view's font.
 * \par
 *	This hook function is called whenver the font is replaced
 *	through the View::SetFont() member or if the currently
 *	assigned font is modified in a way that whould alter the
 *	graphical appearance of the font.
 *
 * \par Note:
 *	View::SetFont() will call FontChanged() syncronously and will
 *	cause FontChanged() to be called even if the view is not yet
 *	added to a window. Changes done to the font-object cause a
 *	message to be sendt to the window thread and FontChanged()
 *	will then be called asyncronously from the window thread when
 *	the message arrive. For this reason it is only possible to
 *	track changes done to the font object itself when the view is
 *	added to a window.
 *	
 * \param pcNewFont
 *	Pointer to the affected font (same as returned by GetFont()).
 *
 * \sa SetFont(), os::Font
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void View::FontChanged( Font * pcNewFont )
{
}

/** Measures text as Paint( const Rect&, graphics::Graphics& ) draws it.
 * \par Description:
 *	The size of cText laid out by Pango in the UI font (or cFont), as
 *	graphics::Graphics::DrawText() and the ControlLook draw it.  Size
 *	controls that draw through Graphics with these, not GetStringWidth()
 *	or GetTextExtent(), which measure the old DrawString() path.
 * \param bAccel - Read "_" as the accelerator mark (not drawn), as labels do.
 * \param vWidth - Wrap at this width; -1 for one line.
 * \sa GetFontMetrics(), graphics::MeasureText()
 *****************************************************************************/
Point View::MeasureText( const String& cText, bool bAccel, double vWidth ) const
{
	return graphics::MeasureText( cText, bAccel, vWidth );
}

Point View::MeasureText( const String& cText, const graphics::GFont& cFont, bool bAccel, double vWidth ) const
{
	return graphics::MeasureText( cText, cFont, bAccel, vWidth );
}

/** The ascent, descent and line gap of the UI font (or cFont) in Pango.
 * \sa MeasureText(), graphics::GetFontHeight()
 *****************************************************************************/
void View::GetFontMetrics( font_height* psHeight ) const
{
	graphics::GetFontHeight( psHeight );
}

void View::GetFontMetrics( const graphics::GFont& cFont, font_height* psHeight ) const
{
	graphics::GetFontHeight( cFont, psHeight );
}
