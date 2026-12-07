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
	// TODO: not drawn yet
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
