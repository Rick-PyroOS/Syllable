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
#include <graphics/svgimage.h>
#include <graphics/textmetrics.h>
#include <gui/view.h>
#include <util/appserverconfig.h>
#include <util/json.h>
#include <util/locker.h>
#include <math.h>
#include <string.h>
#include <algorithm>
#include <map>
#include <string>

using namespace graphics;

// Note: Colour, FillStyle, PenStyle and Shape have no copy constructors
// (copying one shares, then double-frees, its private data).  Build them
// in place and use operator= ; never pass or return them by value.

class DefaultControlLook::Private
{
public:
	Private() : m_cLock( "default_control_look_lock" ), m_bHaveMode( false ), m_bDark( false ), m_vCaretWidth( 0.0f )
	{
	}

	// Asks the appserver for the theme and its mode; the caller holds m_cLock
	void FetchTheme()
	{
		if( m_bHaveMode )
			return;
		try
		{
			// One round trip to the appserver; cached until ColorConfigChanged()
			os::AppserverConfig cConfig;
			m_cMode = cConfig.GetThemeMode();
			m_bDark = ( m_cMode == "dark" );
			m_cTheme = cConfig.GetTheme();
		}
		catch( ... )
		{
			// AppserverConfig's constructor throws if the appserver doesn't answer
			m_cMode = "light";
			m_bDark = false;
			m_cTheme = "";
		}
		LoadControls();
		m_bHaveMode = true;
	}

	// Reads the "controls" object of the theme's mode (the appserver's
	// mode rules: a mode the theme doesn't have falls back to "light"),
	// e.g.  "controls": { "warning": "#f9a825", "caret_width": 2 }.
	// The caller holds m_cLock
	void LoadControls()
	{
		m_cControlColours.clear();
		m_vCaretWidth = 0.0f;

		// A theme name is a file name in THEMES_DIR, never a path
		if( m_cTheme == "" || strchr( m_cTheme.c_str(), '/' ) != NULL )
			return;

		os::JSON cTheme;
		if( cTheme.Load( os::String( "/system/config/themes/" ) + m_cTheme + ".json" ) != 0 || cTheme.HasError() )
			return;
		os::JSON cModes = cTheme.GetObject( "modes" );
		os::String cMode = m_cMode;
		if( !cModes.HasValue( cMode.c_str() ) )
			cMode = "light";
		if( !cModes.HasValue( cMode.c_str() ) )
			return;
		os::JSON cColours = cModes.GetObject( cMode.c_str() );
		if( !cColours.HasValue( "controls" ) )
			return;
		os::JSON cControls = cColours.GetObject( "controls" );

		static const char* const apzColours[] = { "warning", "error", "caret", "selection_inactive", "selection_inactive_text" };
		const os::Color32_s sNone( 0, 0, 0, 0 );
		for( size_t i = 0; i < sizeof( apzColours ) / sizeof( apzColours[0] ); ++i )
		{
			if( cControls.HasValue( apzColours[i] ) )
				m_cControlColours[apzColours[i]] = cControls.GetColor32( apzColours[i], sNone );
		}
		m_vCaretWidth = cControls.GetFloat( "caret_width", 0.0f );
		if( m_vCaretWidth < 0.0f || m_vCaretWidth > 8.0f )
			m_vCaretWidth = 0.0f;	// nonsense: use the look's own
	}

	// Locking: m_cLock guards the fields below, and is never held
	// while calling into SVGImage (whose cache has its own lock) or
	// drawing, so the two locks are never nested.
	os::Locker	m_cLock;		// windows paint from their own threads
	bool		m_bHaveMode;	// the fields below are valid
	bool		m_bDark;		// the appserver's theme mode is "dark"
	os::String	m_cMode;		// the appserver's theme mode ("light", "dark")
	os::String	m_cTheme;		// the appserver's theme, "" for none
	std::map<std::string, os::Color32_s> m_cControlColours;	// the mode's "controls" colours
	float		m_vCaretWidth;	// its "caret_width", 0 if not set
};

// Where themes keep their files, as the appserver's config.cpp and the Pyro
// decorator have it.  A theme's control glyphs are
// <THEMES_DIR>/<theme>/controls/<name>.svg
static const char* const THEMES_DIR = "/system/config/themes";
static const char* const FALLBACK_THEME = "Pyro";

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

bool DefaultControlLook::IsDarkMode()
{
	os::AutoLocker cLock( &m->m_cLock );

	m->FetchTheme();
	return( m->m_bDark );
}

os::String DefaultControlLook::GetThemeName()
{
	os::AutoLocker cLock( &m->m_cLock );

	m->FetchTheme();
	return( m->m_cTheme );
}

bool DefaultControlLook::DrawThemeGlyph( Graphics& cGraphics, const char* pzName, const os::Rect& cRect, const Colour& cTint )
{
	// The theme's name under m_cLock, then nothing held from here on
	const os::String cTheme = GetThemeName();

	SVGImage* pcGlyph = NULL;
	if( cTheme != "" )
		pcGlyph = SVGImage::Load( os::String( THEMES_DIR ) + "/" + cTheme + "/controls/" + pzName + ".svg" );
	if( pcGlyph == NULL && cTheme != FALLBACK_THEME )
		pcGlyph = SVGImage::Load( os::String( THEMES_DIR ) + "/" + FALLBACK_THEME + "/controls/" + pzName + ".svg" );
	if( pcGlyph == NULL )
		return( false );

	cGraphics.DrawSVG( *pcGlyph, cRect, cTint );
	pcGlyph->Release();
	return( true );
}

void DefaultControlLook::ColorConfigChanged()
{
	{
		os::AutoLocker cLock( &m->m_cLock );
		m->m_bHaveMode = false;		// ask the appserver again at the next paint
	}

	// The theme may have changed, so its glyphs may have.  After m_cLock is
	// released, so the look's lock and the cache's are never nested
	SVGImage::FlushCache();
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
	// The theme's text colour (COL_TEXT), so labels follow light and dark;
	// on an accent fill, the selection's text colour
	Colour cText( Colour::COL_TEXT );
	if( nState & STATE_ON_ACCENT )
		cText = Colour( Colour::COL_SELECTION_TEXT );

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
	// The text colour, faded when disabled
	Colour cText( Colour::COL_TEXT );
	Colour cTint;
	if( nState & STATE_DISABLED )
	{
		Colour cBackground( Colour::COL_NORMAL );
		Blend( cTint, cText, cBackground, 0.55 );
	}
	else
		cTint = cText;

	// The theme's glyph: controls/arrow-{up,down,left,right}.svg
	static const char* const apzNames[] = { "arrow-up", "arrow-down", "arrow-left", "arrow-right" };
	if( DrawThemeGlyph( cGraphics, apzNames[eDirection], cRect, cTint ) )
		return;

	// None: a filled triangle, 7 x 3.5 px (pointing up or down) centred
	const float vCx = cRect.left + ( cRect.Width() + 1.0f ) / 2.0f;
	const float vCy = cRect.top + ( cRect.Height() + 1.0f ) / 2.0f;
	const float s = 3.5f;		// half the base
	const float h = 1.75f;		// half the height

	Shape cArrow;
	switch( eDirection )
	{
		case ARROW_UP:
			cArrow.MoveTo( os::Point( vCx - s, vCy + h ) );
			cArrow.LineTo( os::Point( vCx + s, vCy + h ) );
			cArrow.LineTo( os::Point( vCx, vCy - h ) );
			break;
		case ARROW_DOWN:
			cArrow.MoveTo( os::Point( vCx - s, vCy - h ) );
			cArrow.LineTo( os::Point( vCx + s, vCy - h ) );
			cArrow.LineTo( os::Point( vCx, vCy + h ) );
			break;
		case ARROW_LEFT:
			cArrow.MoveTo( os::Point( vCx + h, vCy - s ) );
			cArrow.LineTo( os::Point( vCx + h, vCy + s ) );
			cArrow.LineTo( os::Point( vCx - h, vCy ) );
			break;
		case ARROW_RIGHT:
		default:
			cArrow.MoveTo( os::Point( vCx - h, vCy - s ) );
			cArrow.LineTo( os::Point( vCx - h, vCy + s ) );
			cArrow.LineTo( os::Point( vCx + h, vCy ) );
			break;
	}
	cArrow.CloseShape();

	FillStyleSolid cFill( cTint );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillShape( cArrow );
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
	if( !cBox.IsValid() )
		return;

	Colour cBase( Colour::COL_NORMAL );
	Colour cShine( Colour::COL_SHINE );
	Colour cShadow( Colour::COL_SHADOW );

	Shape cOuter;

	if (bDrawFrame){
		cOuter.RoundRectangle( cBox, nRadius );
	}
	// Flat (toolbar and icon buttons): nothing until the mouse is over it,
	// then a soft wash of the text colour; pressed or on, a deeper one
	if( ( nState & STATE_FLAT ) && !( nState & ( STATE_ACCENT | STATE_DESTRUCTIVE ) ) )
	{
		if( bDisabled || ( !bHover && !bPressed ) )
			return;
		Colour cText( Colour::COL_TEXT );
		Colour cWash;
		Blend( cWash, cBase, cText, bPressed ? 0.14 : 0.07 );
		FillStyleSolid cFlatFill( cWash );
		cGraphics.SetFillStyle( cFlatFill );
		cGraphics.FillShape( cOuter );
		return;
	}

	// Accent and destructive: a solid fill of the accent (or error)
	// colour, lighter on hover, deeper while pressed
	if( nState & ( STATE_ACCENT | STATE_DESTRUCTIVE ) )
	{
		Colour cFillColour, cOn;
		if( nState & STATE_DESTRUCTIVE )
		{
			GetErrorColour( cFillColour );
			if( bDisabled )
				Blend( cFillColour, cFillColour, cBase, 0.55 );
		}
		else
			GetAccentColours( nState, cFillColour, cOn );
		if( !bDisabled )
		{
			if( bPressed )
				Shade( cFillColour, cFillColour, 0.85 );
			else if( bHover )
				Shade( cFillColour, cFillColour, 1.1 );
		}
		Colour cTop, cBottom;
		Shade( cTop, cFillColour, bPressed ? 0.97 : 1.05 );
		Shade( cBottom, cFillColour, bPressed ? 1.0 : 0.95 );
		FillStyleLinear cAccentFill( os::Point( 0.0f, cBox.top ), os::Point( 0.0f, cBox.bottom ) );
		cAccentFill.AddColourStop( 0.0, cTop );
		cAccentFill.AddColourStop( 1.0, cBottom );
		cGraphics.SetFillStyle( cAccentFill );
		cGraphics.FillShape( cOuter );

		Colour cEdge;
		Shade( cEdge, cFillColour, 0.8 );
		PenStyle cEdgePen( cEdge, 1.0 );
		cGraphics.SetPen( cEdgePen );
		cGraphics.DrawShape( cOuter );
		return;
	}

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
	DrawIndicatorBox( cGraphics, pcView, cRect, nState, false );

	const bool bOn = ( nState & ( STATE_CHECKED | STATE_PARTIAL ) ) != 0;
	if( !bOn )
		return;

	Colour cAccent, cMark;
	GetAccentColours( nState, cAccent, cMark );
	const float s = std::min( cRect.Width(), cRect.Height() ) + 1.0f;
	const float x = cRect.left + ( cRect.Width() + 1.0f - s ) / 2.0f;
	const float y = cRect.top + ( cRect.Height() + 1.0f - s ) / 2.0f;

	PenStyle cPen( cMark, std::max( 1.5, s / 8.0 ) );
	cPen.SetLineCap( LINE_CAP_ROUND );
	cPen.SetLineJoin( LINE_JOIN_ROUND );
	cGraphics.SetPen( cPen );
	Shape cMarkShape;
	if( nState & STATE_PARTIAL )
	{
		// A dash
		cMarkShape.MoveTo( os::Point( x + s * 0.28f, y + s * 0.5f ) );
		cMarkShape.LineTo( os::Point( x + s * 0.72f, y + s * 0.5f ) );
	}
	else
	{
		// A tick
		cMarkShape.MoveTo( os::Point( x + s * 0.25f, y + s * 0.52f ) );
		cMarkShape.LineTo( os::Point( x + s * 0.43f, y + s * 0.70f ) );
		cMarkShape.LineTo( os::Point( x + s * 0.76f, y + s * 0.32f ) );
	}
	cGraphics.DrawShape( cMarkShape );
}

void DefaultControlLook::DrawRadioButton( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	DrawIndicatorBox( cGraphics, pcView, cRect, nState, true );
	if( !( nState & STATE_CHECKED ) )
		return;

	// A dot in the selection's text colour
	Colour cAccent, cDot;
	GetAccentColours( nState, cAccent, cDot );
	const float s = std::min( cRect.Width(), cRect.Height() ) + 1.0f;
	const float vCx = cRect.left + ( cRect.Width() + 1.0f ) / 2.0f;
	const float vCy = cRect.top + ( cRect.Height() + 1.0f ) / 2.0f;
	const float r = ( nState & STATE_ACTIVE ) ? s * 0.22f : s * 0.18f;
	Shape cDotShape;
	cDotShape.Arc( os::Point( vCx, vCy ), r, 0.0, 2.0 * M_PI );
	cDotShape.CloseShape();
	FillStyleSolid cFill( cDot );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillShape( cDotShape );
}

os::Point DefaultControlLook::GetIndicatorSize( os::View* pcView )
{
	return( os::Point( 16.0f, 16.0f ) );
}

float DefaultControlLook::GetIndicatorSpacing( os::View* pcView )
{
	return( 7.0f );
}

void DefaultControlLook::DrawScrollBarTrack( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, os::orientation eOrientation, uint32 nState )
{
	// A quiet trough the width of the bar, a shade off the window's colour,
	// with a hairline along its inner edge; a little darker on hover so it
	// reads as a place to click
	Colour cNormal( Colour::COL_NORMAL );
	Colour cText( Colour::COL_TEXT );
	Colour cTrack;
	Blend( cTrack, cNormal, cText, ( nState & STATE_HOVER ) && !( nState & STATE_DISABLED ) ? 0.05 : 0.025 );
	FillStyleSolid cFill( cTrack );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillRectangle( cRect );

	Colour cLine;
	GetLineColour( cLine, 0.3 );
	FillStyleSolid cLineFill( cLine );
	cGraphics.SetFillStyle( cLineFill );
	if( eOrientation == os::VERTICAL )
		cGraphics.FillRectangle( os::Rect( cRect.left, cRect.top, cRect.left, cRect.bottom ) );
	else
		cGraphics.FillRectangle( os::Rect( cRect.left, cRect.top, cRect.right, cRect.top ) );
}

void DefaultControlLook::DrawScrollBarThumb( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, os::orientation eOrientation, uint32 nState )
{
	// A pill inset from the track: thin and quiet, thicker and stronger
	// on hover, the accent colour while dragged
	const bool bDisabled = ( nState & STATE_DISABLED ) != 0;
	const bool bHover = ( nState & STATE_HOVER ) != 0 && !bDisabled;
	const bool bActive = ( nState & STATE_ACTIVE ) != 0 && !bDisabled;
	const float vInset = ( bHover || bActive ) ? 3.0f : 4.0f;

	os::Rect cBox = cRect;
	if( eOrientation == os::VERTICAL )
		cBox.Resize( vInset, 2.0f, -vInset + 1.0f, -2.0f );
	else
		cBox.Resize( 2.0f, vInset, -2.0f, -vInset + 1.0f );
	cBox.right += 1.0f;
	cBox.bottom += 1.0f;
	if( !cBox.IsValid() )
		return;

	Colour cThumb;
	if( bActive )
	{
		Colour cOn;
		GetAccentColours( nState, cThumb, cOn );
	}
	else
	{
		Colour cNormal( Colour::COL_NORMAL );
		Colour cText( Colour::COL_TEXT );
		Blend( cThumb, cNormal, cText, bDisabled ? 0.15 : ( bHover ? 0.45 : 0.3 ) );
	}
	const float vThick = eOrientation == os::VERTICAL ? cBox.Width() : cBox.Height();
	Shape cShape;
	cShape.RoundRectangle( cBox, vThick / 2.0f );
	FillStyleSolid cFill( cThumb );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillShape( cShape );
}

void DefaultControlLook::DrawScrollBarButton( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, ArrowDirection eDirection, uint32 nState )
{
	// The track behind it, a wash on hover and pressed, and the arrow
	const bool bDisabled = ( nState & STATE_DISABLED ) != 0;
	DrawScrollBarTrack( cGraphics, pcView, cRect, ( eDirection == ARROW_UP || eDirection == ARROW_DOWN ) ? os::VERTICAL : os::HORIZONTAL, nState & STATE_DISABLED );
	if( !bDisabled && ( nState & ( STATE_HOVER | STATE_ACTIVE ) ) )
	{
		os::Rect cBox = cRect;
		cBox.Resize( 2.0f, 2.0f, -1.0f, -1.0f );
		cBox.right += 1.0f;
		cBox.bottom += 1.0f;
		if( cBox.IsValid() )
		{
			Colour cNormal( Colour::COL_NORMAL );
			Colour cText( Colour::COL_TEXT );
			Colour cWash;
			Blend( cWash, cNormal, cText, ( nState & STATE_ACTIVE ) ? 0.16 : 0.08 );
			Shape cShape;
			cShape.RoundRectangle( cBox, 3.0 );
			FillStyleSolid cFill( cWash );
			cGraphics.SetFillStyle( cFill );
			cGraphics.FillShape( cShape );
		}
	}
	DrawArrow( cGraphics, pcView, cRect, eDirection, nState & STATE_DISABLED );
}

float DefaultControlLook::GetScrollBarSize( os::View* pcView )
{
	return( 14.0f );
}

void DefaultControlLook::DrawSliderTrack( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, const os::Rect& cFill, os::orientation eOrientation, uint32 nState )
{
	// A thin rounded groove through the middle of cRect, filled with the
	// accent colour over cFill (the part before the knob)
	const bool bDisabled = ( nState & STATE_DISABLED ) != 0;
	const float vThick = 4.0f;
	os::Rect cGroove = cRect;
	if( eOrientation == os::VERTICAL )
	{
		const float x = floor( cRect.left + ( cRect.Width() + 1.0f - vThick ) / 2.0f );
		cGroove = os::Rect( x, cRect.top, x + vThick, cRect.bottom + 1.0f );
	}
	else
	{
		const float y = floor( cRect.top + ( cRect.Height() + 1.0f - vThick ) / 2.0f );
		cGroove = os::Rect( cRect.left, y, cRect.right + 1.0f, y + vThick );
	}
	if( !cGroove.IsValid() )
		return;

	Colour cNormal( Colour::COL_NORMAL );
	Colour cText( Colour::COL_TEXT );
	Colour cTrough;
	Blend( cTrough, cNormal, cText, bDisabled ? 0.1 : 0.18 );
	Shape cShape;
	cShape.RoundRectangle( cGroove, vThick / 2.0f );
	FillStyleSolid cTroughFill( cTrough );
	cGraphics.SetFillStyle( cTroughFill );
	cGraphics.FillShape( cShape );

	os::Rect cDone = cGroove;
	if( eOrientation == os::VERTICAL )
	{
		cDone.top = std::max( cGroove.top, cFill.top );
		cDone.bottom = std::min( cGroove.bottom, cFill.bottom + 1.0f );
	}
	else
	{
		cDone.left = std::max( cGroove.left, cFill.left );
		cDone.right = std::min( cGroove.right, cFill.right + 1.0f );
	}
	if( cDone.IsValid() && cDone.Width() > 0.0f && cDone.Height() > 0.0f )
	{
		Colour cAccent, cOn;
		GetAccentColours( nState, cAccent, cOn );
		Shape cDoneShape;
		cDoneShape.RoundRectangle( cDone, vThick / 2.0f );
		FillStyleSolid cDoneFill( cAccent );
		cGraphics.SetFillStyle( cDoneFill );
		cGraphics.FillShape( cDoneShape );
	}
}

void DefaultControlLook::DrawSliderKnob( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, os::orientation eOrientation, uint32 nState )
{
	// A round knob: the text background with a soft border and shadow, an
	// accent ring on hover and focus, a little smaller while pressed
	const bool bDisabled = ( nState & STATE_DISABLED ) != 0;
	const float s = std::min( cRect.Width(), cRect.Height() ) + 1.0f;
	const float vCx = cRect.left + ( cRect.Width() + 1.0f ) / 2.0f;
	const float vCy = cRect.top + ( cRect.Height() + 1.0f ) / 2.0f;
	float r = s / 2.0f - 1.0f;
	if( r < 2.0f )
		return;

	// The shadow
	if( !bDisabled )
	{
		Colour cShadow( 0.0, 0.0, 0.0, IsDarkMode() ? 0.35 : 0.18 );
		Shape cShadowShape;
		cShadowShape.Arc( os::Point( vCx, vCy + 1.0f ), r, 0.0, 2.0 * M_PI );
		cShadowShape.CloseShape();
		FillStyleSolid cShadowFill( cShadow );
		cGraphics.SetFillStyle( cShadowFill );
		cGraphics.FillShape( cShadowShape );
	}

	Colour cNormal( Colour::COL_NORMAL );
	Colour cFace;
	if( IsDarkMode() )
		Shade( cFace, cNormal, 1.6 );
	else
		cFace = Colour( 1.0, 1.0, 1.0 );
	if( bDisabled )
		Blend( cFace, cFace, cNormal, 0.5 );
	Shape cKnob;
	cKnob.Arc( os::Point( vCx, vCy ), r - 0.5f, 0.0, 2.0 * M_PI );
	cKnob.CloseShape();
	FillStyleSolid cFaceFill( cFace );
	cGraphics.SetFillStyle( cFaceFill );
	cGraphics.FillShape( cKnob );

	Colour cBorder;
	if( !bDisabled && ( nState & ( STATE_HOVER | STATE_ACTIVE | STATE_FOCUSED ) ) )
	{
		Colour cOn;
		GetAccentColours( nState, cBorder, cOn );
	}
	else
		GetLineColour( cBorder, bDisabled ? 0.45 : 0.9 );
	PenStyle cPen( cBorder, ( nState & ( STATE_ACTIVE | STATE_FOCUSED ) ) && !bDisabled ? 2.0 : 1.0 );
	cGraphics.SetPen( cPen );
	cGraphics.DrawShape( cKnob );

	// Pressed: an accent dot in the middle
	if( ( nState & STATE_ACTIVE ) && !bDisabled )
	{
		Colour cAccent, cOn;
		GetAccentColours( nState, cAccent, cOn );
		Shape cDot;
		cDot.Arc( os::Point( vCx, vCy ), r * 0.35f, 0.0, 2.0 * M_PI );
		cDot.CloseShape();
		FillStyleSolid cDotFill( cAccent );
		cGraphics.SetFillStyle( cDotFill );
		cGraphics.FillShape( cDot );
	}
}

void DefaultControlLook::DrawSliderTicks( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, int nCount, os::orientation eOrientation, uint32 nState )
{
	// nCount short marks spread evenly along cRect
	if( nCount < 2 )
		return;
	Colour cTick;
	GetLineColour( cTick, ( nState & STATE_DISABLED ) ? 0.4 : 0.8 );
	FillStyleSolid cFill( cTick );
	cGraphics.SetFillStyle( cFill );
	for( int i = 0; i < nCount; ++i )
	{
		const float t = float( i ) / float( nCount - 1 );
		if( eOrientation == os::VERTICAL )
		{
			const float y = floor( cRect.top + t * cRect.Height() );
			cGraphics.FillRectangle( os::Rect( cRect.left, y, cRect.right, y ) );
		}
		else
		{
			const float x = floor( cRect.left + t * cRect.Width() );
			cGraphics.FillRectangle( os::Rect( x, cRect.top, x, cRect.bottom ) );
		}
	}
}

os::Point DefaultControlLook::GetSliderKnobSize( os::View* pcView, os::orientation eOrientation )
{
	return( os::Point( 18.0f, 18.0f ) );
}

void DefaultControlLook::DrawProgressBar( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, float vProgress, os::orientation eOrientation, uint32 nState )
{
	// A rounded trough with the done part in the accent colour
	DrawProgressTrough( cGraphics, pcView, cRect, nState );
	if( vProgress <= 0.0f )
		return;
	if( vProgress > 1.0f )
		vProgress = 1.0f;

	os::Rect cBox = cRect;
	cBox.right += 1.0f;
	cBox.bottom += 1.0f;
	const float vThick = eOrientation == os::VERTICAL ? cBox.Width() : cBox.Height();
	os::Rect cDone = cBox;
	if( eOrientation == os::VERTICAL )
		cDone.top = cBox.bottom - std::max( vThick, cBox.Height() * vProgress );
	else
		cDone.right = cBox.left + std::max( vThick, cBox.Width() * vProgress );
	FillProgress( cGraphics, cBox, cDone, nState );
}

void DefaultControlLook::DrawTextField( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	const bool bDisabled = ( nState & STATE_DISABLED ) != 0;
	const bool bFocused = ( nState & STATE_FOCUSED ) != 0 && !bDisabled;
	// A focused field in a window without the focus keeps a faded ring
	const bool bInactive = ( nState & STATE_INACTIVE_WINDOW ) != 0;
	const bool bDark = IsDarkMode();

	// The ring: an error, else a warning, else the focus (COL_FOCUS, the
	// colour DrawFocusRing() uses)
	Colour cRing;
	bool bValidation = false;
	if( nState & STATE_ERROR )
	{
		// The theme's "error", else a red that reads on light and dark
		bValidation = true;
		if( !GetThemeControlColour( "error", cRing ) )
		{
			if( bDark )
				cRing = Colour( 1.0, 0.384, 0.333 );		// #ff6255
			else
				cRing = Colour( 0.8, 0.153, 0.110 );		// #cc271c
		}
	}
	else if( nState & STATE_WARNING )
	{
		// The theme's "warning", else an amber
		bValidation = true;
		if( !GetThemeControlColour( "warning", cRing ) )
		{
			if( bDark )
				cRing = Colour( 0.976, 0.659, 0.145 );		// #f9a825
			else
				cRing = Colour( 0.851, 0.522, 0.0 );		// #d98500
		}
	}
	else if( bFocused )
		cRing = Colour( Colour::COL_FOCUS );
	const bool bRing = bValidation || bFocused;
	// Full strength, or faded (disabled, or only focused in an inactive window)
	const bool bStrongRing = bRing && !bDisabled && ( bValidation || !bInactive );

	Colour cNormal( Colour::COL_NORMAL );

	if( nState & STATE_NO_FRAME )
	{
		// No frame and no background, so it sits on whatever is behind it.
		// The caret shows the focus; a validation state is a 2px line
		// along the bottom (GetTextFieldContentRect() leaves room for it)
		if( !bValidation )
			return;
		if( bDisabled )
			Blend( cRing, cRing, cNormal, 0.5 );
		FillStyleSolid cLineFill( cRing );
		cGraphics.SetFillStyle( cLineFill );
		cGraphics.FillRectangle( os::Rect( cRect.left, cRect.bottom - 1.0f, cRect.right, cRect.bottom ) );
		return;
	}

	const int nRadius = GetCornerRadius( pcView );

	// Stroke 1px lines on pixel centres, so they're crisp at 1x
	os::Rect cBox = cRect;
	cBox.Resize( 0.5f, 0.5f, -0.5f, -0.5f );
	Shape cOuter;
	cOuter.RoundRectangle( cBox, nRadius );

	// The background: the text background, part way to the window's
	// colour when disabled
	Colour cBackground( Colour::COL_TEXT_BACKGROUND );
	if( bDisabled )
		Blend( cBackground, cBackground, cNormal, 0.6 );
	FillStyleSolid cFill( cBackground );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillShape( cOuter );

	// The border: as the separator, towards the shine colour on a dark
	// theme and the shadow colour on a light one; the ring's colour when
	// there is a ring; a little stronger on hover
	Colour cTarget;
	if( bDark )
		cTarget = Colour( Colour::COL_SHINE );
	else
		cTarget = Colour( Colour::COL_SHADOW );
	Colour cBorder;
	Blend( cBorder, cNormal, cTarget, bDisabled ? 0.45 : 0.9 );
	if( bStrongRing )
		cBorder = cRing;
	else if( bRing )
		Blend( cBorder, cBorder, cRing, 0.5 );
	else if( ( nState & STATE_HOVER ) && !bDisabled )
	{
		Colour cText( Colour::COL_TEXT );
		Blend( cBorder, cBorder, cText, 0.25 );
	}
	PenStyle cBorderPen( cBorder, 1.0 );
	cGraphics.SetPen( cBorderPen );
	cGraphics.DrawShape( cOuter );

	// The ring's inner half: a softer line just inside the border, so the
	// ring reads as 2px without the field taking more room than a button
	// of the same size (GetTextFieldInsets() counts both lines)
	if( bStrongRing )
	{
		os::Rect cInnerBox = cBox;
		cInnerBox.Resize( 1.0f, 1.0f, -1.0f, -1.0f );
		if( cInnerBox.IsValid() )
		{
			Colour cInner;
			cInner = cRing;
			cInner.m_nAlpha = bFocused ? 0.55 : 0.3;

			Shape cInnerShape;
			cInnerShape.RoundRectangle( cInnerBox, nRadius > 1 ? nRadius - 1 : 1 );
			PenStyle cInnerPen( cInner, 1.0 );
			cGraphics.SetPen( cInnerPen );
			cGraphics.DrawShape( cInnerShape );
		}
	}
}

os::Rect DefaultControlLook::GetTextFieldInsets( os::View* pcView )
{
	return( os::Rect( 2.0f, 2.0f, 2.0f, 2.0f ) );
}

void DefaultControlLook::DrawSpinnerButton( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, ArrowDirection eDirection, uint32 nState )
{
	// A wash on hover and pressed, and the arrow
	if( !( nState & STATE_DISABLED ) && ( nState & ( STATE_HOVER | STATE_ACTIVE ) ) )
	{
		Colour cNormal( Colour::COL_NORMAL );
		Colour cText( Colour::COL_TEXT );
		Colour cWash;
		Blend( cWash, cNormal, cText, ( nState & STATE_ACTIVE ) ? 0.16 : 0.08 );
		Shape cShape;
		os::Rect cBox = cRect;
		cBox.right += 1.0f;
		cBox.bottom += 1.0f;
		cShape.RoundRectangle( cBox, 3.0 );
		FillStyleSolid cFill( cWash );
		cGraphics.SetFillStyle( cFill );
		cGraphics.FillShape( cShape );
	}
	DrawArrow( cGraphics, pcView, cRect, eDirection, nState & STATE_DISABLED );
}

void DefaultControlLook::DrawDropdownButton( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// The arrow part of a dropdown: a divider at its left, a wash on hover
	// and while open (STATE_ACTIVE), and a down arrow
	const bool bDisabled = ( nState & STATE_DISABLED ) != 0;
	if( !bDisabled && ( nState & ( STATE_HOVER | STATE_ACTIVE ) ) )
	{
		Colour cNormal( Colour::COL_TEXT_BACKGROUND );
		Colour cText( Colour::COL_TEXT );
		Colour cWash;
		Blend( cWash, cNormal, cText, ( nState & STATE_ACTIVE ) ? 0.12 : 0.06 );
		os::Rect cBox = cRect;
		cBox.Resize( 1.0f, 2.0f, -1.0f, -2.0f );
		cBox.right += 1.0f;
		cBox.bottom += 1.0f;
		if( cBox.IsValid() )
		{
			Shape cShape;
			cShape.RoundRectangle( cBox, 3.0 );
			FillStyleSolid cFill( cWash );
			cGraphics.SetFillStyle( cFill );
			cGraphics.FillShape( cShape );
		}
	}
	DrawArrow( cGraphics, pcView, cRect, ARROW_DOWN, nState & STATE_DISABLED );
}

void DefaultControlLook::DrawTabBar( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// The strip the tabs sit in: the window's colour, a step towards the
	// text, as a segmented control's trough
	Colour cNormal( Colour::COL_NORMAL );
	Colour cText( Colour::COL_TEXT );
	Colour cTrough;
	Blend( cTrough, cNormal, cText, 0.06 );
	os::Rect cBox = cRect;
	cBox.right += 1.0f;
	cBox.bottom += 1.0f;
	if( !cBox.IsValid() )
		return;
	Shape cShape;
	cShape.RoundRectangle( cBox, GetCornerRadius( pcView ) + 3 );
	FillStyleSolid cFill( cTrough );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillShape( cShape );
}

void DefaultControlLook::DrawTab( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nPosition, uint32 nState )
{
	// A segment in the strip: the current tab (STATE_SELECTED) is a raised
	// card with a soft shadow and an accent bar under its text; the others
	// show only a wash on hover.  A hairline between two unselected tabs
	const bool bSelected = ( nState & STATE_SELECTED ) != 0;
	const bool bDisabled = ( nState & STATE_DISABLED ) != 0;
	os::Rect cBox = cRect;
	cBox.Resize( 2.0f, 2.0f, -2.0f, -2.0f );
	cBox.right += 1.0f;
	cBox.bottom += 1.0f;
	if( !cBox.IsValid() )
		return;
	const int nRadius = GetCornerRadius( pcView ) + 1;
	Colour cNormal( Colour::COL_NORMAL );
	Colour cText( Colour::COL_TEXT );

	if( bSelected )
	{
		Colour cShadow( 0.0, 0.0, 0.0, IsDarkMode() ? 0.35 : 0.12 );
		os::Rect cDrop = cBox;
		cDrop.top += 1.0f;
		cDrop.bottom += 1.0f;
		Shape cDropShape;
		cDropShape.RoundRectangle( cDrop, nRadius );
		FillStyleSolid cDropFill( cShadow );
		cGraphics.SetFillStyle( cDropFill );
		cGraphics.FillShape( cDropShape );

		Colour cCard;
		if( IsDarkMode() )
			Shade( cCard, cNormal, 1.45 );
		else
			cCard = Colour( Colour::COL_TEXT_BACKGROUND );
		Shape cShape;
		cShape.RoundRectangle( cBox, nRadius );
		FillStyleSolid cFill( cCard );
		cGraphics.SetFillStyle( cFill );
		cGraphics.FillShape( cShape );

		Colour cAccent, cOn;
		GetAccentColours( nState, cAccent, cOn );
		const float vW = std::min( 18.0f, cBox.Width() / 3.0f );
		const float vCx = cBox.left + cBox.Width() / 2.0f;
		os::Rect cBar( vCx - vW / 2.0f, cBox.bottom - 3.0f, vCx + vW / 2.0f, cBox.bottom - 1.0f );
		Shape cBarShape;
		cBarShape.RoundRectangle( cBar, 1.0 );
		FillStyleSolid cBarFill( cAccent );
		cGraphics.SetFillStyle( cBarFill );
		cGraphics.FillShape( cBarShape );
		return;
	}
	if( !bDisabled && ( nState & ( STATE_HOVER | STATE_ACTIVE ) ) )
	{
		Colour cWash;
		Blend( cWash, cNormal, cText, ( nState & STATE_ACTIVE ) ? 0.16 : 0.11 );
		Shape cShape;
		cShape.RoundRectangle( cBox, nRadius );
		FillStyleSolid cFill( cWash );
		cGraphics.SetFillStyle( cFill );
		cGraphics.FillShape( cShape );
	}
	else if( !( nPosition & TAB_LAST ) )
	{
		Colour cLine;
		Blend( cLine, cNormal, cText, 0.2 );
		FillStyleSolid cFill( cLine );
		cGraphics.SetFillStyle( cFill );
		cGraphics.FillRectangle( os::Rect( cRect.right, cRect.top + 7.0f, cRect.right, cRect.bottom - 7.0f ) );
	}
}

void DefaultControlLook::DrawTabPage( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// The page under the tabs: as a group frame without a label
	DrawGroupFrame( cGraphics, pcView, cRect, os::Rect( 0.0f, 0.0f, -1.0f, -1.0f ), nState );
}

float DefaultControlLook::GetTabBarHeight( os::View* pcView )
{
	return( 32.0f );
}

void DefaultControlLook::DrawMenuBar( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// The window's colour with a hairline under it
	Colour cBackground( Colour::COL_MENU_BACKGROUND );
	FillStyleSolid cFill( cBackground );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillRectangle( cRect );
	Colour cLine;
	GetLineColour( cLine, 0.5 );
	FillStyleSolid cLineFill( cLine );
	cGraphics.SetFillStyle( cLineFill );
	cGraphics.FillRectangle( os::Rect( cRect.left, cRect.bottom, cRect.right, cRect.bottom ) );
}

void DefaultControlLook::DrawMenuBackground( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// A popup: the menu colour with a 1px border (the window is square, so
	// the corners stay square too)
	Colour cBackground( Colour::COL_MENU_BACKGROUND );
	if( IsDarkMode() )
		Shade( cBackground, cBackground, 1.12 );
	FillStyleSolid cFill( cBackground );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillRectangle( cRect );

	Colour cLine;
	GetLineColour( cLine, 0.8 );
	os::Rect cBox = cRect;
	cBox.Resize( 0.5f, 0.5f, -0.5f, -0.5f );	// The hairline on the last pixel row and column, inside the view
	Shape cShape;
	cShape.RoundRectangle( cBox, 0.0 );
	PenStyle cPen( cLine, 1.0 );
	cGraphics.SetPen( cPen );
	cGraphics.DrawShape( cShape );
}

void DefaultControlLook::DrawMenuItem( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// The highlighted item: an inset rounded fill in the accent colour,
	// as list rows have it.  An item in the menu bar (STATE_CHECKED: its
	// menu is open) uses a quiet wash instead, so the bar stays calm
	const bool bDisabled = ( nState & STATE_DISABLED ) != 0;
	if( !( nState & ( STATE_SELECTED | STATE_HOVER | STATE_CHECKED ) ) )
		return;
	os::Rect cBox = cRect;
	cBox.Resize( 4.0f, 1.0f, -4.0f, -1.0f );
	cBox.right += 1.0f;
	cBox.bottom += 1.0f;
	if( !cBox.IsValid() )
		return;

	Colour cFillColour;
	if( ( nState & STATE_SELECTED ) && !bDisabled )
	{
		Colour cOn;
		GetAccentColours( nState, cFillColour, cOn );
	}
	else
	{
		Colour cNormal( Colour::COL_MENU_BACKGROUND );
		Colour cText( Colour::COL_MENU_TEXT );
		Blend( cFillColour, cNormal, cText, ( nState & STATE_CHECKED ) ? 0.12 : 0.07 );
	}
	Shape cShape;
	cShape.RoundRectangle( cBox, GetCornerRadius( pcView ) );
	FillStyleSolid cFill( cFillColour );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillShape( cShape );
}

void DefaultControlLook::DrawMenuSeparator( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// A hairline across the middle, inset from the menu's edges
	Colour cLine;
	GetLineColour( cLine, 0.5 );
	FillStyleSolid cFill( cLine );
	cGraphics.SetFillStyle( cFill );
	const float y = floor( cRect.top + cRect.Height() / 2.0f );
	cGraphics.FillRectangle( os::Rect( cRect.left + 8.0f, y, cRect.right - 8.0f, y ) );
}

void DefaultControlLook::DrawListHeader( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// The window's colour, a step towards the text, with a line under it
	Colour cNormal( Colour::COL_NORMAL );
	Colour cText( Colour::COL_TEXT );
	Colour cBackground, cLine;
	Blend( cBackground, cNormal, cText, 0.035 );
	Blend( cLine, cNormal, cText, 0.18 );

	FillStyleSolid cFill( cBackground );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillRectangle( cRect );
	FillStyleSolid cLineFill( cLine );
	cGraphics.SetFillStyle( cLineFill );
	cGraphics.FillRectangle( os::Rect( cRect.left, cRect.bottom, cRect.right, cRect.bottom ) );
}

void DefaultControlLook::DrawListColumn( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// Hover and pressed are washes of the text colour over the header; the
	// sort column (STATE_SELECTED) shows only by its arrow and title.  A
	// short divider at the right edge, inset from the top and bottom
	Colour cNormal( Colour::COL_NORMAL );
	Colour cText( Colour::COL_TEXT );
	if( !( nState & STATE_DISABLED ) && ( nState & ( STATE_HOVER | STATE_ACTIVE ) ) )
	{
		Colour cWash;
		Blend( cWash, cNormal, cText, ( nState & STATE_ACTIVE ) ? 0.12 : 0.07 );
		FillStyleSolid cFill( cWash );
		cGraphics.SetFillStyle( cFill );
		cGraphics.FillRectangle( os::Rect( cRect.left, cRect.top, cRect.right, cRect.bottom - 1.0f ) );
	}
	Colour cDivider;
	Blend( cDivider, cNormal, cText, 0.18 );
	FillStyleSolid cDividerFill( cDivider );
	cGraphics.SetFillStyle( cDividerFill );
	cGraphics.FillRectangle( os::Rect( cRect.right, cRect.top + 5.0f, cRect.right, cRect.bottom - 5.0f ) );
}

void DefaultControlLook::DrawListRow( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, int nRow, uint32 nState )
{
	// A rounded highlight inset from the row's edges, so rows read as
	// items in a list rather than stripes across it.  The selection is
	// the selection colour (the quieter pair when the list doesn't have the
	// focus or its window isn't active); hover is a lighter wash of the
	// text colour.  Nothing is drawn for a plain row: the list's background
	// shows through
	const bool bSelected = ( nState & STATE_SELECTED ) != 0;
	const bool bHover = ( nState & STATE_HOVER ) != 0 && !( nState & STATE_DISABLED );
	if( !bSelected && !bHover )
		return;

	os::Rect cBox = cRect;
	cBox.Resize( 6.0f, 1.0f, -6.0f, -1.0f );
	if( !cBox.IsValid() )
		return;

	Colour cFillColour;
	if( bSelected )
	{
		Colour cText;
		uint32 nSelState = nState;
		if( !( nState & STATE_FOCUSED ) )
			nSelState |= STATE_INACTIVE_WINDOW;
		GetSelectionColours( pcView, nSelState, cFillColour, cText );
		// Pressed: a little deeper
		if( nState & STATE_ACTIVE )
			Shade( cFillColour, cFillColour, IsDarkMode() ? 1.15 : 0.92 );
	}
	else
	{
		Colour cNormal( Colour::COL_NORMAL );
		Colour cText( Colour::COL_TEXT );
		// Lighter than the quiet (unfocused) selection, so a hovered row
		// never looks selected
		Blend( cFillColour, cNormal, cText, ( nState & STATE_ACTIVE ) ? 0.12 : 0.04 );
	}

	Shape cShape;
	cShape.RoundRectangle( cBox, GetCornerRadius( pcView ) + 2 );
	FillStyleSolid cFill( cFillColour );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillShape( cShape );
}

void DefaultControlLook::DrawTreeExpander( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// A small triangle: right when closed, down when open (STATE_CHECKED),
	// as DrawArrow() draws it (the theme's arrow glyphs when it has them).
	// On a selected row the selection's text colour is used, so it reads
	if( nState & STATE_SELECTED )
	{
		Colour cBackground, cText;
		uint32 nSelState = nState;
		if( !( nState & STATE_FOCUSED ) )
			nSelState |= STATE_INACTIVE_WINDOW;
		GetSelectionColours( pcView, nSelState, cBackground, cText );
		// The same box DrawArrow() gives the glyph, so it keeps its size
		if( !DrawThemeGlyph( cGraphics, ( nState & STATE_CHECKED ) ? "arrow-down" : "arrow-right", cRect, cText ) )
			DrawArrow( cGraphics, pcView, cRect, ( nState & STATE_CHECKED ) ? ARROW_DOWN : ARROW_RIGHT, nState & STATE_DISABLED );
		return;
	}
	DrawArrow( cGraphics, pcView, cRect, ( nState & STATE_CHECKED ) ? ARROW_DOWN : ARROW_RIGHT, nState & STATE_DISABLED );
}

void DefaultControlLook::DrawGroupFrame( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, const os::Rect& cLabelRect, uint32 nState )
{
	// A soft rounded panel: a faint fill and a hairline border, with a gap
	// in the top edge for the label (cLabelRect; empty for none)
	Colour cNormal( Colour::COL_NORMAL );
	Colour cText( Colour::COL_TEXT );
	Colour cPanel, cLine;
	Blend( cPanel, cNormal, cText, 0.025 );
	GetLineColour( cLine, ( nState & STATE_DISABLED ) ? 0.35 : 0.6 );

	os::Rect cBox = cRect;
	cBox.Resize( 0.5f, 0.5f, -0.5f, -0.5f );	// The hairline on the last pixel row and column, inside the view
	if( cLabelRect.IsValid() && cLabelRect.Width() > 0.0f )
		cBox.top = floor( cLabelRect.top + cLabelRect.Height() / 2.0f ) + 0.5f;
	if( !cBox.IsValid() )
		return;
	const int nRadius = GetCornerRadius( pcView ) + 2;

	Shape cShape;
	cShape.RoundRectangle( cBox, nRadius );
	FillStyleSolid cFill( cPanel );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillShape( cShape );

	cGraphics.PushState();
	if( cLabelRect.IsValid() && cLabelRect.Width() > 0.0f )
	{
		// Clip the label's gap (plus 4px each side) out of the border
		Shape cClip;
		os::Rect cGap = cLabelRect;
		cGap.Resize( -4.0f, -2.0f, 4.0f, 2.0f );
		cClip.MoveTo( os::Point( cRect.left - 1.0f, cRect.top - 1.0f ) );
		cClip.LineTo( os::Point( cGap.left, cRect.top - 1.0f ) );
		cClip.LineTo( os::Point( cGap.left, cGap.bottom + 1.0f ) );
		cClip.LineTo( os::Point( cGap.right + 1.0f, cGap.bottom + 1.0f ) );
		cClip.LineTo( os::Point( cGap.right + 1.0f, cRect.top - 1.0f ) );
		cClip.LineTo( os::Point( cRect.right + 2.0f, cRect.top - 1.0f ) );
		cClip.LineTo( os::Point( cRect.right + 2.0f, cRect.bottom + 2.0f ) );
		cClip.LineTo( os::Point( cRect.left - 1.0f, cRect.bottom + 2.0f ) );
		cClip.CloseShape();
		cGraphics.SetClip( cClip );
	}
	PenStyle cPen( cLine, 1.0 );
	cGraphics.SetPen( cPen );
	cGraphics.DrawShape( cShape );
	cGraphics.PopState();
}

void DefaultControlLook::DrawSeparator( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, os::orientation eOrientation, uint32 nState )
{
	const bool bDisabled = ( nState & STATE_DISABLED ) != 0;

	// One line through the middle, on a pixel centre (+0.5) so a 1px line
	// stays 1px, running to right+1 / bottom+1 because Rects include their
	// last pixel
	os::Point cP1;
	os::Point cP2;
	if( eOrientation == os::VERTICAL )
	{
		float x = floor( cRect.left + cRect.Width() / 2 ) + 0.5f;
		cP1 = os::Point( x, cRect.top );
		cP2 = os::Point( x, cRect.bottom + 1.0f );
	}
	else
	{
		float y = floor( cRect.top + cRect.Height() / 2 ) + 0.5f;
		cP1 = os::Point( cRect.left, y );
		cP2 = os::Point( cRect.right + 1.0f, y );
	}

	// Towards the shine colour on a dark theme, the shadow colour on a light one
	Colour cBackground( Colour::COL_NORMAL );
	Colour cTarget;
	if( IsDarkMode() )
		cTarget = Colour( Colour::COL_SHINE );
	else
		cTarget = Colour( Colour::COL_SHADOW );

	Colour cLine;
	Blend( cLine, cBackground, cTarget, bDisabled ? 0.25 : 0.6 );

	PenStyle cPen( cLine, 1.0 );
	cGraphics.SetPen( cPen );
	cGraphics.DrawLine( cP1, cP2 );
}

float DefaultControlLook::GetSeparatorThickness( os::View* pcView )
{
	return 3.0f;
}

void DefaultControlLook::DrawSplitter( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, os::orientation eOrientation, uint32 nState )
{
	// A hairline through the bar, and a short grip of three dots in the
	// middle; the accent colour while dragged, stronger on hover
	const bool bDisabled = ( nState & STATE_DISABLED ) != 0;
	Colour cLine;
	GetLineColour( cLine, 0.55 );
	Colour cGrip;
	if( !bDisabled && ( nState & STATE_ACTIVE ) )
	{
		Colour cOn;
		GetAccentColours( nState, cGrip, cOn );
		cLine = cGrip;
	}
	else
	{
		Colour cNormal( Colour::COL_NORMAL );
		Colour cText( Colour::COL_TEXT );
		Blend( cGrip, cNormal, cText, ( nState & STATE_HOVER ) && !bDisabled ? 0.6 : 0.35 );
	}

	const float vCx = cRect.left + ( cRect.Width() + 1.0f ) / 2.0f;
	const float vCy = cRect.top + ( cRect.Height() + 1.0f ) / 2.0f;
	FillStyleSolid cLineFill( cLine );
	cGraphics.SetFillStyle( cLineFill );
	if( eOrientation == os::VERTICAL )
	{
		// A vertical bar between side-by-side views
		const float x = floor( vCx - 0.5f );
		cGraphics.FillRectangle( os::Rect( x, cRect.top, x, cRect.bottom ) );
	}
	else
	{
		const float y = floor( vCy - 0.5f );
		cGraphics.FillRectangle( os::Rect( cRect.left, y, cRect.right, y ) );
	}

	FillStyleSolid cGripFill( cGrip );
	cGraphics.SetFillStyle( cGripFill );
	Colour cBehind( Colour::COL_NORMAL );
	for( int i = -1; i <= 1; ++i )
	{
		os::Point cDot = eOrientation == os::VERTICAL ? os::Point( vCx, vCy + i * 5.0f ) : os::Point( vCx + i * 5.0f, vCy );
		Shape cShape;
		cShape.Arc( cDot, 1.5, 0.0, 2.0 * M_PI );
		cShape.CloseShape();
		cGraphics.FillShape( cShape );
	}
}

void DefaultControlLook::DrawToolBar( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// The window's colour with a hairline under it
	DrawBackground( cGraphics, pcView, cRect, nState );
	Colour cLine;
	GetLineColour( cLine, 0.5 );
	FillStyleSolid cFill( cLine );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillRectangle( os::Rect( cRect.left, cRect.bottom, cRect.right, cRect.bottom ) );
}

void DefaultControlLook::DrawStatusBar( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// A step off the window's colour, with a hairline along the top
	Colour cNormal( Colour::COL_NORMAL );
	Colour cText( Colour::COL_TEXT );
	Colour cBar;
	Blend( cBar, cNormal, cText, 0.03 );
	FillStyleSolid cFill( cBar );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillRectangle( cRect );
	Colour cLine;
	GetLineColour( cLine, 0.5 );
	FillStyleSolid cLineFill( cLine );
	cGraphics.SetFillStyle( cLineFill );
	cGraphics.FillRectangle( os::Rect( cRect.left, cRect.top, cRect.right, cRect.top ) );
}

void DefaultControlLook::DrawStatusBarPanel( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// Panels are divided by a short hairline at their right edge
	Colour cLine;
	GetLineColour( cLine, 0.5 );
	FillStyleSolid cFill( cLine );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillRectangle( os::Rect( cRect.right, cRect.top + 4.0f, cRect.right, cRect.bottom - 4.0f ) );
}

void DefaultControlLook::DrawToolTip( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// A small dark (light, on a dark theme) rounded card
	Colour cNormal( Colour::COL_NORMAL );
	Colour cText( Colour::COL_TEXT );
	Colour cCard;
	Blend( cCard, cNormal, cText, 0.08 );
	Colour cLine;
	GetLineColour( cLine, 0.8 );
	os::Rect cBox = cRect;
	cBox.Resize( 0.5f, 0.5f, -0.5f, -0.5f );	// The hairline on the last pixel row and column, inside the view
	Shape cShape;
	cShape.RoundRectangle( cBox, GetCornerRadius( pcView ) );
	FillStyleSolid cFill( cCard );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillShape( cShape );
	PenStyle cPen( cLine, 1.0 );
	cGraphics.SetPen( cPen );
	cGraphics.DrawShape( cShape );
}

bool DefaultControlLook::GetThemeControlColour( const char* pzName, Colour& cColour )
{
	os::AutoLocker cLock( &m->m_cLock );

	m->FetchTheme();
	std::map<std::string, os::Color32_s>::const_iterator i = m->m_cControlColours.find( pzName );
	if( i == m->m_cControlColours.end() )
		return( false );
	cColour = Colour( i->second.red / 255.0, i->second.green / 255.0, i->second.blue / 255.0, i->second.alpha / 255.0 );
	return( true );
}

os::Rect DefaultControlLook::GetTextFieldContentRect( os::View* pcView, const os::Rect& cFrame, uint32 nState )
{
	os::Rect cContent = cFrame;
	if( nState & STATE_NO_FRAME )
		cContent.Resize( 0.0f, 0.0f, 0.0f, -2.0f );		// the validation line
	else
	{
		// The frame (border and ring), then some air between it and the text
		const os::Rect cInsets = GetTextFieldInsets( pcView );
		cContent.Resize( cInsets.left + 4.0f, cInsets.top + 1.0f, -( cInsets.right + 4.0f ), -( cInsets.bottom + 1.0f ) );
	}
	return( cContent );
}

void DefaultControlLook::DrawCaret( Graphics& cGraphics, os::View* pcView, const os::Rect& cCaret, uint32 nState )
{
	if( nState & STATE_DISABLED )
		return;

	// The theme's caret colour, else the text colour; faded when the
	// window doesn't have the focus, to show where typing will go back to
	Colour cColour;
	if( !GetThemeControlColour( "caret", cColour ) )
		cColour = Colour( Colour::COL_TEXT );
	if( nState & STATE_INACTIVE_WINDOW )
	{
		Colour cBackground( Colour::COL_TEXT_BACKGROUND );
		Blend( cColour, cColour, cBackground, 0.55 );
	}

	// Whole pixels, so a 1px caret is one crisp column
	const float x = floor( cCaret.left );
	const float w = floor( GetCaretWidth( pcView ) + 0.5f );
	FillStyleSolid cFill( cColour );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillRectangle( os::Rect( x, cCaret.top, x + ( w < 1.0f ? 1.0f : w ) - 1.0f, cCaret.bottom ) );
}

float DefaultControlLook::GetCaretWidth( os::View* pcView )
{
	os::AutoLocker cLock( &m->m_cLock );

	m->FetchTheme();
	return( m->m_vCaretWidth > 0.0f ? m->m_vCaretWidth : 1.0f );
}

void DefaultControlLook::GetSelectionColours( os::View* pcView, uint32 nState, Colour& cBackground, Colour& cText )
{
	if( !( nState & STATE_INACTIVE_WINDOW ) )
	{
		cBackground = Colour( Colour::COL_SELECTION );
		cText = Colour( Colour::COL_SELECTION_TEXT );
		return;
	}

	// A window without the focus: the theme's quieter pair, else a grey
	// between the text background and the frame colour, with plain text
	if( !GetThemeControlColour( "selection_inactive", cBackground ) )
	{
		Colour cTextBackground( Colour::COL_TEXT_BACKGROUND );
		const bool bDark = IsDarkMode();
		Colour cTarget;
		if( bDark )
			cTarget = Colour( Colour::COL_SHINE );
		else
			cTarget = Colour( Colour::COL_SHADOW );
		Blend( cBackground, cTextBackground, cTarget, bDark ? 0.8 : 0.45 );
	}
	if( !GetThemeControlColour( "selection_inactive_text", cText ) )
		cText = Colour( Colour::COL_TEXT );
}

void DefaultControlLook::DrawFieldGlyph( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, FieldGlyph eGlyph, uint32 nState )
{
	// The text colour, part way to the field's background: quieter than
	// the text.  The clear glyph is a button: stronger on hover, full
	// strength while pressed
	Colour cText( Colour::COL_TEXT );
	Colour cBackground( Colour::COL_TEXT_BACKGROUND );
	double vFade;
	if( nState & STATE_DISABLED )
		vFade = 0.7;
	else if( eGlyph == FIELD_GLYPH_CLEAR && ( nState & STATE_ACTIVE ) )
		vFade = 0.0;
	else if( eGlyph == FIELD_GLYPH_CLEAR && ( nState & STATE_HOVER ) )
		vFade = 0.2;
	else
		vFade = 0.45;
	Colour cTint;
	Blend( cTint, cText, cBackground, vFade );

	// The theme's glyph: controls/search.svg, controls/clear.svg
	const char* pzName = ( eGlyph == FIELD_GLYPH_SEARCH ) ? "search" : "clear";
	if( DrawThemeGlyph( cGraphics, pzName, cRect, cTint ) )
		return;

	// None: drawn here, in a 16 x 16 box scaled to fit cRect, centred
	const float vSize = std::min( cRect.Width() + 1.0f, cRect.Height() + 1.0f );
	const float k = vSize / 16.0f;
	const float x0 = cRect.left + ( cRect.Width() + 1.0f - vSize ) / 2.0f;
	const float y0 = cRect.top + ( cRect.Height() + 1.0f - vSize ) / 2.0f;

	if( eGlyph == FIELD_GLYPH_SEARCH )
	{
		// A ring and a handle down to the right
		Shape cLens;
		cLens.Arc( os::Point( x0 + 7.0f * k, y0 + 7.0f * k ), 3.75 * k, 0.0, 2.0 * M_PI );
		cLens.MoveTo( os::Point( x0 + 9.8f * k, y0 + 9.8f * k ) );
		cLens.LineTo( os::Point( x0 + 13.0f * k, y0 + 13.0f * k ) );
		PenStyle cPen( cTint, 1.6 * k );
		cGraphics.SetPen( cPen );
		cGraphics.DrawShape( cLens );
	}
	else
	{
		// A filled disc with a cross cut out of it (drawn over in the
		// field's background)
		Shape cDisc;
		cDisc.Arc( os::Point( x0 + 8.0f * k, y0 + 8.0f * k ), 6.0 * k, 0.0, 2.0 * M_PI );
		FillStyleSolid cFill( cTint );
		cGraphics.SetFillStyle( cFill );
		cGraphics.FillShape( cDisc );

		Shape cCross;
		cCross.MoveTo( os::Point( x0 + 5.75f * k, y0 + 5.75f * k ) );
		cCross.LineTo( os::Point( x0 + 10.25f * k, y0 + 10.25f * k ) );
		cCross.MoveTo( os::Point( x0 + 10.25f * k, y0 + 5.75f * k ) );
		cCross.LineTo( os::Point( x0 + 5.75f * k, y0 + 10.25f * k ) );
		PenStyle cPen( cBackground, 1.5 * k );
		cGraphics.SetPen( cPen );
		cGraphics.DrawShape( cCross );
	}
}

void DefaultControlLook::DrawSectionHeader( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, const os::String& cTitle, uint32 nState )
{
	// Quiet text, low in its row so it sits with the items under it
	Colour cText( Colour::COL_TEXT );
	Colour cNormal( Colour::COL_NORMAL );
	Blend( cText, cText, cNormal, ( nState & STATE_DISABLED ) ? 0.7 : 0.45 );

	os::Rect cBox = cRect;
	// Indented as ItemDelegate indents a row's icon and text
	cBox.left += 12.0f;
	cBox.right -= 12.0f;
	cBox.bottom -= 3.0f;
	if( !cBox.IsValid() )
		return;

	TextLayout cLayout;
	cLayout.SetText( cTitle );
	cLayout.SetEllipsize( TEXTLAYOUT_ELLIPSIZE_END );
	cLayout.SetSingleParagraphMode( true );
	cLayout.SetAlignment( TEXTLAYOUT_ALIGN_LEFT );
	cLayout.SetVertAlignment( TEXTLAYOUT_ALIGN_BOTTOM );
	PenStyle cPen( cText );
	cGraphics.SetPen( cPen );
	cGraphics.DrawTextLayout( cBox, cLayout );
}

os::Point DefaultControlLook::GetKeyCapSize( os::View* pcView, const os::String& cKeys )
{
	// The text plus 7 points each side, never narrower than it is tall
	const os::Point cText = MeasureText( cKeys, false );
	const float vHeight = ceil( cText.y ) + 4.0f;
	const float vWidth = ceil( cText.x ) + 14.0f;
	return( os::Point( vWidth < vHeight ? vHeight : vWidth, vHeight ) );
}

void DefaultControlLook::DrawKeyCap( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, const os::String& cKeys, uint32 nState )
{
	// A soft rounded box a step away from what is behind it, with the keys
	// in quiet text.  On a selected row it is tinted from the selection's
	// text colour, so it reads on the selection
	Colour cBehind, cInk;
	if( nState & STATE_SELECTED )
	{
		uint32 nSelState = nState;
		if( !( nState & STATE_FOCUSED ) )
			nSelState |= STATE_INACTIVE_WINDOW;
		GetSelectionColours( pcView, nSelState, cBehind, cInk );
	}
	else
	{
		cBehind = Colour( Colour::COL_NORMAL );
		cInk = Colour( Colour::COL_TEXT );
	}

	os::Rect cBox = cRect;
	cBox.Resize( 0.5f, 0.5f, -0.5f, -0.5f );
	if( !cBox.IsValid() )
		return;
	Shape cShape;
	cShape.RoundRectangle( cBox, GetCornerRadius( pcView ) );

	Colour cFillColour, cBorder, cText;
	Blend( cFillColour, cBehind, cInk, 0.08 );
	Blend( cBorder, cBehind, cInk, 0.2 );
	Blend( cText, cInk, cBehind, ( nState & STATE_DISABLED ) ? 0.6 : 0.25 );

	FillStyleSolid cFill( cFillColour );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillShape( cShape );
	PenStyle cBorderPen( cBorder, 1.0 );
	cGraphics.SetPen( cBorderPen );
	cGraphics.DrawShape( cShape );

	TextLayout cLayout;
	cLayout.SetText( cKeys );
	cLayout.SetSingleParagraphMode( true );
	cLayout.SetAlignment( TEXTLAYOUT_ALIGN_CENTER );
	cLayout.SetVertAlignment( TEXTLAYOUT_ALIGN_MIDDLE );
	PenStyle cTextPen( cText );
	cGraphics.SetPen( cTextPen );
	cGraphics.DrawTextLayout( cRect, cLayout );
}

void DefaultControlLook::DrawGridTile( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// A soft card, so the grid reads as tiles even before anything is
	// selected; the selection fills it with the selection colour (the
	// quieter pair without the focus), hover and pressed deepen the card
	const bool bSelected = ( nState & STATE_SELECTED ) != 0;
	const bool bDisabled = ( nState & STATE_DISABLED ) != 0;
	Colour cFillColour;
	if( bSelected )
	{
		Colour cText;
		uint32 nSelState = nState;
		if( !( nState & STATE_FOCUSED ) )
			nSelState |= STATE_INACTIVE_WINDOW;
		GetSelectionColours( pcView, nSelState, cFillColour, cText );
		if( nState & STATE_ACTIVE )
			Shade( cFillColour, cFillColour, IsDarkMode() ? 1.15 : 0.92 );
	}
	else
	{
		Colour cNormal( Colour::COL_NORMAL );
		Colour cText( Colour::COL_TEXT );
		double vMix = 0.035;
		if( !bDisabled && ( nState & STATE_ACTIVE ) )
			vMix = 0.12;
		else if( !bDisabled && ( nState & STATE_HOVER ) )
			vMix = 0.07;
		Blend( cFillColour, cNormal, cText, vMix );
	}
	Shape cShape;
	cShape.RoundRectangle( cRect, GetCornerRadius( pcView ) + 4 );
	FillStyleSolid cFill( cFillColour );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillShape( cShape );
}

// ---------------------------------------------------------------------------
// Controls
// ---------------------------------------------------------------------------

void DefaultControlLook::GetAccentColours( uint32 nState, Colour& cAccent, Colour& cOnAccent )
{
	cAccent = Colour( Colour::COL_SELECTION );
	cOnAccent = Colour( Colour::COL_SELECTION_TEXT );
	if( nState & STATE_DISABLED )
	{
		Colour cNormal( Colour::COL_NORMAL );
		Blend( cAccent, cAccent, cNormal, 0.55 );
		Blend( cOnAccent, cOnAccent, cNormal, 0.3 );
	}
}

void DefaultControlLook::GetErrorColour( Colour& cColour )
{
	if( GetThemeControlColour( "error", cColour ) )
		return;
	if( IsDarkMode() )
		cColour = Colour( 0.898, 0.282, 0.235 );		// #e5483c
	else
		cColour = Colour( 0.8, 0.153, 0.110 );			// #cc271c
}

void DefaultControlLook::GetLineColour( Colour& cColour, double vMix )
{
	Colour cBackground( Colour::COL_NORMAL );
	Colour cTarget;
	if( IsDarkMode() )
		cTarget = Colour( Colour::COL_SHINE );
	else
		cTarget = Colour( Colour::COL_SHADOW );
	Blend( cColour, cBackground, cTarget, vMix );
}

void DefaultControlLook::DrawIndicatorBox( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState, bool bRound )
{
	// The box of a check box (rounded square) or radio button (circle),
	// centred in cRect: the text background with a border when off, the
	// accent colour when on; a stronger border on hover, a deeper fill
	// while pressed
	const bool bDisabled = ( nState & STATE_DISABLED ) != 0;
	const bool bHover = ( nState & STATE_HOVER ) != 0 && !bDisabled;
	const bool bOn = ( nState & ( STATE_CHECKED | STATE_PARTIAL ) ) != 0;

	const float s = floor( std::min( cRect.Width(), cRect.Height() ) + 1.0f );
	const float x = floor( cRect.left + ( cRect.Width() + 1.0f - s ) / 2.0f );
	const float y = floor( cRect.top + ( cRect.Height() + 1.0f - s ) / 2.0f );
	os::Rect cBox( x + 0.5f, y + 0.5f, x + s - 0.5f, y + s - 0.5f );
	if( !cBox.IsValid() )
		return;

	Shape cShape;
	if( bRound )
	{
		cShape.Arc( os::Point( x + s / 2.0f, y + s / 2.0f ), s / 2.0f - 0.5f, 0.0, 2.0 * M_PI );
		cShape.CloseShape();
	}
	else
		cShape.RoundRectangle( cBox, 3.0 );

	Colour cFillColour, cBorder;
	if( bOn )
	{
		Colour cOn;
		GetAccentColours( nState, cFillColour, cOn );
		if( !bDisabled && ( nState & STATE_ACTIVE ) )
			Shade( cFillColour, cFillColour, 0.85 );
		else if( bHover )
			Shade( cFillColour, cFillColour, 1.1 );
		Shade( cBorder, cFillColour, 0.85 );
	}
	else
	{
		Colour cNormal( Colour::COL_NORMAL );
		cFillColour = Colour( Colour::COL_TEXT_BACKGROUND );
		if( bDisabled )
			Blend( cFillColour, cFillColour, cNormal, 0.6 );
		else if( nState & STATE_ACTIVE )
		{
			Colour cText( Colour::COL_TEXT );
			Blend( cFillColour, cFillColour, cText, 0.1 );
		}
		if( bHover )
		{
			Colour cOn;
			GetAccentColours( nState, cBorder, cOn );
		}
		else
			GetLineColour( cBorder, bDisabled ? 0.45 : 1.0 );
	}
	FillStyleSolid cFill( cFillColour );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillShape( cShape );
	PenStyle cPen( cBorder, 1.0 );
	cGraphics.SetPen( cPen );
	cGraphics.DrawShape( cShape );
}

void DefaultControlLook::DrawProgressTrough( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	os::Rect cBox = cRect;
	cBox.right += 1.0f;
	cBox.bottom += 1.0f;
	if( !cBox.IsValid() )
		return;
	const float vThick = std::min( cBox.Width(), cBox.Height() );
	Colour cNormal( Colour::COL_NORMAL );
	Colour cText( Colour::COL_TEXT );
	Colour cTrough;
	Blend( cTrough, cNormal, cText, ( nState & STATE_DISABLED ) ? 0.07 : 0.13 );
	Shape cShape;
	cShape.RoundRectangle( cBox, std::min( vThick / 2.0f, 6.0f ) );
	FillStyleSolid cFill( cTrough );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillShape( cShape );
}

void DefaultControlLook::FillProgress( Graphics& cGraphics, const os::Rect& cTrough, const os::Rect& cDone, uint32 nState )
{
	// The done part, clipped to the trough so its ends stay rounded: the
	// accent colour with a soft sheen
	const float vThick = std::min( cTrough.Width(), cTrough.Height() );
	const float vRadius = std::min( vThick / 2.0f, 6.0f );
	Shape cClip;
	cClip.RoundRectangle( cTrough, vRadius );
	cGraphics.PushState();
	cGraphics.SetClip( cClip );

	Colour cAccent, cOn;
	GetAccentColours( nState, cAccent, cOn );
	Colour cTop;
	Shade( cTop, cAccent, 1.15 );
	FillStyleLinear cFill( os::Point( 0.0f, cDone.top ), os::Point( 0.0f, cDone.bottom ) );
	cFill.AddColourStop( 0.0, cTop );
	cFill.AddColourStop( 1.0, cAccent );
	Shape cShape;
	cShape.RoundRectangle( cDone, vRadius );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillShape( cShape );
	cGraphics.PopState();
}

void DefaultControlLook::DrawProgressBarBusy( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, float vPhase, os::orientation eOrientation, uint32 nState )
{
	// A band a third of the trough long that slides from before the start
	// to past the end, clipped to the trough
	DrawProgressTrough( cGraphics, pcView, cRect, nState );
	os::Rect cBox = cRect;
	cBox.right += 1.0f;
	cBox.bottom += 1.0f;
	if( !cBox.IsValid() )
		return;
	vPhase = vPhase - floor( vPhase );
	os::Rect cBand = cBox;
	if( eOrientation == os::VERTICAL )
	{
		const float vLen = cBox.Height() / 3.0f;
		cBand.bottom = cBox.bottom - ( cBox.Height() + vLen ) * vPhase + vLen;
		cBand.top = cBand.bottom - vLen;
	}
	else
	{
		const float vLen = cBox.Width() / 3.0f;
		cBand.left = cBox.left - vLen + ( cBox.Width() + vLen ) * vPhase;
		cBand.right = cBand.left + vLen;
	}
	FillProgress( cGraphics, cBox, cBand, nState );
}

os::Rect DefaultControlLook::GetMenuItemPadding( os::View* pcView )
{
	return( os::Rect( 12.0f, 4.0f, 12.0f, 4.0f ) );
}

void DefaultControlLook::DrawAlertIcon( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, AlertIcon eIcon, uint32 nState )
{
	// The theme's glyph (controls/alert-<kind>.svg) in the icon's colour,
	// else a filled circle (a rounded triangle for a warning) with a white
	// mark: i, !, x, ? or the Pyro flame for a tip
	static const char* const apzNames[] = { "alert-info", "alert-warning", "alert-error", "alert-question", "alert-tip" };
	Colour cColour;
	switch( eIcon )
	{
		case ALERT_ICON_WARNING:
			if( !GetThemeControlColour( "warning", cColour ) )
				cColour = Colour( 0.957, 0.627, 0.059 );	// #f4a00f
			break;
		case ALERT_ICON_ERROR:
			GetErrorColour( cColour );
			break;
		case ALERT_ICON_TIP:
		{
			Colour cOn;
			GetAccentColours( nState & STATE_DISABLED, cColour, cOn );
			break;
		}
		case ALERT_ICON_QUESTION:
			cColour = Colour( 0.4, 0.42, 0.85 );			// an indigo
			break;
		case ALERT_ICON_INFO:
		default:
			cColour = Colour( 0.2, 0.52, 0.86 );			// a blue
			break;
	}
	if( DrawThemeGlyph( cGraphics, apzNames[eIcon], cRect, cColour ) )
		return;

	const float s = floor( std::min( cRect.Width(), cRect.Height() ) + 1.0f );
	const float x = cRect.left + ( cRect.Width() + 1.0f - s ) / 2.0f;
	const float y = cRect.top + ( cRect.Height() + 1.0f - s ) / 2.0f;
	const float vCx = x + s / 2.0f;
	const float vCy = y + s / 2.0f;

	Shape cBadge;
	if( eIcon == ALERT_ICON_WARNING )
	{
		// A triangle with rounded joins
		cBadge.MoveTo( os::Point( vCx, y + s * 0.08f ) );
		cBadge.LineTo( os::Point( x + s * 0.96f, y + s * 0.9f ) );
		cBadge.LineTo( os::Point( x + s * 0.04f, y + s * 0.9f ) );
		cBadge.CloseShape();
		PenStyle cRound( cColour, s * 0.08 );
		cRound.SetLineJoin( LINE_JOIN_ROUND );
		cGraphics.SetPen( cRound );
		cGraphics.DrawShape( cBadge );
	}
	else
	{
		cBadge.Arc( os::Point( vCx, vCy ), s / 2.0f, 0.0, 2.0 * M_PI );
		cBadge.CloseShape();
	}
	FillStyleSolid cFill( cColour );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillShape( cBadge );

	Colour cWhite( 1.0, 1.0, 1.0 );
	const double w = std::max( 2.0, s * 0.1 );
	PenStyle cMarkPen( cWhite, w );
	cMarkPen.SetLineCap( LINE_CAP_ROUND );
	cMarkPen.SetLineJoin( LINE_JOIN_ROUND );
	cGraphics.SetPen( cMarkPen );
	FillStyleSolid cWhiteFill( cWhite );
	cGraphics.SetFillStyle( cWhiteFill );

	Shape cMark;
	Shape cDot;
	switch( eIcon )
	{
		case ALERT_ICON_INFO:
			cDot.Arc( os::Point( vCx, y + s * 0.3f ), w * 0.7, 0.0, 2.0 * M_PI );
			cMark.MoveTo( os::Point( vCx, y + s * 0.45f ) );
			cMark.LineTo( os::Point( vCx, y + s * 0.74f ) );
			break;
		case ALERT_ICON_WARNING:
			cMark.MoveTo( os::Point( vCx, y + s * 0.38f ) );
			cMark.LineTo( os::Point( vCx, y + s * 0.6f ) );
			cDot.Arc( os::Point( vCx, y + s * 0.75f ), w * 0.65, 0.0, 2.0 * M_PI );
			break;
		case ALERT_ICON_ERROR:
			cMark.MoveTo( os::Point( x + s * 0.34f, y + s * 0.34f ) );
			cMark.LineTo( os::Point( x + s * 0.66f, y + s * 0.66f ) );
			cMark.MoveTo( os::Point( x + s * 0.66f, y + s * 0.34f ) );
			cMark.LineTo( os::Point( x + s * 0.34f, y + s * 0.66f ) );
			break;
		case ALERT_ICON_QUESTION:
			cMark.Arc( os::Point( vCx, y + s * 0.38f ), s * 0.12, M_PI, 2.4 * M_PI );
			cMark.LineTo( os::Point( vCx, y + s * 0.6f ) );
			cDot.Arc( os::Point( vCx, y + s * 0.75f ), w * 0.65, 0.0, 2.0 * M_PI );
			break;
		case ALERT_ICON_TIP:
		default:
		{
			// A flame: a teardrop with a smaller one inside
			Shape cFlame;
			cFlame.MoveTo( os::Point( vCx, y + s * 0.2f ) );
			cFlame.LineTo( os::Point( x + s * 0.68f, y + s * 0.5f ) );
			cFlame.Arc( os::Point( vCx, y + s * 0.6f ), s * 0.18, -0.33 * M_PI, 1.33 * M_PI );
			cFlame.CloseShape();
			cGraphics.FillShape( cFlame );
			Shape cCore;
			cCore.Arc( os::Point( vCx, y + s * 0.66f ), s * 0.07, 0.0, 2.0 * M_PI );
			cCore.CloseShape();
			FillStyleSolid cCoreFill( cColour );
			cGraphics.SetFillStyle( cCoreFill );
			cGraphics.FillShape( cCore );
			return;
		}
	}
	cGraphics.DrawShape( cMark );
	cDot.CloseShape();
	cGraphics.FillShape( cDot );
}

void DefaultControlLook::DrawCalendarDay( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// A circle (a pill when the cell is wide): the accent colour for the
	// chosen day, a ring in the accent colour for today, a wash on hover
	const bool bSelected = ( nState & STATE_SELECTED ) != 0;
	const bool bToday = ( nState & STATE_CHECKED ) != 0;
	const bool bHover = ( nState & STATE_HOVER ) != 0;
	if( !bSelected && !bToday && !bHover )
		return;
	// At most CALENDAR_DAY_MAX across, so a tall cell doesn't make a heavy circle
	const float CALENDAR_DAY_MAX = 28.0f;
	const float s = std::min( std::min( cRect.Width(), cRect.Height() ) + 1.0f - 4.0f, CALENDAR_DAY_MAX );
	if( s < 4.0f )
		return;
	const float vCx = cRect.left + ( cRect.Width() + 1.0f ) / 2.0f;
	const float vCy = cRect.top + ( cRect.Height() + 1.0f ) / 2.0f;
	Shape cShape;
	cShape.Arc( os::Point( vCx, vCy ), s / 2.0f, 0.0, 2.0 * M_PI );
	cShape.CloseShape();

	Colour cAccent, cOn;
	GetAccentColours( nState & STATE_DISABLED, cAccent, cOn );
	if( bSelected )
	{
		if( nState & STATE_ACTIVE )
			Shade( cAccent, cAccent, 0.88 );
		FillStyleSolid cFill( cAccent );
		cGraphics.SetFillStyle( cFill );
		cGraphics.FillShape( cShape );
		return;
	}
	if( bHover )
	{
		Colour cNormal( Colour::COL_TEXT_BACKGROUND );
		Colour cText( Colour::COL_TEXT );
		Colour cWash;
		Blend( cWash, cNormal, cText, ( nState & STATE_ACTIVE ) ? 0.14 : 0.07 );
		FillStyleSolid cFill( cWash );
		cGraphics.SetFillStyle( cFill );
		cGraphics.FillShape( cShape );
	}
	if( bToday )
	{
		Shape cRing;
		cRing.Arc( os::Point( vCx, vCy ), s / 2.0f - 0.75f, 0.0, 2.0 * M_PI );
		cRing.CloseShape();
		PenStyle cPen( cAccent, 1.5 );
		cGraphics.SetPen( cPen );
		cGraphics.DrawShape( cRing );
	}
}

float DefaultControlLook::GetSplitterThickness( os::View* pcView )
{
	return( 6.0f );
}
