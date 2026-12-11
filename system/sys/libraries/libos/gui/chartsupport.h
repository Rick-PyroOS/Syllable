/*  libos - drawing shared by ChartView, GaugeView, RingGauge and
 *  TimelineView (private)
 *  Copyright (C) 2026 The Pyro developers
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#ifndef __F_GUI_CHARTSUPPORT_H__
#define __F_GUI_CHARTSUPPORT_H__

#include <graphics/graphics.h>
#include <graphics/gfont.h>
#include <graphics/textlayout.h>
#include <graphics/textmetrics.h>
#include <graphics/fillstyle.h>
#include <graphics/penstyle.h>
#include <graphics/colour.h>
#include <graphics/shape.h>

#include <math.h>

namespace os_priv
{

/** The view font scaled by vScale, bold or not */
inline graphics::GFont chart_font( double vScale = 1.0, bool bBold = false )
{
	graphics::GFont cFont;
	if( vScale != 1.0 )
	{
		if( cFont.IsAbsoluteSize() )
			cFont.SetAbsoluteSize( cFont.GetSize() * vScale );
		else
			cFont.SetSize( int( cFont.GetSize() * vScale + 0.5 ) );
	}
	if( bBold )
		cFont.SetWeight( graphics::FONT_WEIGHT_SEMIBOLD );
	return cFont;
}

inline float text_width( const os::String& cText, const graphics::GFont& cFont )
{
	return ceil( graphics::MeasureText( cText, cFont, false ).x );
}

inline float text_height( const graphics::GFont& cFont )
{
	return ceil( graphics::MeasureText( "Ag", cFont, false ).y );
}

/** One line of text in cRect, aligned, in cColour */
inline void draw_text( graphics::Graphics& g, const os::Rect& cRect, const os::String& cText, const graphics::GFont& cFont,
		       const graphics::Colour& cColour, graphics::eAlignmentMode eAlign = graphics::TEXTLAYOUT_ALIGN_LEFT,
		       graphics::eVertAlignmentMode eVert = graphics::TEXTLAYOUT_ALIGN_MIDDLE )
{
	graphics::TextLayout cLayout;
	graphics::GFont cCopyFont( cFont );
	cLayout.SetFont( cCopyFont );
	cLayout.SetText( cText );
	cLayout.SetSingleParagraphMode( true );
	cLayout.SetAlignment( eAlign );
	cLayout.SetVertAlignment( eVert );
	graphics::Colour cCopy( cColour );
	graphics::PenStyle cPen( cCopy );
	g.SetPen( cPen );
	g.DrawTextLayout( cRect, cLayout );
}

/** cColour at vAlpha of its alpha */
inline graphics::Colour with_alpha( const graphics::Colour& c, double vAlpha )
{
	return graphics::Colour( c.m_nRed, c.m_nGreen, c.m_nBlue, c.m_nAlpha * vAlpha );
}

/** a to b by t */
inline graphics::Colour mix( const graphics::Colour& a, const graphics::Colour& b, double t )
{
	return graphics::Colour( a.m_nRed + ( b.m_nRed - a.m_nRed ) * t, a.m_nGreen + ( b.m_nGreen - a.m_nGreen ) * t,
				 a.m_nBlue + ( b.m_nBlue - a.m_nBlue ) * t, a.m_nAlpha + ( b.m_nAlpha - a.m_nAlpha ) * t );
}

inline void fill( graphics::Graphics& g, const graphics::Colour& c )
{
	graphics::Colour cCopy( c );
	graphics::FillStyleSolid cStyle( cCopy );
	g.SetFillStyle( cStyle );
}

inline void pen( graphics::Graphics& g, const graphics::Colour& c, double vWidth, graphics::eLineCap eCap = graphics::LINE_CAP_BUTT )
{
	graphics::Colour cCopy( c );
	graphics::PenStyle cPen( cCopy, vWidth );
	cPen.SetLineCap( eCap );
	g.SetPen( cPen );
}

}	// namespace os_priv

#endif
