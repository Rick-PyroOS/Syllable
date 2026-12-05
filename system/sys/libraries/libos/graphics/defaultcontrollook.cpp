/*  libos - the highlevel API library for Pyro
 *  Copyright (C) 2026 The Pyro developers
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


#include <graphics/defaultcontrollook.h>
#include <graphics/colour.h>
#include <graphics/fillstyle.h>
#include <graphics/penstyle.h>
#include <graphics/shape.h>
#include <gui/view.h>

using namespace graphics;

// Note: Colour, FillStyle, PenStyle and Shape have no copy constructors
// (copying one shares, then double-frees, its private data).  Build them
// in place and use operator= ; never pass or return them by value.

class DefaultControlLook::Private
{
public:
};

DefaultControlLook::DefaultControlLook()
{
	m = new Private;
}

DefaultControlLook::~DefaultControlLook()
{
	delete m;
}

static double clamp01( double v )
{
	return( v < 0.0 ? 0.0 : ( v > 1.0 ? 1.0 : v ) );
}

void DefaultControlLook::Shade( Colour& cResult, const Colour& cColour, double vFactor )
{
	cResult.m_nRed = clamp01( cColour.m_nRed * vFactor );
	cResult.m_nGreen = clamp01( cColour.m_nGreen * vFactor );
	cResult.m_nBlue = clamp01( cColour.m_nBlue * vFactor );
	cResult.m_nAlpha = cColour.m_nAlpha;
}

void DefaultControlLook::Blend( Colour& cResult, const Colour& cA, const Colour& cB, double vMix )
{
	vMix = clamp01( vMix );
	cResult.m_nRed = cA.m_nRed * ( 1.0 - vMix ) + cB.m_nRed * vMix;
	cResult.m_nGreen = cA.m_nGreen * ( 1.0 - vMix ) + cB.m_nGreen * vMix;
	cResult.m_nBlue = cA.m_nBlue * ( 1.0 - vMix ) + cB.m_nBlue * vMix;
	cResult.m_nAlpha = cA.m_nAlpha * ( 1.0 - vMix ) + cB.m_nAlpha * vMix;
}

int DefaultControlLook::GetCornerRadius( os::View* pcView ) const
{
	return( 4 );
}

void DefaultControlLook::DrawBackground( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	Colour cBackground( Colour::COL_NORMAL );
	FillStyleSolid cFill( cBackground );

	cGraphics.SetFillStyle( cFill );
	cGraphics.FillRectangle( cRect );
}

void DefaultControlLook::DrawLabel( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, const os::String& cLabel, uint32 nState, eAlignmentMode eAlign, eVertAlignmentMode eVertAlign )
{
	// The theme's text colour (COL_TEXT), so labels follow light and dark
	Colour cText( Colour::COL_TEXT );

	if( nState & STATE_DISABLED )
	{
		Colour cNormal( Colour::COL_NORMAL );
		Blend( cText, cText, cNormal, 0.55 );
	}
	PenStyle cPen( cText );
	cGraphics.SetPen( cPen );
	cGraphics.DrawText( cRect, cLabel, eAlign, true, eVertAlign );
}

void DefaultControlLook::DrawFocusRing( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	if( nState & STATE_DISABLED )
		return;

	int nRadius = GetCornerRadius( pcView ) - 1;
	os::Rect cRing = cRect;
	cRing.Resize( 2.5f, 2.5f, -2.5f, -2.5f );
	if( !cRing.IsValid() )
		return;

	Colour cFocus( Colour::COL_FOCUS );
	PenStyle cPen( cFocus, 1.0 );
	cPen.SetDashes( "dotted" );

	Shape cShape;
	cShape.RoundRectangle( cRing, nRadius > 0 ? nRadius : 0 );
	cGraphics.SetPen( cPen );
	cGraphics.DrawShape( cShape );
}

void DefaultControlLook::DrawArrow( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, ArrowDirection eDirection, uint32 nState )
{
	// TODO: not drawn yet
}

void DefaultControlLook::DrawButton( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	const bool bDisabled = ( nState & STATE_DISABLED ) != 0;
	const bool bPressed = ( nState & ( STATE_ACTIVE | STATE_CHECKED ) ) != 0;
	const bool bHover = ( nState & STATE_HOVER ) != 0 && !bDisabled;
	const int nRadius = GetCornerRadius( pcView );

	// Stroke 1px lines on pixel centres, so they're crisp at 1x
	os::Rect cBox = cRect;
	cBox.Resize( 0.5f, 0.5f, -0.5f, -0.5f );

	Colour cBase( Colour::COL_NORMAL );
	Colour cShine( Colour::COL_SHINE );
	Colour cShadow( Colour::COL_SHADOW );

	// The fill: a soft vertical gradient, lighter on hover, darker and
	// reversed while pressed
	Colour cTop, cBottom;
	if( bPressed )
	{
		Shade( cTop, cBase, 0.82 );
		Shade( cBottom, cBase, 0.92 );
	}
	else
	{
		Shade( cTop, cBase, bHover ? 1.18 : 1.10 );
		Shade( cBottom, cBase, bHover ? 1.00 : 0.93 );
	}

	Shape cOuter;
	cOuter.RoundRectangle( cBox, nRadius );

	FillStyleLinear cFill( os::Point( 0.0f, cBox.top ), os::Point( 0.0f, cBox.bottom ) );
	cFill.AddColourStop( 0.0, cTop );
	cFill.AddColourStop( 1.0, cBottom );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillShape( cOuter );

	// A light inner edge, so the button looks raised (not while pressed)
	if( !bPressed && !bDisabled )
	{
		os::Rect cInnerBox = cBox;
		cInnerBox.Resize( 1.0f, 1.0f, -1.0f, -1.0f );
		if( cInnerBox.IsValid() )
		{
			Colour cHighlight;
			cHighlight = cShine;
			cHighlight.m_nAlpha = 0.6;

			Shape cInner;
			cInner.RoundRectangle( cInnerBox, nRadius > 1 ? nRadius - 1 : 0 );
			PenStyle cHighlightPen( cHighlight, 1.0 );
			cGraphics.SetPen( cHighlightPen );
			cGraphics.DrawShape( cInner );
		}
	}

	// The border: the focus colour for the default button and on hover,
	// faded when disabled
	Colour cBorder;
	if( bDisabled )
		Blend( cBorder, cShadow, cBase, 0.5 );
	else if( nState & STATE_DEFAULT )
		Shade( cBorder, Colour( Colour::COL_FOCUS ), 0.85 );
	else if( bHover )
		cBorder = Colour( Colour::COL_ICON_SELECTED );
	else
		cBorder = cShadow;

	PenStyle cBorderPen( cBorder, ( nState & STATE_DEFAULT ) && !bDisabled ? 1.5 : 1.0 );
	cGraphics.SetPen( cBorderPen );
	cGraphics.DrawShape( cOuter );
}

os::Rect DefaultControlLook::GetButtonPadding( os::View* pcView )
{
	return( os::Rect( 8.0f, 4.0f, 8.0f, 4.0f ) );
}

void DefaultControlLook::DrawCheckBox( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// TODO: not drawn yet
}

void DefaultControlLook::DrawRadioButton( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// TODO: not drawn yet
}

os::Point DefaultControlLook::GetIndicatorSize( os::View* pcView )
{
	return( os::Point( 13.0f, 13.0f ) );
}

float DefaultControlLook::GetIndicatorSpacing( os::View* pcView )
{
	return( 5.0f );
}

void DefaultControlLook::DrawScrollBarTrack( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, os::orientation eOrientation, uint32 nState )
{
	// TODO: not drawn yet
}

void DefaultControlLook::DrawScrollBarThumb( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, os::orientation eOrientation, uint32 nState )
{
	// TODO: not drawn yet
}

void DefaultControlLook::DrawScrollBarButton( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, ArrowDirection eDirection, uint32 nState )
{
	// TODO: not drawn yet
}

float DefaultControlLook::GetScrollBarSize( os::View* pcView )
{
	return( 16.0f );
}

void DefaultControlLook::DrawSliderTrack( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, const os::Rect& cFill, os::orientation eOrientation, uint32 nState )
{
	// TODO: not drawn yet
}

void DefaultControlLook::DrawSliderKnob( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, os::orientation eOrientation, uint32 nState )
{
	// TODO: not drawn yet
}

void DefaultControlLook::DrawSliderTicks( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, int nCount, os::orientation eOrientation, uint32 nState )
{
	// TODO: not drawn yet
}

os::Point DefaultControlLook::GetSliderKnobSize( os::View* pcView, os::orientation eOrientation )
{
	return( eOrientation == os::HORIZONTAL ? os::Point( 11.0f, 17.0f ) : os::Point( 17.0f, 11.0f ) );
}

void DefaultControlLook::DrawProgressBar( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, float vProgress, os::orientation eOrientation, uint32 nState )
{
	// TODO: not drawn yet
}

void DefaultControlLook::DrawTextField( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// TODO: not drawn yet
}

os::Rect DefaultControlLook::GetTextFieldInsets( os::View* pcView )
{
	return( os::Rect( 2.0f, 2.0f, 2.0f, 2.0f ) );
}

void DefaultControlLook::DrawSpinnerButton( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, ArrowDirection eDirection, uint32 nState )
{
	// TODO: not drawn yet
}

void DefaultControlLook::DrawDropdownButton( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// TODO: not drawn yet
}

void DefaultControlLook::DrawTabBar( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// TODO: not drawn yet
}

void DefaultControlLook::DrawTab( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nPosition, uint32 nState )
{
	// TODO: not drawn yet
}

void DefaultControlLook::DrawTabPage( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// TODO: not drawn yet
}

float DefaultControlLook::GetTabBarHeight( os::View* pcView )
{
	return( 22.0f );
}

void DefaultControlLook::DrawMenuBar( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// TODO: not drawn yet
}

void DefaultControlLook::DrawMenuBackground( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// TODO: not drawn yet
}

void DefaultControlLook::DrawMenuItem( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// TODO: not drawn yet
}

void DefaultControlLook::DrawMenuSeparator( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// TODO: not drawn yet
}

void DefaultControlLook::DrawListHeader( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// TODO: not drawn yet
}

void DefaultControlLook::DrawListColumn( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// TODO: not drawn yet
}

void DefaultControlLook::DrawListRow( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, int nRow, uint32 nState )
{
	// TODO: not drawn yet
}

void DefaultControlLook::DrawTreeExpander( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// TODO: not drawn yet
}

void DefaultControlLook::DrawGroupFrame( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, const os::Rect& cLabelRect, uint32 nState )
{
	// TODO: not drawn yet
}

void DefaultControlLook::DrawSeparator( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, os::orientation eOrientation, uint32 nState )
{
	// TODO: not drawn yet
}

void DefaultControlLook::DrawSplitter( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, os::orientation eOrientation, uint32 nState )
{
	// TODO: not drawn yet
}

void DefaultControlLook::DrawToolBar( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// TODO: not drawn yet
}

void DefaultControlLook::DrawStatusBar( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// TODO: not drawn yet
}

void DefaultControlLook::DrawStatusBarPanel( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// TODO: not drawn yet
}

void DefaultControlLook::DrawToolTip( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// TODO: not drawn yet
}
