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


static Color32_s Tint( const Color32_s & sColor, float vTint )
{
	int r = int ( ( float ( sColor.red ) * vTint + 127.0f * ( 1.0f - vTint ) ) );
	int g = int ( ( float ( sColor.green ) * vTint + 127.0f * ( 1.0f - vTint ) ) );
	int b = int ( ( float ( sColor.blue ) * vTint + 127.0f * ( 1.0f - vTint ) ) );

	if( r < 0 )
		r = 0;
	else if( r > 255 )
		r = 255;
	if( g < 0 )
		g = 0;
	else if( g > 255 )
		g = 255;
	if( b < 0 )
		b = 0;
	else if( b > 255 )
		b = 255;
	return ( Color32_s( r, g, b, sColor.alpha ) );
}

/** Get the current pen position.
 * \par Note:
 *	This member will do a syncronous request to the application server
 *	which is a rather expensive operation. Since some operations like
 *	text-rendering move the cursor in a fashion that is not predictable
 *	by the View class it does not cache the pen position. You should avoid
 *	using this member unless you have to know how much the pen was moved
 *	by a text rendering operation.
 * \return The current pen position in the views coordinate system.
 * \sa MovePenTo(), MovePenBy()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/


Point View::GetPenPosition() const
{
	Window *pcWindow = GetWindow();

	if( pcWindow != NULL )
	{
		return ( pcWindow->_GetPenPosition( m->m_hViewHandle ) );
	}
	else
	{
		return ( Point( 0, 0 ) );
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void View::MovePenTo( const Point & cPos )
{
	Window *pcWindow = GetWindow();

	if( pcWindow != NULL )
	{
		GRndSetPenPos_s *psCmd = static_cast < GRndSetPenPos_s * >( pcWindow->_AllocRenderCmd( DRC_SET_PEN_POS, this, sizeof( GRndSetPenPos_s ) ) );

		if( psCmd != NULL )
		{
			psCmd->bRelative = false;
			psCmd->sPosition = cPos;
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

void View::MovePenBy( const Point & cPos )
{
	Window *pcWindow = GetWindow();

	if( pcWindow != NULL )
	{
		GRndSetPenPos_s *psCmd = static_cast < GRndSetPenPos_s * >( pcWindow->_AllocRenderCmd( DRC_SET_PEN_POS, this, sizeof( GRndSetPenPos_s ) ) );

		if( psCmd != NULL )
		{
			psCmd->bRelative = true;
			psCmd->sPosition = cPos;
		}
		pcWindow->_PutRenderCmd();
	}
}

/** Render a text-string at the current pen position.
 * \par Description:
 *	DrawString() render an UTF-8 encoded character string at the current
 *	pen position using the current font, pen color and drawing mode.
 * \par
 *	There is a few issues you should be aware of when rendering text.
 *	Since AtheOS antialiaze the glyphs to improve the quality and
 *	readability of the text it need a bit more information than just
 *	a pen color. If the drawing mode is DM_COPY the text will be
 *	antialiazed against color of the current background pen (as
 *	set by SetBgColor()). If it is DM_OVER the text will be antialiazed
 *	against the existing graphics under the text. If the drawing mode
 *	is DM_BLEND the antialiazing is written to the alpha channel of the
 *	destination bitmap. This is useful when you render text into a
 *	transparent bitmap that will later be render on top of a background
 *	with unknown color. One examaple of this is when you create a bitmap
 *	that will be used as a drag and drop image. This mode only work when
 *	rendering into 32-bit bitmaps.
 * \par
 *	You should always use the DM_COPY mode when rendering against a static
 *	background where you know the background color. When using DM_OVER it
 *	is necessary to read the old pixels from the frame-buffer and this is
 *	a very slow operations.
 *
 * \param cString
 *	UTF-8 encoded string to render.
 * \param nLength
 *	Number of bytes to render from pString. If the string is NULL
 *	terminated a length of -1 can be used to render the entire
 *	string.
 * \sa SetFont(), os::Font, SetDrawingMode(), SetFgColor(), SetBgColor()
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void View::DrawString( const String& cString )
{
	Window *pcWindow = GetWindow();

	if( pcWindow == NULL )
	{
		return;
	}
	GRndDrawString_s *psCmd = static_cast < GRndDrawString_s * >( pcWindow->_AllocRenderCmd( DRC_DRAW_STRING, this,
			sizeof( GRndDrawString_s ) + cString.size() - 1 ) );

	if( psCmd != NULL )
	{
		psCmd->nLength = cString.size();
		memcpy( psCmd->zString, cString.c_str(), psCmd->nLength );
	}
	pcWindow->_PutRenderCmd();
}

void View::DrawString( const char *pzString, int nLength )
{
	Window *pcWindow = GetWindow();

	if( nLength == -1 ) {
		nLength = strlen( pzString );
	}

	if( pcWindow == NULL )
	{
		return;
	}
	GRndDrawString_s *psCmd = static_cast < GRndDrawString_s * >( pcWindow->_AllocRenderCmd( DRC_DRAW_STRING, this,
			sizeof( GRndDrawString_s ) + nLength - 1 ) );

	if( psCmd != NULL )
	{
		psCmd->nLength = nLength;
		memcpy( psCmd->zString, pzString, psCmd->nLength );
	}
	pcWindow->_PutRenderCmd();
}

/** Render a text-string in a specified rectangle.
 * \par Description:
 *	DrawText() renders a UTF-8 encoded character string inside the
 *	rectangle specified, using the current font, pen color and drawing
 *	mode.
 * \par
 *	DrawText() parses the specified text string for the following
 *	formatting codes:
 * \par
 *	\\n = newline
 * \par
 *	_ = underscore next character
 * \par
 *	ESCc = center text
 * \par
 *	ESCl = left align text
 * \par
 *	ESCr = right align text
 * \par
 *	There is a few issues you should be aware of when rendering text.
 *	Since Syllable antialiases the glyphs to improve the quality and
 *	readability of the text, it needs a bit more information than just
 *	a pen color. If the drawing mode is DM_COPY the text will be
 *	antialiased against the colour of the current background pen (as
 *	set by SetBgColor()). If it is DM_OVER the text will be antialiased
 *	against the existing graphics under the text. If the drawing mode
 *	is DM_BLEND the antialiazing is written to the alpha channel of the
 *	destination bitmap. This is useful when you render text into a
 *	transparent bitmap that will later be rendered on top of a background
 *	with unknown color. One examaple of this is when you create a bitmap
 *	that will be used as a drag and drop image. This mode only works when
 *	rendering into 32-bit bitmaps.
 * \par
 *	You should always use the DM_COPY mode when rendering against a static
 *	background where you know the background color. When using DM_OVER it
 *	is necessary to read the old pixels from the frame-buffer and this is
 *	a very slow operations.
 *
 * \param cPos
 *	Rectangle to render the text in, the text may be centred, left or right aligned
 *	inside this rectangle.
 * \param cString
 *	UTF-8 encoded string to render.
 * \param nLength
 *	Number of bytes to render from pString. If the string is NULL
 *	terminated a length of -1 can be used to render the entire
 *	string.
 * \param nFlags
 *	Flags that control how the text is rendered.
 * \sa SetFont(), os::Font, SetDrawingMode(), SetFgColor(), SetBgColor()
 * \author Henrik Isaksson (henrik@isaksson.tk)
 *****************************************************************************/
void View::DrawText( const Rect& cPos, const String& cString, uint32 nFlags )
{
	Window *pcWindow = GetWindow();

	if( pcWindow == NULL )
	{
		return;
	}
	GRndDrawText_s *psCmd = static_cast < GRndDrawText_s * >( pcWindow->_AllocRenderCmd( DRC_DRAW_TEXT, this,
			sizeof( GRndDrawText_s ) + cString.size() - 1 ) );

	if( psCmd != NULL )
	{
		psCmd->nLength = cString.size();
		psCmd->nFlags = nFlags;
		psCmd->cPos = cPos;
		memcpy( psCmd->zString, cString.c_str(), psCmd->nLength );
	}
	pcWindow->_PutRenderCmd();	
}



void View::DrawString( const Point & cPos, const String& cString )
{
	MovePenTo( cPos );
	DrawString( cString );
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void View::SetDrawingMode( drawing_mode eMode )
{
	if( eMode != m->m_eDrawingMode )
	{
		Window *pcWnd = GetWindow();

		m->m_eDrawingMode = eMode;

		if( pcWnd == NULL )
		{
			return;
		}
		GRndSetDrawingMode_s *psMsg;

		psMsg = static_cast < GRndSetDrawingMode_s * >( pcWnd->_AllocRenderCmd( DRC_SET_DRAWING_MODE, this, sizeof( GRndSetDrawingMode_s ) ) );
		if( psMsg != NULL )
		{
			psMsg->nDrawingMode = eMode;
		}
		pcWnd->_PutRenderCmd();
	}
}

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

drawing_mode View::GetDrawingMode() const
{
	return ( m->m_eDrawingMode );
}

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

//----------------------------------------------------------------------------
// NAME:
// DESC:
// NOTE:
// SEE ALSO:
//----------------------------------------------------------------------------

void View::DrawLine( const Point & cFromPnt, const Point & cToPnt )
{
	Window *pcWindow = GetWindow();

	MovePenTo( cFromPnt );

	if( pcWindow != NULL )
	{
		GRndLine32_s *psCmd = static_cast < GRndLine32_s * >( pcWindow->_AllocRenderCmd( DRC_LINE32, this, sizeof( GRndLine32_s ) ) );

		if( psCmd != NULL )
		{
			psCmd->sToPos = cToPnt;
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

void View::DrawLine( const Point & cToPnt )
{
	Window *pcWindow = GetWindow();

	if( pcWindow != NULL )
	{
		GRndLine32_s *psCmd = static_cast < GRndLine32_s * >( pcWindow->_AllocRenderCmd( DRC_LINE32, this, sizeof( GRndLine32_s ) ) );

		if( psCmd != NULL )
		{
			psCmd->sToPos = cToPnt;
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

void View::FillRect( const Rect & cRect )
{
	Window *pcWindow = GetWindow();

	if( pcWindow != NULL )
	{
		GRndFillRect32_s *psCmd = static_cast < GRndFillRect32_s * >( pcWindow->_AllocRenderCmd( DRC_FILL_RECT32, this, sizeof( GRndFillRect32_s ) ) );

		if( psCmd != NULL )
		{
			psCmd->sRect = cRect;
			psCmd->sColor = m->m_sFgColor;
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

void View::FillRect( const Rect & cRect, Color32_s sColor )
{
	Window *pcWindow = GetWindow();

	if( pcWindow != NULL )
	{
		GRndFillRect32_s *psCmd = static_cast < GRndFillRect32_s * >( pcWindow->_AllocRenderCmd( DRC_FILL_RECT32, this, sizeof( GRndFillRect32_s ) ) );

		if( psCmd != NULL )
		{
			psCmd->sRect = cRect;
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

void View::EraseRect( const Rect & cRect )
{
	Window *pcWindow = GetWindow();

	if( pcWindow != NULL )
	{
		GRndFillRect32_s *psCmd = static_cast < GRndFillRect32_s * >( pcWindow->_AllocRenderCmd( DRC_FILL_RECT32, this, sizeof( GRndFillRect32_s ) ) );

		if( psCmd != NULL )
		{
			psCmd->sRect = cRect;
			psCmd->sColor = m->m_sEraseColor;
		}
		pcWindow->_PutRenderCmd();
	}
}

/** Render a bitmap into the view.
 * \par Description:
 *	DrawBitmap() copy a region of a bitmap into the view performing
 *	any required color space conversion.
 * \par
 *	How the bitmap is rendered depends on the drawing mode and the
 *	format of the source bitmap.
 * \par
 *	The following drawing modes are suppoted by DrawBitmap():
 * \par
 *	DM_COPY:<dl><dd>
 *		Copy the content of the bitmap directly into the view.
 *		Only color space conversion is performed (when needed). </dl>
 * 	DM_OVER:<dl><dd>
 *		Almost like DM_COPY but pixels with the value TRANSPARENT_CMAP8
 *		in CS_CMAP8 bitmaps or TRANSPARENT_RGB32 in CS_RGB32 bitmaps
 *		will not be copyed.</dl>
 * DM_BLEND:<dl><dd>
 *		Blend the bitmap into the original content of the view based
 *		on the bitmaps alpha channel. This mode only works for CS_RGB32
 *		bitmaps.</dl>
 *
 * \param pcBitmap
 *	The bitmap to render. Only CS_CMAP8, CS_RGB15, CS_RGB16, and CS_RGB32
 *	type bitmaps are currently supported.
 * \param cSrcRect
 *	The source rectangle. Only the area described by this rectangle will
 *	be copyed into the view.
 * \param cDstRect
 *	Destination rectangle.
 * \sa Bitmap
 * \author Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/

void View::DrawBitmap( const Bitmap * pcBitmap, const Rect & cSrcRect, const Rect & cDstRect )
{
	Window *pcWindow = GetWindow();

	if( pcWindow != NULL )
	{
		GRndDrawBitmap_s *psCmd = static_cast < GRndDrawBitmap_s * >( pcWindow->_AllocRenderCmd( DRC_DRAW_BITMAP, this, sizeof( GRndDrawBitmap_s ) ) );

		if( psCmd != NULL )
		{
			psCmd->hBitmapToken = pcBitmap->m_hHandle;
			psCmd->cSrcRect = cSrcRect;
			psCmd->cDstRect = cDstRect;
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

void View::DrawFrame( const Rect & a_cRect, uint32 nStyle )
{
	Rect cRect( a_cRect );

	Color32_s fg_save = GetFgColor();
	Color32_s bg_save = GetBgColor();
	
	cRect.Floor();
	bool bSunken = false;

	if( ( ( nStyle & FRAME_RAISED ) == 0 ) && ( nStyle & ( FRAME_RECESSED ) ) )
	{
		bSunken = true;
	}

	Color32_s sFgCol;
	Color32_s sBgCol;
	
	if (nStyle & FRAME_KEEP_COLOR)
	{
			sBgCol = bg_save;
			sFgCol = fg_save;
	}
	
	else
	{
		sFgCol = get_default_color(COL_SHINE);
		sBgCol = get_default_color(COL_SHADOW);
	}
	
	
	if( nStyle & FRAME_DISABLED )
	{
		sFgCol = Tint( sFgCol, 0.6f );
		sBgCol = Tint( sBgCol, 0.4f );
	}
	Color32_s sFgShadowCol = Tint( sFgCol, 0.6f );
	Color32_s sBgShadowCol = Tint( sBgCol, 0.5f );

	if( nStyle & FRAME_FLAT )
	{
		SetFgColor( ( bSunken ) ? sBgCol : sFgCol );
		MovePenTo( cRect.left, cRect.bottom );
		DrawLine( Point( cRect.left, cRect.top ) );
		DrawLine( Point( cRect.right, cRect.top ) );
		DrawLine( Point( cRect.right, cRect.bottom ) );
		DrawLine( Point( cRect.left, cRect.bottom ) );
	}
	else
	{
		if( nStyle & FRAME_THIN )
		{
			SetFgColor( ( bSunken ) ? sBgCol : sFgCol );
		}
		else
		{
			SetFgColor( ( bSunken ) ? sBgCol : sBgShadowCol );
		}

		MovePenTo( cRect.left, cRect.bottom );
		DrawLine( Point( cRect.left, cRect.top ) );
		DrawLine( Point( cRect.right, cRect.top ) );

		if( nStyle & FRAME_THIN )
		{
			SetFgColor( ( bSunken ) ? sFgCol : sBgCol );
		}
		else
		{
			SetFgColor( ( bSunken ) ? sBgCol : sBgShadowCol );
		}
		DrawLine( Point( cRect.right, cRect.bottom ) );
		DrawLine( Point( cRect.left, cRect.bottom ) );


		if( ( nStyle & FRAME_THIN ) == 0 )
		{
			if( nStyle & FRAME_ETCHED )
			{
				SetFgColor( ( bSunken ) ? sBgCol : sFgCol );

				MovePenTo( cRect.left + 1.0f, cRect.bottom - 1.0f );

				DrawLine( Point( cRect.left + 1.0f, cRect.top + 1.0f ) );
				DrawLine( Point( cRect.right - 1.0f, cRect.top + 1.0f ) );

				SetFgColor( ( bSunken ) ? sFgCol : sBgCol );

				DrawLine( Point( cRect.right - 1.0f, cRect.bottom - 1.0f ) );
				DrawLine( Point( cRect.left + 1.0f, cRect.bottom - 1.0f ) );
			}
			else
			{
				SetFgColor( ( bSunken ) ? sBgShadowCol : sFgCol );

				MovePenTo( cRect.left + 1.0f, cRect.bottom - 1.0f );

				DrawLine( Point( cRect.left + 1.0f, cRect.top + 1.0f ) );
				DrawLine( Point( cRect.right - 1.0f, cRect.top + 1.0f ) );

				SetFgColor( ( bSunken ) ? sFgShadowCol : sBgCol );

				MovePenTo( Point( cRect.right - 1.0f, cRect.top + 2.0f ) );
				DrawLine( Point( cRect.right - 1.0f, cRect.bottom - 1.0f ) );
				DrawLine( Point( cRect.left + 2.0f, cRect.bottom - 1.0f ) );
			}
			if( ( nStyle & FRAME_TRANSPARENT ) == 0 )
			{

				EraseRect( Rect( cRect.left + 2.0f, cRect.top + 2.0f, cRect.right - 2.0f, cRect.bottom - 2.0f ) );
			}
		}
		else
		{
			if( ( nStyle & FRAME_TRANSPARENT ) == 0 )
			{
				EraseRect( Rect( cRect.left + 1.0f, cRect.top + 1.0f, cRect.right - 1.0f, cRect.bottom - 1.0f ) );
			}
		}
	}

	SetFgColor( fg_save );
	SetBgColor( bg_save );
}
