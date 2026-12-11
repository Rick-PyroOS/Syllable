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

#include <algorithm>
#include <math.h>
#include <gui/frameview.h>
#include <gui/font.h>
#include <graphics/controllook.h>
#include <graphics/graphics.h>
#include <graphics/gfont.h>
#include <graphics/textmetrics.h>

using namespace os;

// Where the label sits, and the space between the frame and its contents
static const float LABEL_LEFT = 12.0f;		// The label's left edge
static const float LABEL_GAP = 4.0f;		// Space on each side of the label, in the gap
static const float CONTENT_INSET = 8.0f;	// Frame to contents, left, right and bottom
static const float CONTENT_TOP = 6.0f;		// Label (or top edge) to contents

static uint32 frame_flags( uint32 nFlags )
{
	// Drawn over the parent, like the other controls
	return ( ( nFlags | WID_TRANSPARENT | WID_FULL_UPDATE_ON_RESIZE ) & ~WID_CLEAR_BACKGROUND );
}

/** FrameView constructor
 * \par Description:
 *	A rounded panel around its layout, with the label in a gap in its top
 *	edge.  The label is a string, or any view (SetLabel( View* )).
 * \author	Kurt Skauen (kurt@atheos.cx)
 *****************************************************************************/
FrameView::FrameView( const Rect & cFrame, const String & cName, const String & cLabel, uint32 nResizeMask, uint32 nFlags ):LayoutView( cFrame, cName, NULL, nResizeMask, frame_flags( nFlags ) ), m_cLabelString( cLabel )
{
	m_pcLabelView = NULL;
	m_cLabelSize = Point( 0.0f, 0.0f );
	_CalcStringLabelSize();
}

void FrameView::SetLabel( const String & cLabel )
{
	m_cLabelString = cLabel;
	if( m_pcLabelView == NULL )
		_CalcStringLabelSize();
	FrameSized( Point( 0.0f, 0.0f ) );
	Invalidate();
	Flush();
}

View *FrameView::SetLabel( View * pcLabel, bool bResizeToPreferred )
{
	View *pcOldLabel = m_pcLabelView;

	m_pcLabelView = pcLabel;
	if( pcOldLabel != NULL )
	{
		RemoveChild( pcOldLabel );
	}
	if( pcLabel != NULL )
	{
		pcLabel->Show( false );
		AddChild( pcLabel );
		if( bResizeToPreferred )
		{
			pcLabel->ResizeTo( pcLabel->GetPreferredSize( false ) );
		}
		pcLabel->MoveTo( LABEL_LEFT, 0.0f );
		pcLabel->Show( true );
		m_cLabelSize = pcLabel->GetFrame().Size(  );
	}
	else
		_CalcStringLabelSize();
	FrameSized( Point( 0.0f, 0.0f ) );
	Invalidate();
	Flush();
	return ( pcOldLabel );
}

String FrameView::GetLabelString() const
{
	return ( m_cLabelString );
}

View *FrameView::GetLabelView() const
{
	return ( m_pcLabelView );
}

void FrameView::AttachedToWindow()
{
	LayoutView::AttachedToWindow();
}

void FrameView::FrameSized( const Point & cDelta )
{
	Rect cBounds( GetNormalizedBounds() );

	LayoutNode *pcRoot = GetRoot();
	if( pcRoot != NULL )
	{
		Rect cClientFrame = cBounds;
		const float vTop = ( m_cLabelSize.y > 0.0f ? m_cLabelSize.y : CONTENT_INSET ) + CONTENT_TOP;
		cClientFrame.Resize( CONTENT_INSET, vTop, -CONTENT_INSET, -CONTENT_INSET );
		pcRoot->SetFrame( cClientFrame );
	}
	// The rounded corners move with the edges, so draw it all again
	Invalidate();
	Flush();
}

void FrameView::FontChanged( Font * pcNewFont )
{
	if( m_pcLabelView != NULL )
	{
		return;
	}
	_CalcStringLabelSize();
	FrameSized( Point( 0.0f, 0.0f ) );
}

void FrameView::_CalcStringLabelSize()
{
	if( m_cLabelString.size() == 0 )
	{
		m_cLabelSize = Point( 0.0f, 0.0f );
		return;
	}
	graphics::GFont cFont;
	cFont.SetWeight( graphics::FONT_WEIGHT_SEMIBOLD );
	graphics::GetFontHeight( cFont, &m_sFontHeight );
	m_cLabelSize = graphics::MeasureText( m_cLabelString, cFont, false );
	m_cLabelSize.x = ceil( m_cLabelSize.x );
	m_cLabelSize.y = ceil( std::max( m_cLabelSize.y, m_sFontHeight.ascender + m_sFontHeight.descender + m_sFontHeight.line_gap ) );
}

void FrameView::Paint( const Rect & cUpdateRect )
{
	// Drawn in Paint( const Rect&, graphics::Graphics& ), by the control look
}

void FrameView::Paint( const Rect & cUpdateRect, graphics::Graphics& cGraphics )
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	Rect cBounds = GetNormalizedBounds();
	cBounds.Floor();

	const bool bHasStrLabel = m_pcLabelView == NULL && m_cLabelString.size() > 0;
	const bool bHasLabel = bHasStrLabel || m_pcLabelView != NULL;

	// The gap in the top edge, a little wider than the label
	Rect cGap( 0.0f, 0.0f, -1.0f, -1.0f );
	if( bHasLabel )
		cGap = Rect( LABEL_LEFT - LABEL_GAP, 0.0f, LABEL_LEFT + m_cLabelSize.x + LABEL_GAP - 1.0f, m_cLabelSize.y - 1.0f );

	pcLook->DrawGroupFrame( cGraphics, this, cBounds, cGap, 0 );

	if( bHasStrLabel )
	{
		graphics::TextLayout cLayout;
		cLayout.SetText( m_cLabelString );
		graphics::GFont cFont;
		cFont.SetWeight( graphics::FONT_WEIGHT_SEMIBOLD );
		cLayout.SetFont( cFont );
		cLayout.SetSingleParagraphMode( true );
		cLayout.SetEllipsize( graphics::TEXTLAYOUT_ELLIPSIZE_END );
		cLayout.SetVertAlignment( graphics::TEXTLAYOUT_ALIGN_MIDDLE );
		Rect cLabel( LABEL_LEFT, 0.0f, std::min( LABEL_LEFT + m_cLabelSize.x, cBounds.right - LABEL_LEFT ), m_cLabelSize.y - 1.0f );
		graphics::Colour cText( graphics::Colour::COL_TEXT );
		graphics::PenStyle cPen( cText );
		cGraphics.SetPen( cPen );
		cGraphics.DrawTextLayout( cLabel, cLayout );
	}
}

Point FrameView::GetPreferredSize( bool bLargest ) const
{
	Point cSize = LayoutView::GetPreferredSize( bLargest );
	if( bLargest )
		return ( cSize );

	const float vTop = ( m_cLabelSize.y > 0.0f ? m_cLabelSize.y : CONTENT_INSET ) + CONTENT_TOP;
	cSize.x += CONTENT_INSET * 2.0f;
	cSize.y += vTop + CONTENT_INSET;
	// Room for the whole label
	cSize.x = std::max( cSize.x, LABEL_LEFT * 2.0f + m_cLabelSize.x );
	return ( cSize );
}

void FrameView::__FV_reserved1__() {}
void FrameView::__FV_reserved2__() {}
void FrameView::__FV_reserved3__() {}
void FrameView::__FV_reserved4__() {}
void FrameView::__FV_reserved5__() {}
