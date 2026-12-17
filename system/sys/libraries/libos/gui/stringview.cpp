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

#include <gui/stringview.h>
#include <gui/font.h>
#include <graphics/controllook.h>
#include <graphics/graphics.h>
#include <graphics/gfont.h>
#include <graphics/textmetrics.h>
#include <graphics/penstyle.h>

#include <macros.h>
#include <math.h>
#include <algorithm>

using namespace os;

class StringView::Private
{
	public:
	Private() {
		m_cMinSize = IPoint( 0, 0 );
		m_cMaxSize = IPoint( 0, 0 );
		m_bHasBorder = false;
		m_nAlign = DTF_DEFAULT;
		m_eStyle = STYLE_BODY;
		m_bWrap = false;
		m_eEllipsize = graphics::TEXTLAYOUT_ELLIPSIZE_END;
		m_bCustomColor = false;
		m_bAccel = true;
		m_vWrapWidth = 0.0f;
	}

	// The font for the style, into cFont
	void GetFont( graphics::GFont& cFont ) const
	{
		graphics::GFont cBase;
		cFont = cBase;
		const int nSize = cFont.GetSize();
		switch( m_eStyle )
		{
			case STYLE_CAPTION:
				cFont.SetSize( int( nSize * 0.88 ) );
				break;
			case STYLE_HEADING:
				cFont.SetSize( int( nSize * 1.12 ) );
				cFont.SetWeight( graphics::FONT_WEIGHT_SEMIBOLD );
				break;
			case STYLE_TITLE:
				cFont.SetSize( int( nSize * 1.45 ) );
				cFont.SetWeight( graphics::FONT_WEIGHT_BOLD );
				break;
			default:
				break;
		}
	}

	String		m_cString;
	IPoint		m_cMinSize;
	IPoint		m_cMaxSize;
	uint32		m_nAlign;
	bool		m_bHasBorder;
	Style		m_eStyle;
	bool		m_bWrap;
	graphics::eEllipsizeMode m_eEllipsize;
	bool		m_bCustomColor;
	Color32_s	m_sColor;
	bool		m_bAccel;
	float		m_vWrapWidth;
};

// The border's room on each side
static const float BORDER = 4.0f;

/* Transparent, as Button is: the label sits on whatever its parent draws */
static uint32 label_flags( uint32 nFlags )
{
	return ( ( nFlags | WID_TRANSPARENT | WID_FULL_UPDATE_ON_RESIZE ) & ~WID_CLEAR_BACKGROUND );
}

/** Create a new StringView.
 * \param cFrame, cName, nResizeMask, nFlags
 *	See os::View::View( const Rect &cFrame, const String &cTitle, uint32 nResizeMask, uint32 nFlags )
 * \param cString
 *  The text to be displayed in the StringView.
 * \param nAlign
 *  A bitmask of os::drawtext_flags specifying the alignment of the text within the view.
 *****************************************************************************/
StringView::StringView( Rect cFrame, const String& cName, const String& cString, uint32 nAlign, uint32 nResizeMask, uint32 nFlags ):View( cFrame, cName, nResizeMask, label_flags( nFlags ) )
{
	m = new Private;
	m->m_nAlign = nAlign;
	m->m_cString = cString;
}

/** Create a new StringView (deprecated): eAlign is one os::alignment value. */
StringView::StringView( Rect cFrame, const String& cName, const String& cString, alignment eAlign, uint32 nResizeMask, uint32 nFlags ):View( cFrame, cName, nResizeMask, label_flags( nFlags ) )
{
	m = new Private;
	m->m_cString = cString;
	switch( eAlign ) {
		case ALIGN_RIGHT:	m->m_nAlign = DTF_ALIGN_RIGHT; break;
		case ALIGN_TOP:		m->m_nAlign = DTF_ALIGN_TOP; break;
		case ALIGN_BOTTOM:	m->m_nAlign = DTF_ALIGN_BOTTOM; break;
		case ALIGN_CENTER:	m->m_nAlign = DTF_ALIGN_CENTER; break;
		case ALIGN_LEFT:
		default:			m->m_nAlign = DTF_ALIGN_LEFT; break;
	}
}

StringView::~StringView()
{
	delete m;
}

void StringView::SetString( const String& cString )
{
	if( m->m_cString == cString )
		return;
	m->m_cString = cString;
	InvalidateLayout();
	Invalidate();
	Flush();
}

const String& StringView::GetString( void ) const
{
	return ( m->m_cString );
}

uint32 StringView::GetAlignment() const
{
	return m->m_nAlign;
}

void StringView::SetAlignment( uint32 nAlign )
{
	m->m_nAlign = nAlign;
	Invalidate();
	Flush();
}

bool StringView::HasBorder() const
{
	return m->m_bHasBorder;
}

void StringView::SetRenderBorder( bool bRender )
{
	m->m_bHasBorder = bRender;
	Invalidate();
	Flush();
}

void StringView::SetMinPreferredSize( int nWidthChars, int nHeightChars )
{
	m->m_cMinSize.x = nWidthChars;
	m->m_cMinSize.y = nHeightChars;
}

void StringView::SetMaxPreferredSize( int nWidthChars, int nHeightChars )
{
	m->m_cMaxSize.x = nWidthChars;
	m->m_cMaxSize.y = nHeightChars;
}

void StringView::SetStyle( Style eStyle )
{
	m->m_eStyle = eStyle;
	InvalidateLayout();
	Invalidate();
	Flush();
}

StringView::Style StringView::GetStyle() const
{
	return m->m_eStyle;
}

void StringView::SetWrap( bool bWrap )
{
	m->m_bWrap = bWrap;
	InvalidateLayout();
	Invalidate();
	Flush();
}

bool StringView::GetWrap() const
{
	return m->m_bWrap;
}

void StringView::SetEllipsize( graphics::eEllipsizeMode eMode )
{
	m->m_eEllipsize = eMode;
	Invalidate();
	Flush();
}

graphics::eEllipsizeMode StringView::GetEllipsize() const
{
	return m->m_eEllipsize;
}

void StringView::SetTextColor( const Color32_s& sColor )
{
	m->m_bCustomColor = true;
	m->m_sColor = sColor;
	Invalidate();
	Flush();
}

void StringView::ResetTextColor()
{
	m->m_bCustomColor = false;
	Invalidate();
	Flush();
}

void StringView::SetAccelShown( bool bShown )
{
	m->m_bAccel = bShown;
	Invalidate();
	Flush();
}

bool StringView::IsAccelShown() const
{
	return m->m_bAccel;
}

void StringView::SetWrapWidth( float vWidth )
{
	m->m_vWrapWidth = vWidth;
}

Point StringView::GetPreferredSize( bool bLargest ) const
{
	graphics::GFont cFont;
	m->GetFont( cFont );
	const float vBorder = m->m_bHasBorder ? BORDER * 2.0f : 0.0f;
	os::font_height sHeight;
	graphics::GetFontHeight( cFont, &sHeight );
	const float vLine = sHeight.ascender + sHeight.descender + sHeight.line_gap;
	const float vEm = graphics::MeasureText( "M", cFont, false ).x;

	if( bLargest )
	{
		return Point(
			m->m_cMaxSize.x > 0 ? m->m_cMaxSize.x * vEm + vBorder : COORD_MAX,
			m->m_cMaxSize.y > 0 ? m->m_cMaxSize.y * vLine + vBorder : COORD_MAX );
	}

	Point cExt;
	if( m->m_bWrap )
	{
		const float vWidth = m->m_vWrapWidth > 0.0f ? m->m_vWrapWidth : vEm * 0.6f * 40.0f;
		cExt = graphics::MeasureText( m->m_cString, cFont, m->m_bAccel, vWidth );
	}
	else
		cExt = graphics::MeasureText( m->m_cString, cFont, m->m_bAccel );
	cExt.y = std::max( cExt.y, vLine );
	return Point(
		ceil( m->m_cMinSize.x > 0 ? m->m_cMinSize.x * vEm + vBorder : cExt.x + vBorder ),
		ceil( m->m_cMinSize.y > 0 ? m->m_cMinSize.y * vLine + vBorder : cExt.y + vBorder ) );
}

void StringView::FrameSized( const Point& cDelta )
{
	Invalidate();
	Flush();
}


void StringView::Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	Rect cBounds = GetBounds();

	if( m->m_bHasBorder )
	{
		pcLook->DrawGroupFrame( cGraphics, this, cBounds, Rect( 0.0f, 0.0f, -1.0f, -1.0f ), 0 );
		cBounds.Resize( BORDER, BORDER, -BORDER, -BORDER );
	}
	if( !cBounds.IsValid() )
		return;

	// The colour: the caller's, else the text colour, quieter for the
	// secondary and caption styles
	graphics::Colour cText( graphics::Colour::COL_TEXT );
	if( m->m_bCustomColor )
		cText = graphics::Colour( m->m_sColor.red / 255.0, m->m_sColor.green / 255.0, m->m_sColor.blue / 255.0, m->m_sColor.alpha / 255.0 );
	else if( m->m_eStyle == STYLE_SECONDARY || m->m_eStyle == STYLE_CAPTION )
	{
		graphics::Colour cNormal( graphics::Colour::COL_NORMAL );
		cText.m_nRed = cText.m_nRed * 0.6 + cNormal.m_nRed * 0.4;
		cText.m_nGreen = cText.m_nGreen * 0.6 + cNormal.m_nGreen * 0.4;
		cText.m_nBlue = cText.m_nBlue * 0.6 + cNormal.m_nBlue * 0.4;
	}

	graphics::TextLayout cLayout;
	if( m->m_bAccel )
	{
		String cAccel = "_";
		String cAccelMark;
		cLayout.SetMarkupWithAccel( m->m_cString, cAccel, cAccelMark );
	}
	else
		cLayout.SetText( m->m_cString );
	graphics::GFont cFont;
	m->GetFont( cFont );
	cLayout.SetFont( cFont );

	if( m->m_nAlign & DTF_ALIGN_CENTER )
		cLayout.SetAlignment( graphics::TEXTLAYOUT_ALIGN_CENTER );
	else if( m->m_nAlign & DTF_ALIGN_RIGHT )
		cLayout.SetAlignment( graphics::TEXTLAYOUT_ALIGN_RIGHT );
	else
		cLayout.SetAlignment( graphics::TEXTLAYOUT_ALIGN_LEFT );
	if( m->m_nAlign & DTF_ALIGN_TOP )
		cLayout.SetVertAlignment( graphics::TEXTLAYOUT_ALIGN_TOP );
	else if( m->m_nAlign & DTF_ALIGN_BOTTOM )
		cLayout.SetVertAlignment( graphics::TEXTLAYOUT_ALIGN_BOTTOM );
	else
		cLayout.SetVertAlignment( graphics::TEXTLAYOUT_ALIGN_MIDDLE );

	if( m->m_bWrap )
		cLayout.SetWrap( graphics::TEXTLAYOUT_WRAP_WORD_CHAR );
	else
	{
		cLayout.SetSingleParagraphMode( true );
		cLayout.SetEllipsize( m->m_eEllipsize );
	}

	graphics::PenStyle cPen( cText );
	cGraphics.SetPen( cPen );
	cGraphics.DrawTextLayout( cBounds, cLayout );
}

Point StringView::GetMaxSize() const
{
	const Point cPref = GetPreferredSize( false );
	const Point cLargest = GetPreferredSize( true );
	if( m->m_bWrap )
		return Point( cLargest.x, COORD_MAX );
	// Set limits (SetMaxPreferredSize()) win; else no bigger than its text
	return Point( m->m_cMaxSize.x > 0 ? cLargest.x : cPref.x, m->m_cMaxSize.y > 0 ? cLargest.y : cPref.y );
}

bool StringView::HasHeightForWidth() const
{
	return m->m_bWrap;
}

void StringView::GetHeightForWidth( float vWidth, float* pvMin, float* pvMax, float* pvPreferred ) const
{
	graphics::GFont cFont;
	m->GetFont( cFont );
	const float vBorder = m->m_bHasBorder ? BORDER * 2.0f : 0.0f;
	os::font_height sHeight;
	graphics::GetFontHeight( cFont, &sHeight );
	const float vLine = sHeight.ascender + sHeight.descender + sHeight.line_gap;
	const float vText = std::max( vLine, graphics::MeasureText( m->m_cString, cFont, m->m_bAccel, std::max( 1.0f, vWidth - vBorder ) ).y );
	const float vHeight = ceil( vText + vBorder );
	if( pvMin ) *pvMin = vHeight;
	if( pvMax ) *pvMax = vHeight;
	if( pvPreferred ) *pvPreferred = vHeight;
}
