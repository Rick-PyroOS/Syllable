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
#include <gui/vectorimage.h>
#include <graphics/colour.h>
#include <graphics/fillstyle.h>
#include <graphics/penstyle.h>
#include <graphics/shape.h>
#include <graphics/svgimage.h>
#include <graphics/gfont.h>
#include <graphics/textlayout.h>
#include <graphics/textmetrics.h>
#include <gui/view.h>
#include <gui/statefader.h>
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
	// A style class: its colours by "role" or "role_state", and its radius
	struct ClassStyle
	{
		ClassStyle() : vRadius( os::RADIUS_THEME ) {}
		std::map<std::string, os::Color32_s> cColours;
		float vRadius;
	};

	Private() : m_cLock( "default_control_look_lock" ), m_bHaveMode( false ), m_bDark( false ), m_vCaretWidth( 0.0f ),
		m_vCornerRadius( os::RADIUS_THEME )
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

	// Reads the "controls" and "classes" of the theme's mode (the
	// appserver's mode rules: a mode the theme doesn't have falls back to
	// "light"), e.g.  "controls": { "warning": "#f9a825", "caret_width": 2 },
	// then the same from the application's style file, if it loaded one,
	// over them.  The caller holds m_cLock
	void LoadControls()
	{
		m_cControlColours.clear();
		m_cControlValues.clear();
		m_cThemeClasses.clear();
		m_cAppClasses.clear();
		m_vCaretWidth = 0.0f;
		m_vCornerRadius = os::RADIUS_THEME;

		// A theme name is a file name in THEMES_DIR, never a path
		if( m_cTheme != "" && strchr( m_cTheme.c_str(), '/' ) == NULL )
		{
			os::JSON cTheme;
			if( cTheme.Load( os::String( "/system/config/themes/" ) + m_cTheme + ".json" ) == 0 && !cTheme.HasError() )
				ReadMode( cTheme, m_cThemeClasses );
		}
		if( m_cAppStyle != "" )
		{
			os::JSON cStyle;
			if( cStyle.Load( m_cAppStyle ) == 0 && !cStyle.HasError() )
			{
				// A style file's top-level "controls" and "classes" are
				// for every mode; its "modes" (as a theme's) over them
				if( cStyle.HasValue( "controls" ) )
					ReadControls( cStyle.GetObject( "controls" ) );
				if( cStyle.HasValue( "classes" ) )
					ReadClasses( cStyle.GetObject( "classes" ), m_cAppClasses );
				ReadMode( cStyle, m_cAppClasses );
			}
		}
	}

	// The "controls" and "classes" of cDoc's "modes" object for the mode
	void ReadMode( const os::JSON& cDoc, std::map<std::string, ClassStyle>& cClasses )
	{
		if( !cDoc.HasValue( "modes" ) )
			return;
		os::JSON cModes = cDoc.GetObject( "modes" );
		os::String cMode = m_cMode;
		if( !cModes.HasValue( cMode.c_str() ) )
			cMode = "light";
		if( !cModes.HasValue( cMode.c_str() ) )
			return;
		os::JSON cColours = cModes.GetObject( cMode.c_str() );
		if( cColours.HasValue( "controls" ) )
			ReadControls( cColours.GetObject( "controls" ) );
		if( cColours.HasValue( "classes" ) )
			ReadClasses( cColours.GetObject( "classes" ), cClasses );
	}

	// A radius in a theme: a number of points (0 to 32), or "pill"
	static bool ReadRadius( const os::JSON& cObject, const char* pzName, float* pvRadius )
	{
		if( cObject.GetType( pzName ) == os::JSON::JSON_STRING )
		{
			if( cObject.GetString( pzName ) != "pill" )
				return( false );
			*pvRadius = os::RADIUS_PILL;
			return( true );
		}
		const float v = cObject.GetFloat( pzName, -1.0f );
		if( v < 0.0f || v > 32.0f )
			return( false );
		*pvRadius = v;
		return( true );
	}

	// One "controls" object, over what is read already
	void ReadControls( const os::JSON& cControls )
	{
		static const char* const apzColours[] = { "warning", "error", "caret", "selection_inactive", "selection_inactive_text",
			"button", "button_hover", "button_pressed", "button_border", "highlight" };
		const os::Color32_s sNone( 0, 0, 0, 0 );
		for( size_t i = 0; i < sizeof( apzColours ) / sizeof( apzColours[0] ); ++i )
		{
			if( cControls.HasValue( apzColours[i] ) )
				m_cControlColours[apzColours[i]] = cControls.GetColor32( apzColours[i], sNone );
		}
		// The shading and motion values, each kept to a sane range
		static const struct { const char* pzName; float vMin, vMax; } asValues[] = {
			{ "gradient", 0.0f, 0.2f }, { "highlight_alpha", 0.0f, 1.0f }, { "inset_alpha", 0.0f, 1.0f },
			{ "focus_ring_width", 1.0f, 4.0f }, { "disabled_opacity", 0.1f, 1.0f }, { "motion_scale", 0.0f, 4.0f }
		};
		for( size_t i = 0; i < sizeof( asValues ) / sizeof( asValues[0] ); ++i )
		{
			if( !cControls.HasValue( asValues[i].pzName ) )
				continue;
			const float v = cControls.GetFloat( asValues[i].pzName, -1.0f );
			if( v >= asValues[i].vMin && v <= asValues[i].vMax )
				m_cControlValues[asValues[i].pzName] = v;
		}
		if( cControls.HasValue( "caret_width" ) )
		{
			const float v = cControls.GetFloat( "caret_width", 0.0f );
			if( v > 0.0f && v <= 8.0f )	// else nonsense: the look's own
				m_vCaretWidth = v;
		}
		if( cControls.HasValue( "corner_radius" ) )
			ReadRadius( cControls, "corner_radius", &m_vCornerRadius );
	}

	// A "classes" object: { "close": { "background_hover": "#e8432e", "radius": "pill" } }
	void ReadClasses( const os::JSON& cObject, std::map<std::string, ClassStyle>& cClasses )
	{
		const os::Color32_s sNone( 0, 0, 0, 0 );
		for( int i = 0; i < cObject.CountMembers(); ++i )
		{
			const os::String cName = cObject.GetMemberName( i );
			if( cObject.GetType( cName.c_str() ) != os::JSON::JSON_OBJECT )
				continue;
			os::JSON cClass = cObject.GetObject( cName.c_str() );
			ClassStyle& sClass = cClasses[std::string( cName.c_str() )];
			for( int j = 0; j < cClass.CountMembers(); ++j )
			{
				const os::String cKey = cClass.GetMemberName( j );
				if( cKey == "radius" )
				{
					float v;
					if( ReadRadius( cClass, "radius", &v ) )
						sClass.vRadius = v;
				}
				else if( cClass.GetType( cKey.c_str() ) == os::JSON::JSON_STRING )
					sClass.cColours[std::string( cKey.c_str() )] = cClass.GetColor32( cKey.c_str(), sNone );
			}
		}
	}

	// A class's colour for "role_state" in the app's style, then the theme;
	// the caller holds m_cLock
	bool FindClassColour( const os::String& cClass, const std::string& cKey, os::Color32_s* psColour )
	{
		std::map<std::string, ClassStyle>* apcLevels[] = { &m_cAppClasses, &m_cThemeClasses };
		for( int i = 0; i < 2; ++i )
		{
			std::map<std::string, ClassStyle>::iterator c = apcLevels[i]->find( std::string( cClass.c_str() ) );
			if( c == apcLevels[i]->end() )
				continue;
			std::map<std::string, os::Color32_s>::iterator k = c->second.cColours.find( cKey );
			if( k != c->second.cColours.end() )
			{
				*psColour = k->second;
				return( true );
			}
		}
		return( false );
	}

	// A class's radius, app's style then theme's; RADIUS_THEME if neither
	float FindClassRadius( const os::String& cClass )
	{
		std::map<std::string, ClassStyle>* apcLevels[] = { &m_cAppClasses, &m_cThemeClasses };
		for( int i = 0; i < 2; ++i )
		{
			std::map<std::string, ClassStyle>::iterator c = apcLevels[i]->find( std::string( cClass.c_str() ) );
			if( c != apcLevels[i]->end() && c->second.vRadius != os::RADIUS_THEME )
				return( c->second.vRadius );
		}
		return( os::RADIUS_THEME );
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
	std::map<std::string, float> m_cControlValues;	// its shading and motion numbers
	float		m_vCaretWidth;	// its "caret_width", 0 if not set
	float		m_vCornerRadius;	// its "corner_radius" (or RADIUS_PILL), RADIUS_THEME if not set
	os::String	m_cAppStyle;	// the application's style file (LoadStyle()), "" for none

	std::map<std::string, ClassStyle> m_cThemeClasses;	// the theme's "classes" for the mode
	std::map<std::string, ClassStyle> m_cAppClasses;	// the application's style file's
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
	// The theme's "corner_radius" (a number; a pill needs the rect, so
	// GetCornerRadii()), else 4
	os::AutoLocker cLock( &m->m_cLock );

	m->FetchTheme();
	return( m->m_vCornerRadius >= 0.0f ? int( m->m_vCornerRadius ) : 4 );
}

float DefaultControlLook::GetDefaultCornerRadius( os::View* pcView )
{
	{
		os::AutoLocker cLock( &m->m_cLock );

		m->FetchTheme();
		const os::String cClass = pcView != NULL ? pcView->GetStyleClass() : os::String();
		if( !cClass.empty() )
		{
			const float v = m->FindClassRadius( cClass );
			if( v != os::RADIUS_THEME )
				return( v );
		}
		if( m->m_vCornerRadius != os::RADIUS_THEME )
			return( m->m_vCornerRadius );
	}
	return( 4.0f );
}

bool DefaultControlLook::GetStyleColour( os::View* pcView, os::style_role eRole, os::style_state eState, Colour& cColour )
{
	if( pcView == NULL )
		return( false );
	if( ControlLook::GetStyleColour( pcView, eRole, eState, cColour ) )
		return( true );
	const os::String cClass = pcView->GetStyleClass();
	if( cClass.empty() )
		return( false );

	os::AutoLocker cLock( &m->m_cLock );

	m->FetchTheme();
	os::Color32_s sColour;
	if( !m->FindClassColour( cClass, std::string( os::style_role_name( eRole ) ) + os::style_state_suffix( eState ), &sColour ) )
		return( false );
	cColour = Colour( sColour.red / 255.0, sColour.green / 255.0, sColour.blue / 255.0, sColour.alpha / 255.0 );
	return( true );
}

bool DefaultControlLook::LoadStyle( const os::String& cPath )
{
	// "" drops the application's style
	os::JSON cStyle;
	if( !cPath.empty() && ( cStyle.Load( cPath ) != 0 || cStyle.HasError() ) )
		return( false );

	os::AutoLocker cLock( &m->m_cLock );

	m->m_cAppStyle = cPath;
	m->m_bHaveMode = false;		// read again, with the style, at the next paint
	return( true );
}

void DefaultControlLook::GetRadii( os::View* pcView, const os::Rect& cRect, float avRadii[4], float vDelta )
{
	GetCornerRadii( pcView, cRect, avRadii );
	for( int i = 0; i < 4; ++i )
		avRadii[i] = std::max( 0.0f, float( floor( avRadii[i] ) ) + vDelta );
}

void DefaultControlLook::RoundRect( Shape& cShape, const os::Rect& cRect, const float avRadii[4] )
{
	cShape.RoundRectangle( os::Rect( cRect.left, cRect.top, cRect.right + 1.0f, cRect.bottom + 1.0f ),
			       avRadii[0], avRadii[1], avRadii[2], avRadii[3] );
}

bool DefaultControlLook::FlatWashColour( os::View* pcView, uint32 nState, Colour& cWash )
{
	const bool bDisabled = ( nState & STATE_DISABLED ) != 0;
	const float vHoverLevel = bDisabled ? 0.0f : StateLevel( pcView, nState, STATE_HOVER );
	const float vPressLevel = bDisabled ? 0.0f : std::max( StateLevel( pcView, nState, STATE_ACTIVE ), StateLevel( pcView, nState, STATE_CHECKED ) );
	Colour cBase( Colour::COL_NORMAL );

	// A style's colours: its background always, its hover colour
	// ("hover_background", or "background_hover") under the mouse, its
	// pressed colour (or the hover one deeper) held down
	const bool bStyled = pcView != NULL && pcView->HasStyle();
	Colour cBack, cHoverBack, cPressBack;
	const bool bBack = bStyled && GetStyleColour( pcView, os::STYLE_BACKGROUND, os::STYLE_NORMAL, cBack );
	const bool bHoverBack = bStyled && ( GetStyleColour( pcView, os::STYLE_HOVER_BACKGROUND, os::STYLE_NORMAL, cHoverBack ) ||
				GetStyleColour( pcView, os::STYLE_BACKGROUND, os::STYLE_HOVER, cHoverBack ) );
	if( bBack || bHoverBack )
	{
		if( bBack )
			cWash = cBack;
		else
		{
			cWash = cHoverBack;
			cWash.m_nAlpha = 0.0;
		}
		if( !bHoverBack )
			Shade( cHoverBack, cBack, 1.08 );
		if( !GetStyleColour( pcView, os::STYLE_BACKGROUND, os::STYLE_PRESSED, cPressBack ) )
			Shade( cPressBack, cHoverBack, 0.85 );
		Blend( cWash, cWash, cHoverBack, vHoverLevel );
		Blend( cWash, cWash, cPressBack, vPressLevel );
		if( bDisabled && bBack )
			Blend( cWash, cWash, cBase, 0.6 );
		return( cWash.m_nAlpha >= 0.002 );
	}

	// A soft wash of the text colour, fading with the os::StateFader:
	// translucent, so it suits whatever is behind the button
	const double vWash = std::max( 0.07 * vHoverLevel, 0.14 * vPressLevel );
	if( vWash < 0.002 )
		return( false );
	cWash = Colour( Colour::COL_TEXT );
	cWash.m_nAlpha *= vWash;
	return( true );
}

void DefaultControlLook::DrawHoverShape( Graphics& cGraphics, os::View* pcView, const os::Rect& cShape, HoverShapeKind eShape,
					 SVGImage* pcShape, uint32 nState )
{
	if( !cShape.IsValid() )
		return;
	// Pressed, the shape gives a little (up to 6% smaller)
	const float vPress = ( nState & STATE_DISABLED ) ? 0.0f : StateLevel( pcView, nState, STATE_ACTIVE );
	const float vW = cShape.Width() + 1.0f, vH = cShape.Height() + 1.0f;
	const float vShrink = 0.03f * vPress;
	const os::Rect cRect( cShape.left + vW * vShrink, cShape.top + vH * vShrink,
			      cShape.right - vW * vShrink, cShape.bottom - vH * vShrink );
	const float cx = ( cRect.left + cRect.right + 1.0f ) / 2.0f, cy = ( cRect.top + cRect.bottom + 1.0f ) / 2.0f;
	const float vR = std::min( cRect.Width() + 1.0f, cRect.Height() + 1.0f ) / 2.0f;

	Shape cPath;
	if( eShape == HOVER_SHAPE_CIRCLE )
	{
		cPath.Arc( os::Point( cx, cy ), vR, 0.0, 2.0 * M_PI );
		cPath.CloseShape();
	}
	else if( eShape == HOVER_SHAPE_PILL )
		cPath.RoundRectangle( os::Rect( cRect.left, cRect.top, cRect.right + 1.0f, cRect.bottom + 1.0f ), vR, vR, vR, vR );

	Colour cWash;
	if( FlatWashColour( pcView, nState, cWash ) )
	{
		cGraphics.PushState();
		cGraphics.SetOperator( OPERATOR_OVER );
		if( eShape == HOVER_SHAPE_SVG )
		{
			// The SVG's outline filled with the wash (its own colours
			// don't count), stretched to cRect's aspect by fitting
			if( pcShape != NULL )
				pcShape->Draw( cGraphics, cRect, &cWash, 1.0 );
		}
		else
		{
			FillStyleSolid cFill( cWash );
			cGraphics.SetFillStyle( cFill );
			cGraphics.FillShape( cPath );
		}
		cGraphics.PopState();
	}

	// The focus ring follows the shape
	const float vFocus = StateLevel( pcView, nState, STATE_FOCUSED );
	if( vFocus > 0.01f && !( nState & STATE_DISABLED ) && eShape != HOVER_SHAPE_SVG )
	{
		const float vWidth = GetThemeControlValue( "focus_ring_width", 2.0f );
		Colour cFocus( Colour::COL_FOCUS );
		ResolveColour( pcView, os::STYLE_FOCUS, nState & ~STATE_FOCUSED, cFocus );
		cFocus.m_nAlpha *= vFocus * ( ( nState & STATE_INACTIVE_WINDOW ) ? 0.5 : 1.0 );
		const float vOut = 1.0f + vWidth / 2.0f;
		Shape cRing;
		if( eShape == HOVER_SHAPE_CIRCLE )
		{
			cRing.Arc( os::Point( cx, cy ), vR + vOut, 0.0, 2.0 * M_PI );
			cRing.CloseShape();
		}
		else
		{
			const float r = vR + vOut;
			cRing.RoundRectangle( os::Rect( cRect.left - vOut, cRect.top - vOut, cRect.right + 1.0f + vOut, cRect.bottom + 1.0f + vOut ), r, r, r, r );
		}
		PenStyle cPen( cFocus, vWidth );
		cGraphics.PushState();
		cGraphics.SetOperator( OPERATOR_OVER );
		cGraphics.SetPen( cPen );
		cGraphics.DrawShape( cRing );
		cGraphics.PopState();
	}
}

void DefaultControlLook::GlyphColour( os::View* pcView, uint32 nState, Colour& cColour )
{
	cColour = Colour( ( nState & STATE_ON_ACCENT ) ? Colour::COL_SELECTION_TEXT : Colour::COL_TEXT );
	if( pcView != NULL && pcView->HasStyle() && !( nState & STATE_ON_ACCENT ) )
	{
		if( !( ResolveColour( pcView, os::STYLE_ICON, nState, cColour ) & STYLED_NORMAL ) )
			ResolveColour( pcView, os::STYLE_TEXT, nState, cColour );
	}
	if( nState & STATE_DISABLED )
		cColour.m_nAlpha *= GetThemeControlValue( "disabled_opacity", 0.45f );
}

void DefaultControlLook::DrawBusySpinner( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, float vPhase, uint32 nState )
{
	// Three quarters of a ring, turning, and a faint track under it
	const float vSize = std::min( cRect.Width(), cRect.Height() ) + 1.0f;
	if( vSize < 4.0f )
		return;
	const float vWidth = std::max( 1.5f, vSize / 8.0f );
	const os::Point cCentre( ( cRect.left + cRect.right + 1.0f ) / 2.0f, ( cRect.top + cRect.bottom + 1.0f ) / 2.0f );
	const double vR = ( vSize - vWidth ) / 2.0;
	Colour cColour;
	GlyphColour( pcView, nState, cColour );

	cGraphics.PushState();
	cGraphics.SetOperator( OPERATOR_OVER );
	Colour cTrack = cColour;
	cTrack.m_nAlpha *= 0.18;
	Shape cRing;
	cRing.Arc( cCentre, vR, 0.0, 2.0 * M_PI );
	PenStyle cTrackPen( cTrack, vWidth );
	cGraphics.SetPen( cTrackPen );
	cGraphics.DrawShape( cRing );

	const double vStart = 2.0 * M_PI * vPhase - M_PI / 2.0;
	Shape cArc;
	cArc.Arc( cCentre, vR, vStart, vStart + M_PI * 1.5 );
	PenStyle cPen( cColour, vWidth );
	cPen.SetLineCap( LINE_CAP_ROUND );
	cGraphics.SetPen( cPen );
	cGraphics.DrawShape( cArc );
	cGraphics.PopState();
}

void DefaultControlLook::DrawButtonProgress( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, float vProgress,
					     ButtonProgressKind eKind, uint32 nState )
{
	vProgress = std::max( 0.0f, std::min( 1.0f, vProgress ) );
	cGraphics.PushState();
	cGraphics.SetOperator( OPERATOR_OVER );
	if( eKind == BUTTON_PROGRESS_RING )
	{
		// A track round the square, and the done part from the top,
		// clockwise, in the accent colour
		const float vSize = std::min( cRect.Width(), cRect.Height() ) + 1.0f;
		const float vWidth = std::max( 2.0f, vSize / 10.0f );
		const os::Point cCentre( ( cRect.left + cRect.right + 1.0f ) / 2.0f, ( cRect.top + cRect.bottom + 1.0f ) / 2.0f );
		const double vR = ( vSize - vWidth ) / 2.0;
		Colour cText;
		GlyphColour( pcView, nState, cText );
		cText.m_nAlpha *= 0.18;
		Shape cTrack;
		cTrack.Arc( cCentre, vR, 0.0, 2.0 * M_PI );
		PenStyle cTrackPen( cText, vWidth );
		cGraphics.SetPen( cTrackPen );
		cGraphics.DrawShape( cTrack );
		if( vProgress > 0.0f )
		{
			Colour cAccent, cOn;
			GetAccentColours( nState & ~( STATE_HOVER | STATE_ACTIVE ), cAccent, cOn );
			if( nState & STATE_ON_ACCENT )
				cAccent = cOn;
			Shape cDone;
			cDone.Arc( cCentre, vR, -M_PI / 2.0, -M_PI / 2.0 + 2.0 * M_PI * vProgress );
			PenStyle cPen( cAccent, vWidth );
			cPen.SetLineCap( LINE_CAP_ROUND );
			cGraphics.SetPen( cPen );
			cGraphics.DrawShape( cDone );
		}
	}
	else if( vProgress > 0.0f )
	{
		// The done part of the button, in the button's own shape: the
		// accent colour, translucent so the frame shows through; on an
		// accent fill, a lighter band
		float avRadii[4];
		GetRadii( pcView, cRect, avRadii, -1.0f );
		os::Rect cBox = cRect;
		cBox.Resize( 1.0f, 1.0f, 0.0f, 0.0f );
		Shape cClip;
		RoundRect( cClip, cBox, avRadii );
		Colour cFill, cOn;
		GetAccentColours( nState & ~( STATE_HOVER | STATE_ACTIVE ), cFill, cOn );
		if( nState & STATE_ON_ACCENT )
		{
			cFill = cOn;
			cFill.m_nAlpha = 0.22;
		}
		else
			cFill.m_nAlpha = 0.28;
		// The button's shape, filled up to the progress with a hard stop
		const double vEdge = std::min( 1.0, std::max( 0.0, (double)vProgress ) );
		Colour cClear = cFill;
		cClear.m_nAlpha = 0.0;
		FillStyleLinear cDoneFill( os::Point( cBox.left, 0.0f ), os::Point( cBox.right, 0.0f ) );
		cDoneFill.AddColourStop( 0.0, cFill );
		cDoneFill.AddColourStop( vEdge, cFill );
		cDoneFill.AddColourStop( std::min( 1.0, vEdge + 0.0001 ), cClear );
		cDoneFill.AddColourStop( 1.0, vEdge >= 1.0 ? cFill : cClear );
		cGraphics.SetFillStyle( cDoneFill );
		cGraphics.FillShape( cClip );
	}
	cGraphics.PopState();
}

void DefaultControlLook::DrawResultMark( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, bool bSuccess, uint32 nState )
{
	// A check, or a cross, stroked round; green and red unless on an
	// accent fill (then the label's white)
	const float vSize = std::min( cRect.Width(), cRect.Height() ) + 1.0f;
	if( vSize < 4.0f )
		return;
	const float x = cRect.left + ( cRect.Width() + 1.0f - vSize ) / 2.0f, y = cRect.top + ( cRect.Height() + 1.0f - vSize ) / 2.0f;
	Colour cColour;
	if( nState & STATE_ON_ACCENT )
		GlyphColour( pcView, nState, cColour );
	else
		cColour = GetLevelColour( pcView, bSuccess ? 0 : 2 );
	Shape cMark;
	if( bSuccess )
	{
		cMark.MoveTo( os::Point( x + vSize * 0.18f, y + vSize * 0.52f ) );
		cMark.LineTo( os::Point( x + vSize * 0.42f, y + vSize * 0.76f ) );
		cMark.LineTo( os::Point( x + vSize * 0.84f, y + vSize * 0.26f ) );
	}
	else
	{
		cMark.MoveTo( os::Point( x + vSize * 0.24f, y + vSize * 0.24f ) );
		cMark.LineTo( os::Point( x + vSize * 0.76f, y + vSize * 0.76f ) );
		cMark.MoveTo( os::Point( x + vSize * 0.76f, y + vSize * 0.24f ) );
		cMark.LineTo( os::Point( x + vSize * 0.24f, y + vSize * 0.76f ) );
	}
	PenStyle cPen( cColour, std::max( 1.5f, vSize / 8.0f ) );
	cPen.SetLineCap( LINE_CAP_ROUND );
	cPen.SetLineJoin( LINE_JOIN_ROUND );
	cGraphics.PushState();
	cGraphics.SetOperator( OPERATOR_OVER );
	cGraphics.SetPen( cPen );
	cGraphics.DrawShape( cMark );
	cGraphics.PopState();
}

void DefaultControlLook::FieldGlyphTint( os::View* pcView, uint32 nState, bool bClickable, Colour& cTint )
{
	Colour cText( Colour::COL_TEXT );
	Colour cBackground( Colour::COL_TEXT_BACKGROUND );
	StyleIconTint( pcView, nState & ( STATE_DISABLED | STATE_INACTIVE_WINDOW ), cText );
	ResolveColour( pcView, os::STYLE_BACKGROUND, nState & ( STATE_DISABLED | STATE_INACTIVE_WINDOW ), cBackground );
	double vFade;
	if( nState & STATE_DISABLED )
		vFade = 0.7;
	else if( bClickable && ( nState & STATE_ACTIVE ) )
		vFade = 0.0;
	else if( bClickable && ( nState & STATE_HOVER ) )
		vFade = 0.2;
	else
		vFade = 0.45;
	Blend( cTint, cText, cBackground, vFade );
}

SVGImage* DefaultControlLook::FindIcon( const os::String& cName )
{
	if( cName.empty() || strchr( cName.c_str(), '/' ) != NULL )
		return( NULL );
	// The theme's name under m_cLock, then nothing held from here on
	const os::String cTheme = GetThemeName();
	static const char* const apzDirs[] = { "/icons/", "/controls/" };
	for( int i = 0; i < 2; ++i )
	{
		SVGImage* pcIcon = NULL;
		if( cTheme != "" && strchr( cTheme.c_str(), '/' ) == NULL )
			pcIcon = SVGImage::Load( os::String( THEMES_DIR ) + "/" + cTheme + apzDirs[i] + cName + ".svg" );
		if( pcIcon == NULL && cTheme != FALLBACK_THEME )
			pcIcon = SVGImage::Load( os::String( THEMES_DIR ) + "/" + FALLBACK_THEME + apzDirs[i] + cName + ".svg" );
		if( pcIcon != NULL )
			return( pcIcon );
	}
	return( NULL );
}

void DefaultControlLook::DrawIcon( Graphics& cGraphics, os::View* pcView, os::Image* pcIcon, const os::Rect& cRect, uint32 nState )
{
	os::VectorImage* pcVector = dynamic_cast<os::VectorImage*>( pcIcon );
	if( pcVector == NULL || !cRect.IsValid() )
	{
		ControlLook::DrawIcon( cGraphics, pcView, pcIcon, cRect, nState );
		return;
	}
	// As DrawLabel() colours the label: the icon goes with it
	Colour cTint( ( nState & STATE_ON_ACCENT ) ? Colour::COL_SELECTION_TEXT : Colour::COL_TEXT );
	uint32 nStyled = ResolveColour( pcView, os::STYLE_ICON, nState, cTint );
	if( nStyled == 0 )
		nStyled = ResolveColour( pcView, os::STYLE_TEXT, nState, cTint );
	const float vDisabled = ( nStyled & STYLED_DISABLED ) ? 0.0f : StateLevel( pcView, nState, STATE_DISABLED );
	const double vKeep = GetThemeControlValue( "disabled_opacity", 0.4f );
	double vOpacity = 1.0;
	if( vDisabled > 0.0f )
	{
		Colour cNormal( Colour::COL_NORMAL );
		Blend( cTint, cTint, cNormal, ( 1.0 - vKeep ) * vDisabled );
		// A many-coloured icon fades instead
		if( !pcVector->IsMonochrome() && !pcVector->HasTint() )
			vOpacity = 1.0 - ( 1.0 - vKeep ) * vDisabled;
	}
	pcVector->Draw( cGraphics, cRect, &cTint, vOpacity );
}

void DefaultControlLook::DrawFieldIcon( Graphics& cGraphics, os::View* pcView, os::Image* pcIcon, const os::Rect& cRect, uint32 nState )
{
	os::VectorImage* pcVector = dynamic_cast<os::VectorImage*>( pcIcon );
	if( pcVector == NULL )
	{
		ControlLook::DrawFieldIcon( cGraphics, pcView, pcIcon, cRect, nState );
		return;
	}
	// The glyphs' quiet colour; clickable ones (the field has a message or
	// menu for them) strengthen under the mouse, as the clear glyph does
	Colour cTint;
	FieldGlyphTint( pcView, nState, ( nState & ( STATE_HOVER | STATE_ACTIVE ) ) != 0, cTint );
	const bool bMono = pcVector->IsMonochrome() || pcVector->HasTint();
	pcVector->Draw( cGraphics, cRect, &cTint, ( !bMono && ( nState & STATE_DISABLED ) ) ? 0.5 : 1.0 );
}

void DefaultControlLook::StyleIconTint( os::View* pcView, uint32 nState, Colour& cTint )
{
	if( pcView == NULL || !pcView->HasStyle() )
		return;
	if( ResolveColour( pcView, os::STYLE_ICON, nState, cTint ) == 0 )
		ResolveColour( pcView, os::STYLE_TEXT, nState, cTint );
}

void DefaultControlLook::ShadeForState( Colour& cColour, float vHover, float vPressed, float vDisabled )
{
	Shade( cColour, cColour, ( 1.0 + 0.08 * vHover * ( 1.0 - vPressed ) ) * ( 1.0 - 0.15 * vPressed ) );
	if( vDisabled > 0.0f )
	{
		Colour cBase( Colour::COL_NORMAL );
		Blend( cColour, cColour, cBase, 0.6 * vDisabled );
	}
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
	// The view's own text colour (gui/viewstyle.h), if it has one
	const uint32 nStyled = ResolveColour( pcView, os::STYLE_TEXT, nState, cText );

	// Disabled: disabled_opacity (40%) of the text shows, fading back
	// as the control comes alive
	const float vDisabled = ( nStyled & STYLED_DISABLED ) ? 0.0f : StateLevel( pcView, nState, STATE_DISABLED );
	if( vDisabled > 0.0f )
	{
		Colour cNormal( Colour::COL_NORMAL );
		Blend( cText, cText, cNormal, ( 1.0 - GetThemeControlValue( "disabled_opacity", 0.4f ) ) * vDisabled );
	}
	PenStyle cPen( cText );
	cGraphics.SetPen( cPen );
	cGraphics.DrawText( cRect, cLabel, eAlign, true, eVertAlign );
}

void DefaultControlLook::DrawFocusRing( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	if( nState & STATE_DISABLED )
		return;

	// A solid ring in the focus colour, focus_ring_width (2) wide, 1px in
	// from cRect (where the old dotted ring was); it fades in with the
	// control's os::StateFader.  A button passes its bounds grown by 1, so
	// the ring covers its own border
	const float vLevel = StateLevel( pcView, nState, STATE_FOCUSED );
	if( vLevel <= 0.01f )
		return;
	const float vWidth = GetThemeControlValue( "focus_ring_width", 2.0f );
	// The stroke's centre line, the same distance in on all four sides
	const float vInset = 1.0f + vWidth / 2.0f;
	os::Rect cRing( cRect.left + vInset, cRect.top + vInset, cRect.right - vInset, cRect.bottom - vInset );
	if( !cRing.IsValid() )
		return;

	float avRadii[4];
	GetRadii( pcView, cRect, avRadii, -1.0f );
	Colour cFocus( Colour::COL_FOCUS );
	ResolveColour( pcView, os::STYLE_FOCUS, nState & ~STATE_FOCUSED, cFocus );
	cFocus.m_nAlpha *= vLevel * ( ( nState & STATE_INACTIVE_WINDOW ) ? 0.5 : 1.0 );
	PenStyle cPen( cFocus, vWidth );

	Shape cShape;
	RoundRect( cShape, cRing, avRadii );
	cGraphics.PushState();
	cGraphics.SetOperator( OPERATOR_OVER );
	cGraphics.SetPen( cPen );
	cGraphics.DrawShape( cShape );
	cGraphics.PopState();
}

void DefaultControlLook::DrawArrow( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, ArrowDirection eDirection, uint32 nState )
{
	// The text colour (or the view's icon colour), faded when disabled
	Colour cText( Colour::COL_TEXT );
	StyleIconTint( pcView, nState & ~STATE_DISABLED, cText );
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
	// The corners (the view's own, its class's or the theme's), and the
	// same one point in, for the lines inside the border
	float avRadii[4], avInner[4];
	GetRadii( pcView, cRect, avRadii );
	GetRadii( pcView, cRect, avInner, -1.0f );
	const bool bStyled = pcView != NULL && pcView->HasStyle();
	
	// Stroke 1px lines on pixel centres, so they're crisp at 1x
	os::Rect cBox = cRect;
	cBox.Resize( 0.5f, 0.5f, -0.5f, -0.5f );
	if( !cBox.IsValid() )
		return;

	Colour cBase( Colour::COL_NORMAL );
	Colour cShine( Colour::COL_SHINE );
	Colour cShadow( Colour::COL_SHADOW );

	Shape cOuter;
	RoundRect( cOuter, cBox, avRadii );

	// No frame: nothing at all, but a light wash while pressed or on, so a
	// click and a toggle still show
	if( nState & STATE_NO_FRAME )
	{
		if( bDisabled || !bPressed )
			return;
		Colour cText( Colour::COL_TEXT );
		Colour cWash;
		Blend( cWash, cBase, cText, 0.12 );
		FillStyleSolid cWashFill( cWash );
		cGraphics.SetFillStyle( cWashFill );
		cGraphics.FillShape( cOuter );
		return;
	}

	// Flat (toolbar and icon buttons): nothing until the mouse is over it,
	// then a soft wash of the text colour; pressed or on, a deeper one
	if( ( nState & STATE_FLAT ) && !( nState & ( STATE_ACCENT | STATE_DESTRUCTIVE ) ) )
	{
		Colour cWash;
		if( !FlatWashColour( pcView, nState, cWash ) )
			return;
		FillStyleSolid cFlatFill( cWash );
		cGraphics.PushState();
		cGraphics.SetOperator( OPERATOR_OVER );
		cGraphics.SetFillStyle( cFlatFill );
		cGraphics.FillShape( cOuter );
		cGraphics.PopState();
		return;
	}

	// Flat and recessed frames: one solid colour, no gradient or raised
	// highlight; recessed is a little darker with a shadow inside its edge
	if( nState & ( STATE_FRAME_FLAT | STATE_FRAME_RECESSED ) )
	{
		const bool bRecessed = ( nState & STATE_FRAME_RECESSED ) != 0;
		const bool bFilled = ( nState & ( STATE_ACCENT | STATE_DESTRUCTIVE ) ) != 0;
		Colour cFillColour, cOn;
		if( nState & STATE_DESTRUCTIVE )
		{
			GetErrorColour( cFillColour );
			if( bDisabled )
				Blend( cFillColour, cFillColour, cBase, 0.55 );
		}
		else if( bFilled )
			GetAccentColours( nState, cFillColour, cOn );
		else
			Shade( cFillColour, cBase, bRecessed ? 0.93 : 1.04 );
		// The style's background, its states' colours fading in; a state
		// it has no colour for is shaded as the look's own
		const uint32 nFill = ResolveColour( pcView, os::STYLE_BACKGROUND, nState, cFillColour );
		if( !bDisabled )
		{
			if( bPressed && !( nFill & ( STYLED_PRESSED | STYLED_CHECKED ) ) )
				Shade( cFillColour, cFillColour, bFilled ? 0.85 : 0.9 );
			else if( bHover && !bPressed && !( nFill & STYLED_HOVER ) )
				Shade( cFillColour, cFillColour, bFilled ? 1.1 : 1.04 );
		}
		FillStyleSolid cPlainFill( cFillColour );
		cGraphics.SetFillStyle( cPlainFill );
		cGraphics.FillShape( cOuter );

		if( bRecessed && !bDisabled )
		{
			os::Rect cInnerBox = cBox;
			cInnerBox.Resize( 1.0f, 1.0f, -1.0f, -1.0f );
			if( cInnerBox.IsValid() )
			{
				Colour cInnerShadow = cShadow;
				cInnerShadow.m_nAlpha = bPressed ? 0.55 : 0.35;
				Shape cInner;
				RoundRect( cInner, cInnerBox, avInner );
				PenStyle cInnerPen( cInnerShadow, 1.0 );
				cGraphics.SetPen( cInnerPen );
				cGraphics.DrawShape( cInner );
			}
		}

		Colour cBorder;
		if( bFilled )
			Shade( cBorder, cFillColour, 0.8 );
		else if( bDisabled )
			Blend( cBorder, cShadow, cBase, 0.5 );
		else if( nState & STATE_DEFAULT )
			Shade( cBorder, Colour( Colour::COL_FOCUS ), 0.85 );
		else if( bHover && !bRecessed )
			cBorder = Colour( Colour::COL_ICON_SELECTED );
		else
			cBorder = cShadow;
		ResolveColour( pcView, os::STYLE_BORDER, nState, cBorder );
		PenStyle cBorderPen( cBorder, ( nState & STATE_DEFAULT ) && !bDisabled ? 1.5 : 1.0 );
		cGraphics.SetPen( cBorderPen );
		cGraphics.DrawShape( cOuter );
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
		const uint32 nFill = ResolveColour( pcView, os::STYLE_BACKGROUND, nState, cFillColour );
		if( !bDisabled )
		{
			// Lighter on hover and deeper pressed, fading as the
			// button's os::StateFader says (unless the style has
			// colours of its own for those)
			const float vHoverLevel = ( nFill & STYLED_HOVER ) ? 0.0f : StateLevel( pcView, nState, STATE_HOVER );
			const float vPressLevel = ( nFill & ( STYLED_PRESSED | STYLED_CHECKED ) ) ? 0.0f :
						  std::max( StateLevel( pcView, nState, STATE_ACTIVE ), StateLevel( pcView, nState, STATE_CHECKED ) );
			Shade( cFillColour, cFillColour, ( 1.0 + 0.1 * vHoverLevel * ( 1.0 - vPressLevel ) ) * ( 1.0 - 0.15 * vPressLevel ) );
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
		ResolveColour( pcView, os::STYLE_BORDER, nState, cEdge );
		PenStyle cEdgePen( cEdge, 1.0 );
		cGraphics.SetPen( cEdgePen );
		cGraphics.DrawShape( cOuter );
		return;
	}

	// The contrast ladder: one step above the window, another on hover,
	// below the window while pressed.  The levels (0 to 1) come from the
	// button's os::StateFader, so hover and release fade; without one they
	// are the flags
	const float vDisabled = StateLevel( pcView, nState, STATE_DISABLED );
	const float vHover = StateLevel( pcView, nState, STATE_HOVER ) * ( 1.0f - vDisabled );
	const float vPressed = std::max( StateLevel( pcView, nState, STATE_ACTIVE ), StateLevel( pcView, nState, STATE_CHECKED ) );

	Colour cRaised, cHoverFill, cPressedFill, cEdge;
	GetButtonLadder( cRaised, cHoverFill, cPressedFill, cEdge );
	// The view's style replaces the ladder's rungs: its background, a step
	// lighter on hover and deeper pressed unless it has colours for those
	Colour cStyle, cCheckedFill, cDisabledFill;
	bool bCheckedStyle = false, bDisabledStyle = false;
	if( bStyled )
	{
		if( GetStyleColour( pcView, os::STYLE_BACKGROUND, os::STYLE_NORMAL, cStyle ) )
		{
			cRaised = cStyle;
			Shade( cHoverFill, cStyle, 1.08 );
			Shade( cPressedFill, cStyle, 0.85 );
		}
		if( GetStyleColour( pcView, os::STYLE_BACKGROUND, os::STYLE_HOVER, cStyle ) )
			cHoverFill = cStyle;
		if( GetStyleColour( pcView, os::STYLE_BACKGROUND, os::STYLE_PRESSED, cStyle ) )
			cPressedFill = cStyle;
		bCheckedStyle = GetStyleColour( pcView, os::STYLE_BACKGROUND, os::STYLE_CHECKED, cCheckedFill );
		bDisabledStyle = GetStyleColour( pcView, os::STYLE_BACKGROUND, os::STYLE_DISABLED, cDisabledFill );
		if( GetStyleColour( pcView, os::STYLE_BORDER, os::STYLE_NORMAL, cStyle ) )
			cEdge = cStyle;
	}
	Colour cFillColour;
	Blend( cFillColour, cRaised, cHoverFill, vHover );
	if( bCheckedStyle )
	{
		// On and held down apart: the checked colour, then pressed over it
		Blend( cFillColour, cFillColour, cCheckedFill, StateLevel( pcView, nState, STATE_CHECKED ) );
		Blend( cFillColour, cFillColour, cPressedFill, StateLevel( pcView, nState, STATE_ACTIVE ) );
	}
	else
		Blend( cFillColour, cFillColour, cPressedFill, vPressed );
	// Disabled: flat, part way back to the window (or the style's colour)
	if( bDisabledStyle )
		Blend( cFillColour, cFillColour, cDisabledFill, vDisabled );
	else
		Blend( cFillColour, cFillColour, cBase, 0.6 * vDisabled );

	// A slight vertical gradient, lighter at the top; it turns over as the
	// button goes down, and flattens when disabled
	const double vGradient = GetThemeControlValue( "gradient", 0.04f ) * ( 1.0 - 2.0 * vPressed ) * ( 1.0 - vDisabled );
	Colour cTop, cBottom;
	Shade( cTop, cFillColour, 1.0 + vGradient );
	Shade( cBottom, cFillColour, 1.0 - vGradient );

	// The border: the whole button filled with it, darker towards the bottom
	// so the button sits on the window (not while pressed), with the fill on
	// top, 1px in.  On a light window it's a little stronger on hover; on a
	// dark one that would lose it in the hover fill
	Colour cBorder;
	Blend( cBorder, cEdge, cBase, 0.5 * vDisabled );
	if( !IsDarkMode() )
		Blend( cBorder, cBorder, Colour( Colour::COL_TEXT ), 0.22 * vHover );
	if( bStyled )
	{
		// The style's border colours for the states, fading in as the
		// fill does
		if( GetStyleColour( pcView, os::STYLE_BORDER, os::STYLE_HOVER, cStyle ) )
			Blend( cBorder, cBorder, cStyle, vHover );
		if( GetStyleColour( pcView, os::STYLE_BORDER, os::STYLE_PRESSED, cStyle ) )
			Blend( cBorder, cBorder, cStyle, vPressed );
		if( GetStyleColour( pcView, os::STYLE_BORDER, os::STYLE_DISABLED, cStyle ) )
			Blend( cBorder, cBorder, cStyle, vDisabled );
	}
	Colour cBorderBottom;
	Shade( cBorderBottom, cBorder, IsDarkMode() ? 0.7 : 0.8 );
	Blend( cBorderBottom, cBorder, cBorderBottom, 1.0 - vPressed );

	FillStyleLinear cBorderFill( os::Point( 0.0f, cRect.top ), os::Point( 0.0f, cRect.bottom ) );
	cBorderFill.AddColourStop( 0.0, cBorder );
	cBorderFill.AddColourStop( 1.0, cBorderBottom );
	Shape cRing;
	RoundRect( cRing, cRect, avRadii );
	cGraphics.SetFillStyle( cBorderFill );
	cGraphics.FillShape( cRing );

	os::Rect cInside = cRect;
	cInside.Resize( 1.0f, 1.0f, -1.0f, -1.0f );
	if( cInside.IsValid() )
	{
		FillStyleLinear cFill( os::Point( 0.0f, cInside.top ), os::Point( 0.0f, cInside.bottom ) );
		cFill.AddColourStop( 0.0, cTop );
		cFill.AddColourStop( 1.0, cBottom );
		Shape cInsideShape;
		RoundRect( cInsideShape, cInside, avInner );
		cGraphics.SetFillStyle( cFill );
		cGraphics.FillShape( cInsideShape );
	}

	// A 1px highlight along the top inside edge, so it looks raised: gone
	// while pressed (it looks pushed in) and when disabled
	const double vHighlight = GetThemeControlValue( "highlight_alpha", IsDarkMode() ? 0.10f : 0.8f ) * ( 1.0 - vPressed ) * ( 1.0 - vDisabled );
	if( vHighlight > 0.01 && cInside.Width() > avRadii[0] + avRadii[1] )
	{
		Colour cHighlight;
		if( !GetThemeControlColour( "highlight", cHighlight ) )
			cHighlight = cShine;
		cHighlight.m_nAlpha = vHighlight;
		Shape cLine;
		cLine.MoveTo( os::Point( cInside.left + avRadii[0], cInside.top + 0.5f ) );
		cLine.LineTo( os::Point( cInside.right - avRadii[1], cInside.top + 0.5f ) );
		PenStyle cHighlightPen( cHighlight, 1.0 );
		cGraphics.PushState();
		cGraphics.SetOperator( OPERATOR_OVER );
		cGraphics.SetPen( cHighlightPen );
		cGraphics.DrawShape( cLine );
		cGraphics.PopState();
	}

	// The default button: the accent over the border
	if( ( nState & STATE_DEFAULT ) && vDisabled < 0.5f )
	{
		Colour cDefault;
		Shade( cDefault, Colour( Colour::COL_FOCUS ), 0.85 );
		PenStyle cDefaultPen( cDefault, 1.5 );
		cGraphics.SetPen( cDefaultPen );
		cGraphics.DrawShape( cOuter );
	}
}

os::Rect DefaultControlLook::GetButtonPadding( os::View* pcView )
{
	return( os::Rect( 8.0f, 4.0f, 8.0f, 4.0f ) );
}

void DefaultControlLook::DrawCheckBox( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	DrawIndicatorBox( cGraphics, pcView, cRect, nState, false );

	// The mark fades in and out with the box's accent (os::StateFader)
	const float vOn = ( nState & STATE_PARTIAL ) ? 1.0f : StateLevel( pcView, nState, STATE_CHECKED );
	if( vOn <= 0.01f )
		return;

	Colour cAccent, cMark;
	GetAccentColours( nState, cAccent, cMark );
	if( pcView != NULL && pcView->HasStyle() )
		ResolveColour( pcView, os::STYLE_ICON, nState & ~( STATE_CHECKED | STATE_PARTIAL ), cMark );
	cMark.m_nAlpha *= vOn;
	const float s = std::min( cRect.Width(), cRect.Height() ) + 1.0f;
	const float x = cRect.left + ( cRect.Width() + 1.0f - s ) / 2.0f;
	const float y = cRect.top + ( cRect.Height() + 1.0f - s ) / 2.0f;

	PenStyle cPen( cMark, std::max( 1.5, s / 8.0 ) );
	cPen.SetLineCap( LINE_CAP_ROUND );
	cPen.SetLineJoin( LINE_JOIN_ROUND );
	cGraphics.PushState();
	cGraphics.SetOperator( OPERATOR_OVER );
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
	cGraphics.PopState();
}

void DefaultControlLook::DrawRadioButton( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	DrawIndicatorBox( cGraphics, pcView, cRect, nState, true );
	const float vOn = StateLevel( pcView, nState, STATE_CHECKED );
	if( vOn <= 0.01f )
		return;

	// A dot in the selection's text colour, fading in with the accent
	// (colour only: the dot keeps its size as it fades)
	Colour cAccent, cDot;
	GetAccentColours( nState, cAccent, cDot );
	if( pcView != NULL && pcView->HasStyle() )
		ResolveColour( pcView, os::STYLE_ICON, nState & ~STATE_CHECKED, cDot );
	cDot.m_nAlpha *= vOn;
	const float s = std::min( cRect.Width(), cRect.Height() ) + 1.0f;
	const float vCx = cRect.left + ( cRect.Width() + 1.0f ) / 2.0f;
	const float vCy = cRect.top + ( cRect.Height() + 1.0f ) / 2.0f;
	const float r = ( nState & STATE_ACTIVE ) ? s * 0.22f : s * 0.18f;
	Shape cDotShape;
	cDotShape.Arc( os::Point( vCx, vCy ), r, 0.0, 2.0 * M_PI );
	cDotShape.CloseShape();
	FillStyleSolid cFill( cDot );
	cGraphics.PushState();
	cGraphics.SetOperator( OPERATOR_OVER );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillShape( cDotShape );
	cGraphics.PopState();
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
	{
		cRing = Colour( Colour::COL_FOCUS );
		ResolveColour( pcView, os::STYLE_FOCUS, nState & ~STATE_FOCUSED, cRing );
	}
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

	float avRadii[4], avInner[4];
	GetRadii( pcView, cRect, avRadii );
	GetRadii( pcView, cRect, avInner, -1.0f );

	// Stroke 1px lines on pixel centres, so they're crisp at 1x
	os::Rect cBox = cRect;
	cBox.Resize( 0.5f, 0.5f, -0.5f, -0.5f );
	Shape cOuter;
	RoundRect( cOuter, cBox, avRadii );

	// Levels from the field's os::StateFader: the focus ring fades in and
	// hover fades both ways
	const float vFocus = bFocused ? StateLevel( pcView, nState, STATE_FOCUSED ) : 0.0f;
	const float vHover = bDisabled ? 0.0f : StateLevel( pcView, nState, STATE_HOVER );

	// The background: the text background, one step below the window (the
	// ladder: fields are holes, buttons bumps), part way to the window's
	// colour when disabled
	Colour cBackground( Colour::COL_TEXT_BACKGROUND );
	const uint32 nBackground = ResolveColour( pcView, os::STYLE_BACKGROUND, nState, cBackground );
	if( bDisabled && !( nBackground & STYLED_DISABLED ) )
		Blend( cBackground, cBackground, cNormal, 0.6 );
	FillStyleSolid cFill( cBackground );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillShape( cOuter );

	// Sunk in: a soft shadow inside the top edge, two lines fading down
	const double vInsetAlpha = GetThemeControlValue( "inset_alpha", bDark ? 0.35f : 0.12f ) * ( bDisabled ? 0.4 : 1.0 );
	if( vInsetAlpha > 0.01 && cBox.Width() > avRadii[0] + avRadii[1] && cBox.Height() > 4.0f )
	{
		cGraphics.PushState();
		cGraphics.SetOperator( OPERATOR_OVER );
		for( int nLine = 0; nLine < 2; ++nLine )
		{
			Colour cInset( 0.0, 0.0, 0.0, vInsetAlpha * ( nLine == 0 ? 1.0 : 0.4 ) );
			const float y = cBox.top + 1.0f + nLine;
			Shape cLine;
			cLine.MoveTo( os::Point( cBox.left + ( nLine == 0 ? 1.0f : 1.5f ), y ) );
			cLine.LineTo( os::Point( cBox.right - ( nLine == 0 ? 1.0f : 1.5f ), y ) );
			PenStyle cInsetPen( cInset, 1.0 );
			cGraphics.SetPen( cInsetPen );
			cGraphics.DrawShape( cLine );
		}
		cGraphics.PopState();
	}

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
	const uint32 nBorder = ResolveColour( pcView, os::STYLE_BORDER, nState & ~STATE_FOCUSED, cBorder );
	if( vHover > 0.0f && !( nBorder & STYLED_HOVER ) )
	{
		Colour cText( Colour::COL_TEXT );
		Blend( cBorder, cBorder, cText, 0.25 * vHover );
	}
	if( bValidation && bStrongRing )
		cBorder = cRing;
	else if( bValidation || ( bRing && !bStrongRing ) )
		Blend( cBorder, cBorder, cRing, 0.5 * ( bValidation ? 1.0 : vFocus ) );
	else if( bRing )
		Blend( cBorder, cBorder, cRing, vFocus );
	PenStyle cBorderPen( cBorder, 1.0 );
	cGraphics.SetPen( cBorderPen );
	cGraphics.DrawShape( cOuter );

	// The ring's inner half: a second line just inside the border, so the
	// ring is 2px without the field taking more room than a button of the
	// same size (GetTextFieldInsets() counts both lines)
	if( bStrongRing )
	{
		os::Rect cInnerBox = cBox;
		cInnerBox.Resize( 1.0f, 1.0f, -1.0f, -1.0f );
		if( cInnerBox.IsValid() )
		{
			Colour cInner;
			cInner = cRing;
			cInner.m_nAlpha = bValidation ? 0.4 : 0.9 * vFocus;

			Shape cInnerShape;
			RoundRect( cInnerShape, cInnerBox, avInner );
			PenStyle cInnerPen( cInner, 1.0 );
			cGraphics.PushState();
			cGraphics.SetOperator( OPERATOR_OVER );
			cGraphics.SetPen( cInnerPen );
			cGraphics.DrawShape( cInnerShape );
			cGraphics.PopState();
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
		// Inside the field's 2px border and focus ring (the arrow's rect
		// runs to the field's edge), so the ring stays whole round it
		os::Rect cBox = cRect;
		cBox.Resize( 1.0f, 2.0f, -2.0f, -2.0f );
		cBox.right += 1.0f;
		cBox.bottom += 1.0f;
		if( cBox.IsValid() )
		{
			float avRadii[4];
			GetRadii( pcView, pcView != NULL ? pcView->GetBounds() : cRect, avRadii, -2.0f );
			const float vRight = std::max( 2.0f, std::min( avRadii[1], avRadii[2] ) );
			Shape cShape;
			cShape.RoundRectangle( cBox, 2.0, vRight, vRight, 2.0 );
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
	// card with a soft shadow and an accent bar on the side facing the page
	// (under its text when the tabs are above it); the others show only a
	// wash on hover.  A hairline between two unselected tabs, across the bar
	const uint32 nSide = nPosition & TAB_SIDE_MASK;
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
		os::Rect cBar;
		if( nSide == TAB_SIDE_LEFT || nSide == TAB_SIDE_RIGHT )
		{
			const float vH = std::min( 14.0f, cBox.Height() / 2.0f );
			const float vCy = cBox.top + cBox.Height() / 2.0f;
			if( nSide == TAB_SIDE_LEFT )
				cBar = os::Rect( cBox.right - 3.0f, vCy - vH / 2.0f, cBox.right - 1.0f, vCy + vH / 2.0f );
			else
				cBar = os::Rect( cBox.left + 1.0f, vCy - vH / 2.0f, cBox.left + 3.0f, vCy + vH / 2.0f );
		}
		else
		{
			const float vW = std::min( 18.0f, cBox.Width() / 3.0f );
			const float vCx = cBox.left + cBox.Width() / 2.0f;
			if( nSide == TAB_SIDE_BOTTOM )
				cBar = os::Rect( vCx - vW / 2.0f, cBox.top + 1.0f, vCx + vW / 2.0f, cBox.top + 3.0f );
			else
				cBar = os::Rect( vCx - vW / 2.0f, cBox.bottom - 3.0f, vCx + vW / 2.0f, cBox.bottom - 1.0f );
		}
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
		if( nSide == TAB_SIDE_LEFT || nSide == TAB_SIDE_RIGHT )
			cGraphics.FillRectangle( os::Rect( cRect.left + 8.0f, cRect.bottom, cRect.right - 8.0f, cRect.bottom ) );
		else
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
	// A popup: the menu colour with a 1px edge, its corners rounded as the
	// window is cut (GetMenuCornerRadius())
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
	cShape.RoundRectangle( cBox, int( GetMenuCornerRadius( pcView ) ) );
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
	// middle; the accent colour while dragged, stronger on hover, the
	// focus colour when the keys move it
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
		// Focused for the keys: the grip in the focus colour
		if( ( nState & STATE_FOCUSED ) && !bDisabled )
			cGrip = Colour( Colour::COL_FOCUS );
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

// A tooltip arrow: its width along the edge, and how far it sticks out
static const float TIP_ARROW_WIDTH = 14.0f;
static const float TIP_ARROW_DEPTH = 7.0f;
// Room between the card's edge and the tip's content
static const float TIP_INSET = 4.0f;

void DefaultControlLook::ToolTipPath( Shape& cShape, os::View* pcView, const os::Rect& cFrame, os::tooltip_style eStyle, os::tooltip_placement eSide, float vArrowPos )
{
	const bool bArrow = eStyle == os::TIP_STYLE_ARROW && eSide != os::TIP_AT_POINTER;
	// The card: the frame less the arrow, its hairline on the outer pixels
	double l = cFrame.left + 0.5, t = cFrame.top + 0.5;
	double r = cFrame.right + 0.5, b = cFrame.bottom + 0.5;
	if( bArrow )
	{
		switch( eSide )
		{
			case os::TIP_ABOVE: b -= TIP_ARROW_DEPTH; break;
			case os::TIP_BELOW: t += TIP_ARROW_DEPTH; break;
			case os::TIP_LEFT:  r -= TIP_ARROW_DEPTH; break;
			case os::TIP_RIGHT: l += TIP_ARROW_DEPTH; break;
			default: break;
		}
	}
	double vRadius = std::min( ( double )GetCornerRadius( pcView ), std::min( r - l, b - t ) / 2.0 );
	const double w = TIP_ARROW_WIDTH / 2.0, d = TIP_ARROW_DEPTH;
	const double ax = cFrame.left + vArrowPos + 0.5, ay = cFrame.top + vArrowPos + 0.5;

	// One outline, clockwise from the top left corner, so the hairline runs
	// round the arrow without a line across its base
	cShape.MoveTo( os::Point( l + vRadius, t ) );
	if( bArrow && eSide == os::TIP_BELOW )
	{
		cShape.LineTo( os::Point( ax - w, t ) );
		cShape.LineTo( os::Point( ax, t - d ) );
		cShape.LineTo( os::Point( ax + w, t ) );
	}
	cShape.LineTo( os::Point( r - vRadius, t ) );
	cShape.Arc( os::Point( r - vRadius, t + vRadius ), vRadius, -M_PI / 2.0, 0.0 );
	if( bArrow && eSide == os::TIP_LEFT )
	{
		cShape.LineTo( os::Point( r, ay - w ) );
		cShape.LineTo( os::Point( r + d, ay ) );
		cShape.LineTo( os::Point( r, ay + w ) );
	}
	cShape.LineTo( os::Point( r, b - vRadius ) );
	cShape.Arc( os::Point( r - vRadius, b - vRadius ), vRadius, 0.0, M_PI / 2.0 );
	if( bArrow && eSide == os::TIP_ABOVE )
	{
		cShape.LineTo( os::Point( ax + w, b ) );
		cShape.LineTo( os::Point( ax, b + d ) );
		cShape.LineTo( os::Point( ax - w, b ) );
	}
	cShape.LineTo( os::Point( l + vRadius, b ) );
	cShape.Arc( os::Point( l + vRadius, b - vRadius ), vRadius, M_PI / 2.0, M_PI );
	if( bArrow && eSide == os::TIP_RIGHT )
	{
		cShape.LineTo( os::Point( l, ay + w ) );
		cShape.LineTo( os::Point( l - d, ay ) );
		cShape.LineTo( os::Point( l, ay - w ) );
	}
	cShape.LineTo( os::Point( l, t + vRadius ) );
	cShape.Arc( os::Point( l + vRadius, t + vRadius ), vRadius, M_PI, M_PI * 1.5 );
	cShape.CloseShape();
}

void DefaultControlLook::DrawToolTip( Graphics& cGraphics, os::View* pcView, const os::Rect& cFrame, uint32 nState, os::tooltip_style eStyle, os::tooltip_placement eSide, float vArrowPos )
{
	// The same card as DrawToolTip( ..., nState ), and the arrow
	Colour cNormal( Colour::COL_NORMAL );
	Colour cText( Colour::COL_TEXT );
	Colour cCard;
	Blend( cCard, cNormal, cText, 0.08 );
	Colour cLine;
	GetLineColour( cLine, 0.8 );
	Shape cShape;
	ToolTipPath( cShape, pcView, cFrame, eStyle, eSide, vArrowPos );
	FillStyleSolid cFill( cCard );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillShape( cShape );
	PenStyle cPen( cLine, 1.0 );
	cGraphics.SetPen( cPen );
	cGraphics.DrawShape( cShape );
}

os::Rect DefaultControlLook::GetToolTipInsets( os::View* pcView, os::tooltip_style eStyle, os::tooltip_placement eSide )
{
	os::Rect cInsets( TIP_INSET, TIP_INSET, TIP_INSET, TIP_INSET );
	if( eStyle == os::TIP_STYLE_ARROW )
	{
		switch( eSide )
		{
			case os::TIP_ABOVE: cInsets.bottom += TIP_ARROW_DEPTH; break;
			case os::TIP_BELOW: cInsets.top += TIP_ARROW_DEPTH; break;
			case os::TIP_LEFT:  cInsets.right += TIP_ARROW_DEPTH; break;
			case os::TIP_RIGHT: cInsets.left += TIP_ARROW_DEPTH; break;
			default: break;
		}
	}
	return( cInsets );
}

float DefaultControlLook::GetToolTipArrowMargin( os::View* pcView )
{
	return( GetCornerRadius( pcView ) + TIP_ARROW_WIDTH / 2.0f + 1.0f );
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

float DefaultControlLook::GetThemeControlValue( const char* pzName, float vDefault )
{
	os::AutoLocker cLock( &m->m_cLock );

	m->FetchTheme();
	std::map<std::string, float>::const_iterator i = m->m_cControlValues.find( pzName );
	return( i != m->m_cControlValues.end() ? i->second : vDefault );
}

void DefaultControlLook::GetButtonLadder( Colour& cRaised, Colour& cHover, Colour& cPressed, Colour& cBorder )
{
	// Steps about 6 to 8% apart: fields below the window, buttons one step
	// above it, hover one more.  On a light window the steps up run out of
	// room, so they go most of the way to white
	const Colour cNormal( Colour::COL_NORMAL );
	const Colour cWhite( 1.0, 1.0, 1.0 );
	const bool bDark = IsDarkMode();
	if( !GetThemeControlColour( "button", cRaised ) )
	{
		if( bDark )
			Blend( cRaised, cNormal, cWhite, 0.07 );
		else
			Blend( cRaised, cNormal, cWhite, 0.6 );
	}
	if( !GetThemeControlColour( "button_hover", cHover ) )
	{
		if( bDark )
			Blend( cHover, cRaised, cWhite, 0.06 );
		else
			Blend( cHover, cRaised, cWhite, 0.7 );
	}
	if( !GetThemeControlColour( "button_pressed", cPressed ) )
		Shade( cPressed, cNormal, bDark ? 0.82 : 0.9 );
	if( !GetThemeControlColour( "button_border", cBorder ) )
	{
		if( bDark )
			Shade( cBorder, cNormal, 0.6 );
		else
			cBorder = Colour( Colour::COL_SHADOW );
	}
}

float DefaultControlLook::StateLevel( os::View* pcView, uint32 nState, uint32 nFlag )
{
	return( os::StateFader::Level( pcView, nFlag, nState ) );
}

int DefaultControlLook::GetAnimationDuration( os::animation_kind eKind )
{
	const float vScale = GetThemeControlValue( "motion_scale", 1.0f );
	return( int( float( ControlLook::GetAnimationDuration( eKind ) ) * vScale + 0.5f ) );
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
	ResolveColour( pcView, os::STYLE_CARET, nState, cColour );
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
		ResolveColour( pcView, os::STYLE_SELECTION, nState, cBackground );
		ResolveColour( pcView, os::STYLE_SELECTION_TEXT, nState, cText );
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
	Colour cTint;
	FieldGlyphTint( pcView, nState, eGlyph == FIELD_GLYPH_CLEAR, cTint );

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
		// The cross in the field's background, cut out of the disc
		Colour cBackground( Colour::COL_TEXT_BACKGROUND );
		ResolveColour( pcView, os::STYLE_BACKGROUND, nState & ( STATE_DISABLED | STATE_INACTIVE_WINDOW ), cBackground );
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

void DefaultControlLook::DrawIconItem( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// A rounded highlight round the icon and its label: the selection colour
	// (the quieter pair without the focus), a light wash of the text colour
	// on hover.  The keyboard's item gets the focus ring
	const bool bSelected = ( nState & STATE_SELECTED ) != 0;
	const bool bHover = ( nState & STATE_HOVER ) != 0 && !( nState & STATE_DISABLED );
	const int nRadius = GetCornerRadius( pcView ) + 2;

	if( bSelected || bHover )
	{
		Colour cFillColour;
		if( bSelected )
		{
			Colour cText;
			uint32 nSelState = nState;
			if( !( nState & STATE_FOCUSED ) )
				nSelState |= STATE_INACTIVE_WINDOW;
			GetSelectionColours( pcView, nSelState, cFillColour, cText );
			if( nState & STATE_DISABLED )
			{
				Colour cNormal( Colour::COL_NORMAL );
				Blend( cFillColour, cFillColour, cNormal, 0.5 );
			}
			else if( bHover )
				Shade( cFillColour, cFillColour, IsDarkMode() ? 1.08 : 0.96 );
		}
		else
		{
			Colour cNormal( Colour::COL_NORMAL );
			Colour cText( Colour::COL_TEXT );
			Blend( cFillColour, cNormal, cText, 0.06 );
		}
		Shape cShape;
		cShape.RoundRectangle( cRect, nRadius );
		FillStyleSolid cFill( cFillColour );
		cGraphics.SetFillStyle( cFill );
		cGraphics.FillShape( cShape );
	}

	if( ( nState & STATE_FOCUSED ) && ( nState & STATE_ACTIVE ) )
	{
		os::Rect cRing = cRect;
		cRing.Resize( -2.0f, -2.0f, 2.0f, 2.0f );
		DrawFocusRing( cGraphics, pcView, cRing, nState & ~STATE_ACTIVE );
	}
}

void DefaultControlLook::DrawSelectionMarquee( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// The accent, see-through, with a solid edge
	Colour cAccent, cOnAccent;
	GetAccentColours( nState, cAccent, cOnAccent );
	os::Rect cBox = cRect;
	cBox.Floor();
	if( !cBox.IsValid() )
		return;

	// See-through over what is already drawn (a Graphics starts with
	// OPERATOR_SOURCE, which would replace it)
	const eOperator eOld = cGraphics.GetOperator();
	cGraphics.SetOperator( OPERATOR_OVER );

	Colour cWash = cAccent;
	cWash.m_nAlpha = 0.18;
	Shape cFillShape;
	cFillShape.Rectangle( cBox );
	FillStyleSolid cFill( cWash );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillShape( cFillShape );

	Colour cEdge = cAccent;
	cEdge.m_nAlpha = 0.8;
	os::Rect cLine = cBox;
	cLine.Resize( 0.5f, 0.5f, -0.5f, -0.5f );
	Shape cEdgeShape;
	cEdgeShape.Rectangle( cLine );
	PenStyle cPen( cEdge, 1.0 );
	cGraphics.SetPen( cPen );
	cGraphics.DrawShape( cEdgeShape );
	cGraphics.SetOperator( eOld );
}

void DefaultControlLook::DrawColourSwatch( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, const Colour& cColour, uint32 nState )
{
	// A rounded sample with a hairline edge; a see-through colour shows a
	// checkerboard under it
	os::Rect cBox = cRect;
	cBox.Floor();
	if( !cBox.IsValid() )
		return;
	const int nRadius = GetCornerRadius( pcView );
	Shape cShape;
	cShape.RoundRectangle( cBox, nRadius );

	if( cColour.m_nAlpha < 1.0 )
	{
		FillStyleSolid cLight( Colour( 1.0, 1.0, 1.0 ) );
		cGraphics.SetFillStyle( cLight );
		cGraphics.FillShape( cShape );
		FillStyleSolid cDark( Colour( 0.8, 0.8, 0.8 ) );
		cGraphics.SetFillStyle( cDark );
		const float vCell = 6.0f;
		for( float y = cBox.top; y <= cBox.bottom; y += vCell )
			for( float x = cBox.left + ( int( ( y - cBox.top ) / vCell ) % 2 ) * vCell; x <= cBox.right; x += vCell * 2.0f )
			{
				os::Rect cCell( x, y, std::min( x + vCell - 1.0f, cBox.right ), std::min( y + vCell - 1.0f, cBox.bottom ) );
				Shape cCellShape;
				cCellShape.Rectangle( cCell );
				cGraphics.FillShape( cCellShape );
			}
	}

	Colour cFillColour = cColour;
	if( nState & STATE_DISABLED )
	{
		Colour cNormal( Colour::COL_NORMAL );
		Blend( cFillColour, cFillColour, cNormal, 0.55 );
		cFillColour.m_nAlpha = cColour.m_nAlpha;
	}
	FillStyleSolid cFill( cFillColour );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillShape( cShape );

	Colour cEdge;
	GetLineColour( cEdge, ( nState & STATE_HOVER ) ? 1.0 : 0.8 );
	os::Rect cLine = cBox;
	cLine.Resize( 0.5f, 0.5f, -0.5f, -0.5f );
	Shape cEdgeShape;
	cEdgeShape.RoundRectangle( cLine, nRadius );
	PenStyle cPen( cEdge, 1.0 );
	cGraphics.SetPen( cPen );
	cGraphics.DrawShape( cEdgeShape );

	if( nState & STATE_FOCUSED )
	{
		os::Rect cRing = cBox;
		cRing.Resize( -3.0f, -3.0f, 3.0f, 3.0f );
		DrawFocusRing( cGraphics, pcView, cRing, nState );
	}
}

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
	{
		// 3 points unless the view has a radius of its own
		float avRadii[4] = { 3.0f, 3.0f, 3.0f, 3.0f };
		if( pcView != NULL && pcView->HasStyle() )
		{
			const os::Rect cSquare( x, y, x + s - 1.0f, y + s - 1.0f );
			float avOwn[4];
			GetCornerRadii( pcView, cSquare, avOwn );
			for( int i = 0; i < 4; ++i )
				if( pcView->GetCornerRadius( os::view_corner( i ) ) != os::RADIUS_THEME )
					avRadii[i] = avOwn[i];
		}
		RoundRect( cShape, cBox, avRadii );
	}

	// Levels from the control's os::StateFader: the accent fades in as it
	// turns on, hover fades; pressed is at once.  A tri-state box's mixed
	// state is on, with no fade of its own
	const float vOn = ( nState & STATE_PARTIAL ) ? 1.0f : StateLevel( pcView, nState, STATE_CHECKED );
	const float vHover = bDisabled ? 0.0f : StateLevel( pcView, nState, STATE_HOVER );
	const bool bPressed = !bDisabled && ( nState & STATE_ACTIVE );

	// Off: a hole like a text field, the text background with a line
	// border, the accent border on hover
	Colour cNormal( Colour::COL_NORMAL );
	Colour cOffFill( Colour::COL_TEXT_BACKGROUND );
	// The style's box colour for off (its checked colour is the on fill)
	const uint32 nOffStyled = ResolveColour( pcView, os::STYLE_BACKGROUND, nState & ~( STATE_CHECKED | STATE_PARTIAL ), cOffFill );
	if( bDisabled && !( nOffStyled & STYLED_DISABLED ) )
		Blend( cOffFill, cOffFill, cNormal, 0.6 );
	else if( bPressed && !( nOffStyled & STYLED_PRESSED ) )
	{
		Colour cText( Colour::COL_TEXT );
		Blend( cOffFill, cOffFill, cText, 0.1 );
	}
	Colour cOffBorder, cAccent, cOn;
	GetLineColour( cOffBorder, bDisabled ? 0.45 : 1.0 );
	if( !bDisabled )		// a little towards the text, so an empty box isn't faint
		Blend( cOffBorder, cOffBorder, Colour( Colour::COL_TEXT ), IsDarkMode() ? 0.25 : 0.1 );
	GetAccentColours( nState, cAccent, cOn );
	// The style's checked background is the on colour (and its hover border)
	Colour cStyleOn;
	if( pcView != NULL && pcView->HasStyle() && GetStyleColour( pcView, os::STYLE_BACKGROUND, os::STYLE_CHECKED, cStyleOn ) )
		cAccent = cStyleOn;
	Blend( cOffBorder, cOffBorder, cAccent, vHover );
	ResolveColour( pcView, os::STYLE_BORDER, nState & ~( STATE_CHECKED | STATE_PARTIAL ), cOffBorder );

	// On: the accent, lighter on hover, deeper while pressed
	Colour cOnFill, cOnBorder;
	cOnFill = cAccent;
	if( bPressed )
		Shade( cOnFill, cOnFill, 0.85 );
	else if( vHover > 0.0f )
		Shade( cOnFill, cOnFill, 1.0 + 0.1 * vHover );
	Shade( cOnBorder, cOnFill, 0.85 );

	Colour cFillColour, cBorder;
	Blend( cFillColour, cOffFill, cOnFill, vOn );
	Blend( cBorder, cOffBorder, cOnBorder, vOn );
	FillStyleSolid cFill( cFillColour );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillShape( cShape );

	// Sunk in while off: the field's shadow inside the top, fading out as
	// the accent comes in
	const double vInsetAlpha = GetThemeControlValue( "inset_alpha", IsDarkMode() ? 0.35f : 0.12f ) * ( 1.0 - vOn ) * ( bDisabled ? 0.4 : 1.0 );
	if( vInsetAlpha > 0.01 && s > 8.0f )
	{
		const float vIn = bRound ? s * 0.3f : 3.0f;
		Colour cInset( 0.0, 0.0, 0.0, vInsetAlpha );
		Shape cLine;
		cLine.MoveTo( os::Point( x + vIn, y + 1.5f ) );
		cLine.LineTo( os::Point( x + s - vIn, y + 1.5f ) );
		PenStyle cInsetPen( cInset, 1.0 );
		cGraphics.PushState();
		cGraphics.SetOperator( OPERATOR_OVER );
		cGraphics.SetPen( cInsetPen );
		cGraphics.DrawShape( cLine );
		cGraphics.PopState();
	}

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

void DefaultControlLook::DrawScheduleGrid( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, float vMidnightY, float vHourHeight, int nSlotMinutes, uint32 nState )
{
	// The hours in the line colour, the slots between them fainter and dashed
	Colour cHour, cSlot;
	GetLineColour( cHour, ( nState & STATE_DISABLED ) ? 0.35 : 0.55 );
	GetLineColour( cSlot, ( nState & STATE_DISABLED ) ? 0.15 : 0.25 );
	const int nSlots = nSlotMinutes > 0 && nSlotMinutes < 60 ? 60 / nSlotMinutes : 1;
	for( int h = 0; h < 24; ++h )
	{
		for( int i = 0; i < nSlots; ++i )
		{
			const float y = floor( vMidnightY + h * vHourHeight + i * vHourHeight / nSlots ) + 0.5f;
			if( y < cRect.top || y > cRect.bottom + 1.0f )
				continue;
			PenStyle cPen( i == 0 ? cHour : cSlot, 1.0 );
			cGraphics.SetPen( cPen );
			if( i == 0 )
				cGraphics.DrawLine( os::Point( cRect.left - 6.0f, y ), os::Point( cRect.right, y ) );
			else
				for( float x = cRect.left; x < cRect.right; x += 6.0f )
					cGraphics.DrawLine( os::Point( x, y ), os::Point( std::min( x + 3.0f, cRect.right ), y ) );
		}
	}
	// The edge between the hours' labels and the day
	PenStyle cPen( cHour, 1.0 );
	cGraphics.SetPen( cPen );
	const float vTop = std::max( cRect.top, vMidnightY ), vBottom = std::min( cRect.bottom + 1.0f, vMidnightY + 24.0f * vHourHeight );
	cGraphics.DrawLine( os::Point( cRect.left + 0.5f, vTop ), os::Point( cRect.left + 0.5f, vBottom ) );
}

void DefaultControlLook::DrawEventBlock( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, const Colour& cColour, const os::String& cTitle, const os::String& cTime, uint32 nState )
{
	// A tint of the event's colour with a solid bar down its left edge;
	// selected, the colour itself
	os::Rect cBox = cRect;
	cBox.Floor();
	if( !cBox.IsValid() )
		return;
	const bool bSelected = nState & STATE_SELECTED;
	const bool bDisabled = nState & STATE_DISABLED;
	const int nRadius = std::min( GetCornerRadius( pcView ), int( std::min( cBox.Width(), cBox.Height() ) / 2 ) );
	Colour cBase( Colour::COL_NORMAL );
	Colour cAccent = cColour;
	cAccent.m_nAlpha = 1.0;
	if( bDisabled )
		Blend( cAccent, cAccent, cBase, 0.55 );

	Colour cFillColour;
	if( bSelected )
		cFillColour = cAccent;
	else
		Blend( cFillColour, cAccent, cBase, IsDarkMode() ? ( ( nState & STATE_HOVER ) ? 0.55 : 0.65 ) : ( ( nState & STATE_HOVER ) ? 0.68 : 0.78 ) );
	Shape cShape;
	cShape.RoundRectangle( cBox, nRadius );
	FillStyleSolid cFill( cFillColour );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillShape( cShape );

	if( !bSelected )
	{
		cGraphics.PushState();
		cGraphics.SetClip( cShape );
		FillStyleSolid cBar( cAccent );
		cGraphics.SetFillStyle( cBar );
		cGraphics.FillRectangle( os::Rect( cBox.left, cBox.top, cBox.left + 2.0f, cBox.bottom ) );
		cGraphics.PopState();
	}

	// On the colour, white or black, whichever reads; on the tint, the text colour
	Colour cText( Colour::COL_TEXT );
	if( bSelected )
	{
		const double vLuma = 0.299 * cAccent.m_nRed + 0.587 * cAccent.m_nGreen + 0.114 * cAccent.m_nBlue;
		cText = vLuma > 0.6 ? Colour( 0.0, 0.0, 0.0 ) : Colour( 1.0, 1.0, 1.0 );
	}
	else if( bDisabled )
		Blend( cText, cText, cBase, 0.55 );

	os::Rect cTextBox = cBox;
	cTextBox.Resize( 6.0f, 1.0f, -4.0f, -1.0f );
	if( cTextBox.IsValid() )
	{
		GFont cFont;
		cFont.SetWeight( FONT_WEIGHT_SEMIBOLD );
		TextLayout cLayout;
		cLayout.SetFont( cFont );
		cLayout.SetText( cTitle );
		cLayout.SetEllipsize( TEXTLAYOUT_ELLIPSIZE_END );
		cLayout.SetSingleParagraphMode( true );
		os::font_height sHeight;
		graphics::GetFontHeight( cFont, &sHeight );
		const float vLine = ceil( sHeight.ascender + sHeight.descender + sHeight.line_gap );
		const bool bTwoLines = !cTime.empty() && cTextBox.Height() + 1.0f >= vLine * 2.0f;
		PenStyle cPen( cText );
		cGraphics.SetPen( cPen );
		// One line of title: at the top of a tall block, in the middle of a
		// short one
		os::Rect cTitleBox = cTextBox;
		if( cTitleBox.Height() + 1.0f > vLine * 1.5f )
		{
			cTitleBox.top += 2.0f;
			cTitleBox.bottom = cTitleBox.top + vLine - 1.0f;
		}
		cLayout.SetVertAlignment( TEXTLAYOUT_ALIGN_MIDDLE );
		cGraphics.DrawTextLayout( cTitleBox, cLayout );
		if( bTwoLines )
		{
			GFont cSmall;
			cSmall.SetSize( std::max( 6, int( cSmall.GetSize() * 0.85 ) ) );
			TextLayout cTimeLayout;
			cTimeLayout.SetFont( cSmall );
			cTimeLayout.SetText( cTime );
			cTimeLayout.SetEllipsize( TEXTLAYOUT_ELLIPSIZE_END );
			cTimeLayout.SetSingleParagraphMode( true );
			cTimeLayout.SetVertAlignment( TEXTLAYOUT_ALIGN_TOP );
			Colour cFaint = cText;
			cFaint.m_nAlpha = 0.75;
			PenStyle cTimePen( cFaint );
			cGraphics.SetPen( cTimePen );
			cGraphics.DrawTextLayout( os::Rect( cTextBox.left, cTitleBox.bottom + 1.0f, cTextBox.right, std::min( cTextBox.bottom, cTitleBox.bottom + vLine ) ), cTimeLayout );
		}
	}

	if( ( nState & STATE_FOCUSED ) && bSelected )
	{
		os::Rect cRing = cBox;
		cRing.Resize( -2.0f, -2.0f, 2.0f, 2.0f );
		DrawFocusRing( cGraphics, pcView, cRing, nState );
	}
}

void DefaultControlLook::DrawNowLine( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// A red line with a dot where it meets the hours
	Colour cRed( 0.88, 0.22, 0.2 );
	if( nState & STATE_DISABLED )
	{
		Colour cBase( Colour::COL_NORMAL );
		Blend( cRed, cRed, cBase, 0.5 );
	}
	PenStyle cPen( cRed, 1.5 );
	cGraphics.SetPen( cPen );
	cGraphics.DrawLine( os::Point( cRect.left, cRect.top ), os::Point( cRect.right, cRect.top ) );
	Shape cDot;
	cDot.Arc( os::Point( cRect.left, cRect.top ), 4.0, 0.0, 2.0 * M_PI );
	FillStyleSolid cFill( cRed );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillShape( cDot );
}

// The colour of a menu's marks and arrows: the menu's text, the accent's
// text on a highlighted item, faded when disabled
static Colour menu_glyph_colour( DefaultControlLook* pcLook, uint32 nState )
{
	Colour cColour( Colour::COL_MENU_TEXT );
	if( ( nState & ControlLook::STATE_SELECTED ) && !( nState & ControlLook::STATE_DISABLED ) )
	{
		Colour cAccent;
		pcLook->GetAccentColours( nState, cAccent, cColour );
	}
	else if( nState & ControlLook::STATE_DISABLED )
	{
		const Colour cBase( Colour::COL_MENU_BACKGROUND );
		cColour.m_nRed = cColour.m_nRed * 0.45 + cBase.m_nRed * 0.55;
		cColour.m_nGreen = cColour.m_nGreen * 0.45 + cBase.m_nGreen * 0.55;
		cColour.m_nBlue = cColour.m_nBlue * 0.45 + cBase.m_nBlue * 0.55;
	}
	return cColour;
}

void DefaultControlLook::DrawMenuMark( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, MenuMark eMark, uint32 nState )
{
	// No box: a tick, or a dot for the chosen one of a group, as the
	// menu's text is drawn.  Nothing when it is off
	if( !( nState & STATE_CHECKED ) )
		return;
	const Colour cColour = menu_glyph_colour( this, nState );
	const float vSize = std::min( cRect.Width(), cRect.Height() ) + 1.0f;
	const float cx = cRect.left + ( cRect.Width() + 1.0f ) / 2.0f;
	const float cy = cRect.top + ( cRect.Height() + 1.0f ) / 2.0f;
	if( eMark == MENU_MARK_RADIO )
	{
		Shape cDot;
		cDot.Arc( os::Point( cx, cy ), std::max( 2.5f, vSize * 0.2f ), 0.0, 2.0 * M_PI );
		FillStyleSolid cFill( cColour );
		cGraphics.SetFillStyle( cFill );
		cGraphics.FillShape( cDot );
		return;
	}
	const float s = vSize * 0.32f;
	Shape cTick;
	cTick.MoveTo( os::Point( cx - s, cy + s * 0.05f ) );
	cTick.LineTo( os::Point( cx - s * 0.3f, cy + s * 0.7f ) );
	cTick.LineTo( os::Point( cx + s, cy - s * 0.65f ) );
	PenStyle cPen( cColour, 1.75 );
	cPen.SetLineCap( LINE_CAP_ROUND );
	cPen.SetLineJoin( LINE_JOIN_ROUND );
	cGraphics.SetPen( cPen );
	cGraphics.DrawShape( cTick );
}

void DefaultControlLook::DrawMenuArrow( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	// A chevron, as the menu's text is drawn
	const Colour cColour = menu_glyph_colour( this, nState );
	const float cx = floor( cRect.left + ( cRect.Width() + 1.0f ) / 2.0f ) + 0.5f;
	const float cy = floor( cRect.top + ( cRect.Height() + 1.0f ) / 2.0f ) + 0.5f;
	Shape cChevron;
	cChevron.MoveTo( os::Point( cx - 2.0f, cy - 4.0f ) );
	cChevron.LineTo( os::Point( cx + 2.0f, cy ) );
	cChevron.LineTo( os::Point( cx - 2.0f, cy + 4.0f ) );
	PenStyle cPen( cColour, 1.5 );
	cPen.SetLineCap( LINE_CAP_ROUND );
	cPen.SetLineJoin( LINE_JOIN_ROUND );
	cGraphics.SetPen( cPen );
	cGraphics.DrawShape( cChevron );
}

float DefaultControlLook::GetMenuCornerRadius( os::View* pcView )
{
	return GetCornerRadius( pcView ) + 2.0f;
}

// ---------------------------------------------------------------------------
// Toasts and the on-screen display
// ---------------------------------------------------------------------------

void DefaultControlLook::GetToastColour( ToastKind eKind, Colour& cColour )
{
	switch( eKind )
	{
		case TOAST_SUCCESS:
			if( !GetThemeControlColour( "success", cColour ) )
				cColour = Colour( 0.18, 0.64, 0.36 );	// a green
			break;
		case TOAST_WARNING:
			if( !GetThemeControlColour( "warning", cColour ) )
				cColour = Colour( 0.957, 0.627, 0.059 );	// #f4a00f
			break;
		case TOAST_ERROR:
			GetErrorColour( cColour );
			break;
		case TOAST_INFO:
		default:
			cColour = Colour( 0.2, 0.52, 0.86 );		// a blue, as the info alert
			break;
	}
}

// A rectangle with circular corners of vRadius (Shape::RoundRectangle()'s
// corners are tighter than their radius)
static void arc_rect( Shape& cShape, double l, double t, double r, double b, double vRadius )
{
	vRadius = std::min( vRadius, std::min( r - l, b - t ) / 2.0 );
	cShape.MoveTo( os::Point( l + vRadius, t ) );
	cShape.LineTo( os::Point( r - vRadius, t ) );
	cShape.Arc( os::Point( r - vRadius, t + vRadius ), vRadius, -M_PI / 2.0, 0.0 );
	cShape.LineTo( os::Point( r, b - vRadius ) );
	cShape.Arc( os::Point( r - vRadius, b - vRadius ), vRadius, 0.0, M_PI / 2.0 );
	cShape.LineTo( os::Point( l + vRadius, b ) );
	cShape.Arc( os::Point( l + vRadius, b - vRadius ), vRadius, M_PI / 2.0, M_PI );
	cShape.LineTo( os::Point( l, t + vRadius ) );
	cShape.Arc( os::Point( l + vRadius, t + vRadius ), vRadius, M_PI, 1.5 * M_PI );
	cShape.CloseShape();
}

void DefaultControlLook::ToastPath( Shape& cShape, os::View* pcView, const os::Rect& cFrame )
{
	// A rounded card; the hairline on the outer pixels
	arc_rect( cShape, cFrame.left + 0.5, cFrame.top + 0.5, cFrame.right + 0.5, cFrame.bottom + 0.5, GetCornerRadius( pcView ) + 4 );
}

void DefaultControlLook::DrawToast( Graphics& cGraphics, os::View* pcView, const os::Rect& cFrame, ToastKind eKind, uint32 nState )
{
	// A card in the window's colour lifted towards the text (deeper while
	// the pointer is on it), its hairline, and a short bar of the kind's
	// colour down the left
	Colour cNormal( Colour::COL_NORMAL );
	Colour cText( Colour::COL_TEXT );
	Colour cCard;
	Blend( cCard, cNormal, cText, ( nState & STATE_HOVER ) ? 0.07 : 0.04 );
	Colour cLine;
	GetLineColour( cLine, 0.8 );
	Shape cShape;
	ToastPath( cShape, pcView, cFrame );
	FillStyleSolid cFill( cCard );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillShape( cShape );
	PenStyle cPen( cLine, 1.0 );
	cGraphics.SetPen( cPen );
	cGraphics.DrawShape( cShape );

	Colour cKind;
	GetToastColour( eKind, cKind );
	const float vInset = GetCornerRadius( pcView ) + 4.0f;
	os::Rect cBar( cFrame.left + 4.0f, cFrame.top + vInset, cFrame.left + 6.0f, cFrame.bottom - vInset );
	if( cBar.IsValid() )
	{
		Shape cBarShape;
		cBarShape.RoundRectangle( os::Rect( cBar.left, cBar.top, cBar.right + 1.0f, cBar.bottom + 1.0f ), 1.5 );
		FillStyleSolid cBarFill( cKind );
		cGraphics.SetFillStyle( cBarFill );
		cGraphics.FillShape( cBarShape );
	}
}

os::Rect DefaultControlLook::GetToastInsets( os::View* pcView )
{
	return( os::Rect( 16.0f, 12.0f, 12.0f, 12.0f ) );
}

void DefaultControlLook::DrawToastIcon( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, ToastKind eKind, uint32 nState )
{
	if( eKind != TOAST_SUCCESS )
	{
		ControlLook::DrawToastIcon( cGraphics, pcView, cRect, eKind, nState );
		return;
	}
	// The theme's glyph, else a green disc with a white check
	Colour cColour;
	GetToastColour( TOAST_SUCCESS, cColour );
	if( DrawThemeGlyph( cGraphics, "alert-success", cRect, cColour ) )
		return;
	const float s = floor( std::min( cRect.Width(), cRect.Height() ) + 1.0f );
	const float x = cRect.left + ( cRect.Width() + 1.0f - s ) / 2.0f;
	const float y = cRect.top + ( cRect.Height() + 1.0f - s ) / 2.0f;
	Shape cDisc;
	cDisc.Arc( os::Point( x + s / 2.0f, y + s / 2.0f ), s / 2.0f, 0.0, 2.0 * M_PI );
	cDisc.CloseShape();
	FillStyleSolid cFill( cColour );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillShape( cDisc );
	Shape cCheck;
	cCheck.MoveTo( os::Point( x + s * 0.3f, y + s * 0.52f ) );
	cCheck.LineTo( os::Point( x + s * 0.44f, y + s * 0.66f ) );
	cCheck.LineTo( os::Point( x + s * 0.71f, y + s * 0.37f ) );
	PenStyle cPen( Colour( 1.0, 1.0, 1.0 ), std::max( 2.0, s * 0.1 ) );
	cPen.SetLineCap( LINE_CAP_ROUND );
	cPen.SetLineJoin( LINE_JOIN_ROUND );
	cGraphics.SetPen( cPen );
	cGraphics.DrawShape( cCheck );
}

void DefaultControlLook::OSDPath( Shape& cShape, os::View* pcView, const os::Rect& cFrame )
{
	arc_rect( cShape, cFrame.left + 0.5, cFrame.top + 0.5, cFrame.right + 0.5, cFrame.bottom + 0.5, GetCornerRadius( pcView ) + 12 );
}

void DefaultControlLook::DrawOSD( Graphics& cGraphics, os::View* pcView, const os::Rect& cFrame, uint32 nState )
{
	// A larger, rounder card than a toast's, a shade further from the
	// window's colour so it reads over anything
	Colour cNormal( Colour::COL_NORMAL );
	Colour cText( Colour::COL_TEXT );
	Colour cCard;
	Blend( cCard, cNormal, cText, 0.06 );
	Colour cLine;
	GetLineColour( cLine, 0.8 );
	Shape cShape;
	OSDPath( cShape, pcView, cFrame );
	FillStyleSolid cFill( cCard );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillShape( cShape );
	PenStyle cPen( cLine, 1.0 );
	cGraphics.SetPen( cPen );
	cGraphics.DrawShape( cShape );
}

os::Rect DefaultControlLook::GetOSDInsets( os::View* pcView )
{
	return( os::Rect( 22.0f, 20.0f, 22.0f, 20.0f ) );
}

void DefaultControlLook::DrawOSDLevel( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, float vLevel, int nSegments, uint32 nState )
{
	vLevel = std::max( 0.0f, std::min( 1.0f, vLevel ) );
	if( nSegments <= 0 )
	{
		// A progress bar's trough and its done part
		DrawProgressTrough( cGraphics, pcView, cRect, nState );
		os::Rect cTrough = cRect;
		cTrough.right += 1.0f;
		cTrough.bottom += 1.0f;
		if( vLevel > 0.0f )
		{
			os::Rect cDone = cTrough;
			cDone.right = cDone.left + floor( ( cTrough.Width() ) * vLevel + 0.5f );
			if( cDone.right - cDone.left < cTrough.Height() )
				cDone.right = cDone.left + cTrough.Height();	// round, not a sliver
			FillProgress( cGraphics, cTrough, cDone, nState );
		}
		return;
	}
	// Blocks with a gap between them, lit up to the level
	const float vGap = 2.0f;
	const float vTotal = cRect.Width() + 1.0f;
	const float vBlock = ( vTotal - vGap * ( nSegments - 1 ) ) / nSegments;
	if( vBlock < 1.0f )
	{
		DrawOSDLevel( cGraphics, pcView, cRect, vLevel, 0, nState );
		return;
	}
	const int nLit = int( floor( vLevel * nSegments + 0.5f ) );
	Colour cNormal( Colour::COL_NORMAL );
	Colour cText( Colour::COL_TEXT );
	Colour cOff;
	Blend( cOff, cNormal, cText, 0.13 );
	Colour cAccent, cOn;
	GetAccentColours( nState, cAccent, cOn );
	const float vRadius = std::min( 2.0f, vBlock / 2.0f );
	for( int i = 0; i < nSegments; ++i )
	{
		const float vLeft = floor( cRect.left + i * ( vBlock + vGap ) );
		const float vRight = floor( cRect.left + i * ( vBlock + vGap ) + vBlock );
		Shape cBlock;
		cBlock.RoundRectangle( os::Rect( vLeft, cRect.top, vRight, cRect.bottom + 1.0f ), vRadius );
		FillStyleSolid cFill( i < nLit ? cAccent : cOff );
		cGraphics.SetFillStyle( cFill );
		cGraphics.FillShape( cBlock );
	}
}

// ---------------------------------------------------------------------------
// Switches
// ---------------------------------------------------------------------------

os::Point DefaultControlLook::GetSwitchSize( os::View* pcView, bool bSmall )
{
	return bSmall ? os::Point( 28.0f, 16.0f ) : os::Point( 38.0f, 22.0f );
}

void DefaultControlLook::DrawSwitch( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, float vPosition, uint32 nState )
{
	// A pill-shaped track, the trough's colour when off and the accent
	// when on (blended as the thumb slides), and a white round thumb
	const bool bDisabled = ( nState & STATE_DISABLED ) != 0;
	const bool bHover = ( nState & STATE_HOVER ) != 0 && !bDisabled;
	vPosition = std::max( 0.0f, std::min( 1.0f, vPosition ) );

	const double l = cRect.left, t = cRect.top;
	const double w = cRect.Width() + 1.0, h = cRect.Height() + 1.0;
	if( w <= 2.0 || h <= 2.0 )
		return;
	const double r = h / 2.0;

	Colour cNormal( Colour::COL_NORMAL );
	Colour cText( Colour::COL_TEXT );
	Colour cOff;
	Blend( cOff, cNormal, cText, bDisabled ? 0.1 : ( bHover ? 0.26 : 0.2 ) );
	Colour cAccent, cOnText;
	GetAccentColours( nState, cAccent, cOnText );
	if( bHover )
		Shade( cAccent, cAccent, 1.08 );
	if( !bDisabled && ( nState & STATE_ACTIVE ) )
	{
		Shade( cAccent, cAccent, 0.9 );
		Blend( cOff, cOff, cText, 0.06 );
	}
	Colour cTrack;
	Blend( cTrack, cOff, cAccent, vPosition );

	Shape cPill;
	cPill.MoveTo( os::Point( l + r, t ) );
	cPill.LineTo( os::Point( l + w - r, t ) );
	cPill.Arc( os::Point( l + w - r, t + r ), r, -M_PI / 2.0, M_PI / 2.0 );
	cPill.LineTo( os::Point( l + r, t + h ) );
	cPill.Arc( os::Point( l + r, t + r ), r, M_PI / 2.0, 1.5 * M_PI );
	cPill.CloseShape();
	FillStyleSolid cFill( cTrack );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillShape( cPill );

	// The thumb, inset 2 from the track, with a faint edge
	const double vInset = std::max( 2.0, floor( h * 0.1 ) );
	const double vThumbR = r - vInset;
	const double vCx = l + r + ( w - 2.0 * r ) * vPosition;
	const double vCy = t + r;
	Colour cThumb( 1.0, 1.0, 1.0 );
	if( bDisabled )
		Blend( cThumb, cThumb, cNormal, 0.4 );
	Shape cShadow;
	cShadow.Arc( os::Point( vCx, vCy + 0.75 ), vThumbR + 0.25, 0.0, 2.0 * M_PI );
	cShadow.CloseShape();
	FillStyleSolid cShadowFill( Colour( 0.0, 0.0, 0.0, bDisabled ? 0.08 : 0.18 ) );
	cGraphics.PushState();
	cGraphics.SetOperator( OPERATOR_OVER );
	cGraphics.SetFillStyle( cShadowFill );
	cGraphics.FillShape( cShadow );
	cGraphics.PopState();
	Shape cKnob;
	cKnob.Arc( os::Point( vCx, vCy ), vThumbR, 0.0, 2.0 * M_PI );
	cKnob.CloseShape();
	FillStyleSolid cKnobFill( cThumb );
	cGraphics.SetFillStyle( cKnobFill );
	cGraphics.FillShape( cKnob );

	if( ( nState & STATE_FOCUSED ) && !bDisabled )
	{
		// A ring outside the track, its shape
		Shape cRing;
		const double g = 2.5;
		cRing.MoveTo( os::Point( l + r, t - g ) );
		cRing.LineTo( os::Point( l + w - r, t - g ) );
		cRing.Arc( os::Point( l + w - r, t + r ), r + g, -M_PI / 2.0, M_PI / 2.0 );
		cRing.LineTo( os::Point( l + r, t + h + g ) );
		cRing.Arc( os::Point( l + r, t + r ), r + g, M_PI / 2.0, 1.5 * M_PI );
		cRing.CloseShape();
		Colour cFocus( Colour::COL_FOCUS );
		PenStyle cPen( cFocus, 1.5 );
		cGraphics.PushState();
		cGraphics.SetOperator( OPERATOR_OVER );
		cGraphics.SetPen( cPen );
		cGraphics.DrawShape( cRing );
		cGraphics.PopState();
	}
}
