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
#include <string>

using namespace os;
#include "view_private.h"

// The view's colours: the foreground and background a view keeps for its
// subclasses, and the erase colour the appserver clears with when the view
// has WID_CLEAR_BACKGROUND.  (The pre-cairo drawing calls that used them are
// gone: draw with graphics::Graphics in Paint( const Rect&, graphics::Graphics& ).)


//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void View::SetFgColor( int nRed, int nGreen, int nBlue, int nAlpha )
{
	SetFgColor( Color32_s( nRed, nGreen, nBlue, nAlpha ) );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void View::SetFgColor( Color32_s sColor )
{
	Window *pcWindow = GetWindow();

	m->m_sFgColor = sColor;

	if( pcWindow != NULL )
	{
		GRndSetColor32_s *psCmd = static_cast < GRndSetColor32_s * >( pcWindow->_AllocRenderCmd( DRC_SET_COLOR32, this, sizeof( GRndSetColor32_s ) ) );

		if( psCmd != NULL )
		{
			psCmd->nWhichPen = PEN_HIGH;
			psCmd->sColor = sColor;
		}
		pcWindow->_PutRenderCmd();
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void View::SetBgColor( int nRed, int nGreen, int nBlue, int nAlpha )
{
	SetBgColor( Color32_s( nRed, nGreen, nBlue, nAlpha ) );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void View::SetBgColor( Color32_s sColor )
{
	Window *pcWindow = GetWindow();

	m->m_sBgColor = sColor;

	if( pcWindow != NULL )
	{
		GRndSetColor32_s *psCmd = static_cast < GRndSetColor32_s * >( pcWindow->_AllocRenderCmd( DRC_SET_COLOR32, this, sizeof( GRndSetColor32_s ) ) );

		if( psCmd != NULL )
		{
			psCmd->nWhichPen = PEN_LOW;
			psCmd->sColor = sColor;
		}
		pcWindow->_PutRenderCmd();
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void View::SetEraseColor( int nRed, int nGreen, int nBlue, int nAlpha )
{
	SetEraseColor( Color32_s( nRed, nGreen, nBlue, nAlpha ) );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void View::SetEraseColor( Color32_s sColor )
{
	Window *pcWindow = GetWindow();

	m->m_sEraseColor = sColor;


	if( pcWindow != NULL )
	{
		GRndSetColor32_s *psCmd = static_cast < GRndSetColor32_s * >( pcWindow->_AllocRenderCmd( DRC_SET_COLOR32, this, sizeof( GRndSetColor32_s ) ) );

		if( psCmd != NULL )
		{
			psCmd->nWhichPen = PEN_ERASE;
			psCmd->sColor = sColor;
		}
		pcWindow->_PutRenderCmd();
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

Color32_s View::GetFgColor() const
{
	return ( m->m_sFgColor );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

Color32_s View::GetBgColor() const
{
	return ( m->m_sBgColor );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

Color32_s View::GetEraseColor() const
{
	return ( m->m_sEraseColor );
}
