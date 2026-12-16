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

#include <graphics/controllook.h>
#include <graphics/textmetrics.h>
#include <math.h>
#include <string.h>
#include <algorithm>
#include <graphics/defaultcontrollook.h>
#include <graphics/fillstyle.h>
#include <graphics/penstyle.h>
#include <graphics/shape.h>
#include <graphics/textlayout.h>
#include <util/locker.h>
#include <gui/view.h>
#include <gui/statefader.h>
#include <gui/vectorimage.h>
#include <graphics/svgimage.h>
#include <graphics/graphics.h>

using namespace graphics;

// The look in use (NULL until the first Get() or SetLook()), and the
// default look, created once and kept for the life of the application.
static ControlLook*	s_pcLook = NULL;
static ControlLook*	s_pcDefaultLook = NULL;
static os::Locker	s_cLookLock( "control_look_lock" );

ControlLook::ControlLook()
{
}

ControlLook::~ControlLook()
{
}

ControlLook* ControlLook::Get()
{
	os::AutoLocker cLock( &s_cLookLock );

	if( s_pcLook == NULL )
	{
		if( s_pcDefaultLook == NULL )
			s_pcDefaultLook = new DefaultControlLook();
		s_pcLook = s_pcDefaultLook;
	}
	return( s_pcLook );
}

void ControlLook::SetLook( ControlLook* pcLook )
{
	os::AutoLocker cLock( &s_cLookLock );

	s_pcLook = pcLook;	// NULL: Get() goes back to the default look
}

// The text field defaults: what a look written before these were added
// gets.  DefaultControlLook draws them properly.

os::Rect ControlLook::GetTextFieldContentRect( os::View* pcView, const os::Rect& cFrame, uint32 nState )
{
	os::Rect cContent = cFrame;
	if( !( nState & STATE_NO_FRAME ) )
	{
		const os::Rect cInsets = GetTextFieldInsets( pcView );
		cContent.Resize( cInsets.left, cInsets.top, -cInsets.right, -cInsets.bottom );
	}
	return( cContent );
}

void ControlLook::DrawCaret( Graphics& cGraphics, os::View* pcView, const os::Rect& cCaret, uint32 nState )
{
	Colour cText( Colour::COL_TEXT );
	FillStyleSolid cFill( cText );

	cGraphics.SetFillStyle( cFill );
	cGraphics.FillRectangle( os::Rect( cCaret.left, cCaret.top, cCaret.left + GetCaretWidth( pcView ) - 1.0f, cCaret.bottom ) );
}

float ControlLook::GetCaretWidth( os::View* pcView )
{
	return( 1.0f );
}

void ControlLook::GetSelectionColours( os::View* pcView, uint32 nState, Colour& cBackground, Colour& cText )
{
	cBackground = Colour( Colour::COL_SELECTION );
	cText = Colour( Colour::COL_SELECTION_TEXT );
}

void ControlLook::DrawFieldGlyph( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, FieldGlyph eGlyph, uint32 nState )
{
}

// The list defaults, for a look written before them

void ControlLook::DrawSectionHeader( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, const os::String& cTitle, uint32 nState )
{
	os::Rect cText = cRect;
	cText.left += 12.0f;
	DrawLabel( cGraphics, pcView, cText, cTitle, nState & STATE_DISABLED, TEXTLAYOUT_ALIGN_LEFT, TEXTLAYOUT_ALIGN_MIDDLE );
}

os::Point ControlLook::GetKeyCapSize( os::View* pcView, const os::String& cKeys )
{
	os::Point cText = MeasureText( cKeys, false );
	return( os::Point( ceil( cText.x ) + 12.0f, ceil( cText.y ) + 4.0f ) );
}

void ControlLook::DrawKeyCap( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, const os::String& cKeys, uint32 nState )
{
	DrawLabel( cGraphics, pcView, cRect, cKeys, nState & STATE_DISABLED, TEXTLAYOUT_ALIGN_CENTER, TEXTLAYOUT_ALIGN_MIDDLE );
}

void ControlLook::DrawGridTile( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	DrawListRow( cGraphics, pcView, cRect, 0, nState );
}

void ControlLook::DrawProgressBarBusy( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, float vPhase, os::orientation eOrientation, uint32 nState )
{
	DrawProgressBar( cGraphics, pcView, cRect, vPhase, eOrientation, nState );
}

os::Rect ControlLook::GetMenuItemPadding( os::View* pcView )
{
	return( os::Rect( 8.0f, 3.0f, 8.0f, 3.0f ) );
}

void ControlLook::DrawAlertIcon( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, AlertIcon eIcon, uint32 nState )
{
}

void ControlLook::DrawCalendarDay( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	DrawListRow( cGraphics, pcView, cRect, 0, nState );
}

float ControlLook::GetSplitterThickness( os::View* pcView )
{
	return( 6.0f );
}

float ControlLook::GetLayoutSpacing( os::View* pcView )
{
	return( 6.0f );
}

os::Rect ControlLook::GetLayoutBorders( os::View* pcView )
{
	return( os::Rect( 8.0f, 8.0f, 8.0f, 8.0f ) );
}

void ControlLook::DrawIconItem( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	DrawListRow( cGraphics, pcView, cRect, 0, nState );
}

void ControlLook::DrawSelectionMarquee( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	DrawFocusRing( cGraphics, pcView, cRect, nState );
}

void ControlLook::DrawColourSwatch( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, const Colour& cColour, uint32 nState )
{
	FillStyleSolid cFill( cColour );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillRectangle( cRect );
}

void ControlLook::DrawScheduleGrid( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, float vMidnightY, float vHourHeight, int nSlotMinutes, uint32 nState )
{
	PenStyle cPen( Colour( Colour::COL_SHADOW ), 1.0 );
	cGraphics.SetPen( cPen );
	for( int h = 0; h <= 24; ++h )
	{
		const float y = floor( vMidnightY + h * vHourHeight ) + 0.5f;
		if( y >= cRect.top && y <= cRect.bottom + 1.0f )
			cGraphics.DrawLine( os::Point( cRect.left, y ), os::Point( cRect.right, y ) );
	}
}

void ControlLook::DrawEventBlock( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, const Colour& cColour, const os::String& cTitle, const os::String& cTime, uint32 nState )
{
	FillStyleSolid cFill( cColour );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillRectangle( cRect );
	TextLayout cLayout;
	cLayout.SetText( cTitle );
	cLayout.SetSingleParagraphMode( true );
	cLayout.SetEllipsize( TEXTLAYOUT_ELLIPSIZE_END );
	os::Rect cText = cRect;
	cText.Resize( 4.0f, 2.0f, -4.0f, -2.0f );
	PenStyle cPen( Colour( Colour::COL_TEXT ) );
	cGraphics.SetPen( cPen );
	cGraphics.DrawTextLayout( cText, cLayout );
}

void ControlLook::DrawNowLine( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	PenStyle cPen( Colour( 0.86, 0.2, 0.18 ), 1.0 );
	cGraphics.SetPen( cPen );
	cGraphics.DrawLine( os::Point( cRect.left, cRect.top ), os::Point( cRect.right, cRect.top ) );
}

void ControlLook::DrawMenuMark( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, MenuMark eMark, uint32 nState )
{
	if( eMark == MENU_MARK_CHECK )
	{
		if( nState & STATE_CHECKED )
			DrawCheckBox( cGraphics, pcView, cRect, nState & ( STATE_CHECKED | STATE_DISABLED ) );
	}
	else
		DrawRadioButton( cGraphics, pcView, cRect, nState & ( STATE_CHECKED | STATE_DISABLED ) );
}

void ControlLook::DrawMenuArrow( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, uint32 nState )
{
	DrawArrow( cGraphics, pcView, cRect, ARROW_RIGHT, nState & STATE_DISABLED );
}

float ControlLook::GetMenuCornerRadius( os::View* pcView )
{
	return 0.0f;
}

void ControlLook::ToastPath( Shape& cShape, os::View* pcView, const os::Rect& cFrame )
{
	cShape.RoundRectangle( cFrame, 8 );
}

void ControlLook::DrawToast( Graphics& cGraphics, os::View* pcView, const os::Rect& cFrame, ToastKind eKind, uint32 nState )
{
	DrawToolTip( cGraphics, pcView, cFrame, nState );
}

os::Rect ControlLook::GetToastInsets( os::View* pcView )
{
	return( os::Rect( 12.0f, 10.0f, 12.0f, 10.0f ) );
}

void ControlLook::DrawToastIcon( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, ToastKind eKind, uint32 nState )
{
	AlertIcon eIcon = ALERT_ICON_INFO;
	if( eKind == TOAST_WARNING )
		eIcon = ALERT_ICON_WARNING;
	else if( eKind == TOAST_ERROR )
		eIcon = ALERT_ICON_ERROR;
	DrawAlertIcon( cGraphics, pcView, cRect, eIcon, nState );
}

void ControlLook::OSDPath( Shape& cShape, os::View* pcView, const os::Rect& cFrame )
{
	cShape.RoundRectangle( cFrame, 16 );
}

void ControlLook::DrawOSD( Graphics& cGraphics, os::View* pcView, const os::Rect& cFrame, uint32 nState )
{
	DrawToolTip( cGraphics, pcView, cFrame, nState );
}

os::Rect ControlLook::GetOSDInsets( os::View* pcView )
{
	return( os::Rect( 20.0f, 18.0f, 20.0f, 18.0f ) );
}

void ControlLook::DrawOSDLevel( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, float vLevel, int nSegments, uint32 nState )
{
	DrawProgressBar( cGraphics, pcView, cRect, vLevel, os::HORIZONTAL, nState );
}

os::Point ControlLook::GetSwitchSize( os::View* pcView, bool bSmall )
{
	return bSmall ? os::Point( 28.0f, 16.0f ) : os::Point( 36.0f, 20.0f );
}

void ControlLook::DrawSwitch( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, float vPosition, uint32 nState )
{
	DrawCheckBox( cGraphics, pcView, cRect, nState );
}

int ControlLook::GetAnimationDuration( os::animation_kind eKind )
{
	static const int anDurations[os::ANIM_KINDS] = { 180, 220, 200, 200, 200, 600, 420, 520, 260, 700, 600, 140,
		110, 150, 120, 120, 150, 150 };
	return ( eKind >= 0 && eKind < os::ANIM_KINDS ) ? anDurations[eKind] : 200;
}

Colour ControlLook::GetChartColour( os::View* pcView, int nIndex )
{
	static const double aavColours[][3] = {
		{ 1.00, 0.48, 0.24 },	// orange
		{ 0.98, 0.66, 0.15 },	// amber
		{ 0.26, 0.55, 0.92 },	// blue
		{ 0.30, 0.69, 0.31 },	// green
		{ 0.58, 0.40, 0.85 },	// purple
		{ 0.15, 0.65, 0.65 },	// teal
		{ 0.55, 0.55, 0.58 }	// grey
	};
	nIndex = nIndex < 0 ? 0 : nIndex % 8;
	if( nIndex == 0 )
		return Colour( Colour::COL_SELECTION );
	const double* pv = aavColours[nIndex - 1];
	return Colour( pv[0], pv[1], pv[2] );
}

Colour ControlLook::GetLevelColour( os::View* pcView, int nLevel )
{
	if( nLevel >= 2 )
		return Colour( 0.90, 0.26, 0.21 );
	if( nLevel == 1 )
		return Colour( 0.98, 0.66, 0.15 );
	return Colour( 0.30, 0.69, 0.31 );
}

os::ease::type ControlLook::GetAnimationEase( os::animation_kind eKind )
{
	switch( eKind )
	{
		case os::ANIM_PULSE:
		case os::ANIM_HIGHLIGHT:
			return os::ease::in_out_sine;
		case os::ANIM_SHAKE:
			return os::ease::linear;
		case os::ANIM_BOUNCE:
			return os::ease::out_quad;
		case os::ANIM_POP:
			return os::ease::out_back;
		case os::ANIM_HOVER_IN:
		case os::ANIM_HOVER_OUT:
		case os::ANIM_PRESS:
		case os::ANIM_FOCUS:
		case os::ANIM_ENABLE:
			return os::ease::out_quad;
		case os::ANIM_CHECK:
			return os::ease::in_out_quad;
		default:
			return os::ease::out_cubic;
	}
}


// ---------------------------------------------------------------
// Per-view style
// ---------------------------------------------------------------

static void colour_from( Colour& cColour, const os::Color32_s& sColour )
{
	cColour.m_nRed = sColour.red / 255.0;
	cColour.m_nGreen = sColour.green / 255.0;
	cColour.m_nBlue = sColour.blue / 255.0;
	cColour.m_nAlpha = sColour.alpha / 255.0;
}

bool ControlLook::GetStyleColour( os::View* pcView, os::style_role eRole, os::style_state eState, Colour& cColour )
{
	os::Color32_s sColour;
	if( pcView == NULL || !pcView->GetStyleColour( eRole, eState, &sColour ) )
		return( false );
	colour_from( cColour, sColour );
	return( true );
}

uint32 ControlLook::ResolveColour( os::View* pcView, os::style_role eRole, uint32 nState, Colour& cColour )
{
	if( pcView == NULL || !pcView->HasStyle() )
		return( 0 );

	uint32 nFound = 0;
	Colour cStyle;
	if( GetStyleColour( pcView, eRole, os::STYLE_NORMAL, cStyle ) )
	{
		cColour = cStyle;
		nFound |= STYLED_NORMAL;
	}
	// Later states win: pressed over hover, disabled over everything
	static const struct { uint32 nFlag; os::style_state eState; } asStates[] = {
		{ STATE_HOVER, os::STYLE_HOVER }, { STATE_FOCUSED, os::STYLE_FOCUSED },
		{ STATE_CHECKED, os::STYLE_CHECKED }, { STATE_ACTIVE, os::STYLE_PRESSED },
		{ STATE_DISABLED, os::STYLE_DISABLED }
	};
	for( size_t i = 0; i < sizeof( asStates ) / sizeof( asStates[0] ); ++i )
	{
		if( !GetStyleColour( pcView, eRole, asStates[i].eState, cStyle ) )
			continue;
		nFound |= 1 << asStates[i].eState;
		const double vLevel = os::StateFader::Level( pcView, asStates[i].nFlag, nState );
		if( vLevel <= 0.0 )
			continue;
		const double v = vLevel > 1.0 ? 1.0 : vLevel;
		cColour.m_nRed = cColour.m_nRed * ( 1.0 - v ) + cStyle.m_nRed * v;
		cColour.m_nGreen = cColour.m_nGreen * ( 1.0 - v ) + cStyle.m_nGreen * v;
		cColour.m_nBlue = cColour.m_nBlue * ( 1.0 - v ) + cStyle.m_nBlue * v;
		cColour.m_nAlpha = cColour.m_nAlpha * ( 1.0 - v ) + cStyle.m_nAlpha * v;
	}
	return( nFound );
}

float ControlLook::GetDefaultCornerRadius( os::View* pcView )
{
	return( 4.0f );
}

void ControlLook::GetCornerRadii( os::View* pcView, const os::Rect& cRect, float avRadii[4] )
{
	const float vPill = std::max( 0.0f, ( std::min( cRect.Width(), cRect.Height() ) + 1.0f ) / 2.0f );
	float vDefault = -1.0f;		// asked for once, if a corner needs it
	for( int i = 0; i < 4; ++i )
	{
		float v = pcView != NULL ? pcView->GetCornerRadius( os::view_corner( i ) ) : os::RADIUS_THEME;
		if( v == os::RADIUS_THEME )
		{
			if( vDefault == -1.0f )
				vDefault = GetDefaultCornerRadius( pcView );
			v = vDefault;
		}
		avRadii[i] = ( v == os::RADIUS_PILL ) ? vPill : std::max( 0.0f, v );
	}
}

bool ControlLook::LoadStyle( const os::String& cPath )
{
	return( false );
}

// ---------------------------------------------------------------
// Icons
// ---------------------------------------------------------------

SVGImage* ControlLook::FindIcon( const os::String& cName )
{
	if( cName.empty() || strchr( cName.c_str(), '/' ) != NULL )
		return( NULL );
	SVGImage* pcIcon = SVGImage::Load( os::String( "/system/config/themes/Pyro/icons/" ) + cName + ".svg" );
	if( pcIcon == NULL )
		pcIcon = SVGImage::Load( os::String( "/system/config/themes/Pyro/controls/" ) + cName + ".svg" );
	return( pcIcon );
}

void ControlLook::DrawIcon( Graphics& cGraphics, os::View* pcView, os::Image* pcIcon, const os::Rect& cRect, uint32 nState )
{
	if( pcIcon == NULL || !cRect.IsValid() )
		return;
	os::VectorImage* pcVector = dynamic_cast<os::VectorImage*>( pcIcon );
	if( pcVector != NULL )
	{
		Colour cTint( ( nState & STATE_ON_ACCENT ) ? Colour::COL_SELECTION_TEXT : Colour::COL_TEXT );
		if( ResolveColour( pcView, os::STYLE_ICON, nState, cTint ) == 0 )
			ResolveColour( pcView, os::STYLE_TEXT, nState, cTint );
		pcVector->Draw( cGraphics, cRect, &cTint, ( nState & STATE_DISABLED ) ? 0.4 : 1.0 );
		return;
	}
	os::BitmapImage* pcBitmapImage = dynamic_cast<os::BitmapImage*>( pcIcon );
	if( pcBitmapImage != NULL )
	{
		os::Bitmap* pcBitmap = pcBitmapImage->LockBitmap();
		if( pcBitmap != NULL )
			cGraphics.DrawBitmap( pcBitmap, pcBitmapImage->GetBounds(), cRect );
		pcBitmapImage->UnlockBitmap();
		return;
	}
	pcIcon->Draw( pcIcon->GetBounds(), cRect, cGraphics );
}

void ControlLook::DrawFieldIcon( Graphics& cGraphics, os::View* pcView, os::Image* pcIcon, const os::Rect& cRect, uint32 nState )
{
	DrawIcon( cGraphics, pcView, pcIcon, cRect, nState );
}

void ControlLook::DrawHoverShape( Graphics& cGraphics, os::View* pcView, const os::Rect& cShape, HoverShapeKind eShape,
				  SVGImage* pcShape, uint32 nState )
{
}

void ControlLook::DrawBusySpinner( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, float vPhase, uint32 nState )
{
}

void ControlLook::DrawButtonProgress( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, float vProgress,
				      ButtonProgressKind eKind, uint32 nState )
{
}

void ControlLook::DrawResultMark( Graphics& cGraphics, os::View* pcView, const os::Rect& cRect, bool bSuccess, uint32 nState )
{
}
