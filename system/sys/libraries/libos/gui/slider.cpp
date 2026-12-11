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

#include <stdio.h>
#include <math.h>
#include <algorithm>

#include <gui/slider.h>
#include <gui/font.h>
#include <util/message.h>
#include <util/shortcutkey.h>
#include <graphics/controllook.h>
#include <graphics/graphics.h>
#include <graphics/textmetrics.h>

#include <macros.h>

using namespace os;

static const HandlerId FIRST_SLIDER_HANDLER = 0x50000000;

// Room for ticks, and between the parts
static const float TICK_LENGTH = 5.0f;
static const float GAP = 3.0f;

class Slider::Private
{
public:
	Private() {
		m_vMin = 0.0f;
		m_vMax = 1.0f;
		m_vSmallStep = 0.05f;
		m_vBigStep = 0.1f;
		m_bTrack = false;
		m_bHover = false;
		m_bChanged = false;
		m_vSliderSize = 4.0f;
		m_nNumSteps = 0;
		m_nNextId = FIRST_SLIDER_HANDLER;
	}

	bool TicksBefore() const { return ( m_nTickFlags & TICKS_ABOVE ) && m_nTickFlags != TICKS_DISABLED && m_nNumTicks > 1; }
	bool TicksAfter() const { return ( m_nTickFlags & TICKS_BELOW ) && m_nTickFlags != TICKS_DISABLED && m_nNumTicks > 1; }
	bool HasLabels() const { return m_cMinLabel.size() > 0 || m_cMaxLabel.size() > 0; }

	String	m_cMinLabel;
	String	m_cMaxLabel;
	String	m_cProgressFormat;
	Color32_s	m_sSliderColor1;
	Color32_s	m_sSliderColor2;
	float	m_vSliderSize;
	int		m_nNumSteps;
	int		m_nNumTicks;
	uint32	m_nTickFlags;
	knob_mode	m_eKnobMode;
	float	m_vMin;
	float	m_vMax;
	float	m_vSmallStep;
	float	m_vBigStep;
	orientation	m_eOrientation;
	bool	m_bChanged;
	bool	m_bTrack;
	bool	m_bHover;
	Point	m_cHitPos;
	HandlerId m_nNextId;
	CallbackList<float, bool> m_cChangeHandlers;
};

static float line_height()
{
	os::font_height sHeight;
	graphics::GetFontHeight( &sHeight );
	return ceil( sHeight.ascender + sHeight.descender + sHeight.line_gap );
}

/* Transparent: no background of its own */
Slider::Slider( const Rect & cFrame, const String & cName, Message * pcMsg, uint32 nTickFlags, int nTickCount, knob_mode eKnobMode, orientation eOrientation, uint32 nResizeMask )
	: Control( cFrame, cName.c_str(), "", pcMsg, nResizeMask, WID_WILL_DRAW | WID_FULL_UPDATE_ON_RESIZE | WID_TRANSPARENT )
{
	m = new Private;
	m->m_eOrientation = eOrientation;
	m->m_eKnobMode = eKnobMode;
	m->m_nNumTicks = nTickCount;
	m->m_nTickFlags = nTickFlags;
	m->m_sSliderColor1 = get_default_color( COL_SELECTION );
	m->m_sSliderColor2 = get_default_color( COL_SCROLLBAR_BG );
	SetValue( m->m_vMin, false );
}

Slider::~Slider()
{
	delete m;
}

void Slider::FrameSized( const Point & cDelta )
{
	Invalidate();
	Flush();
}

Point Slider::GetPreferredSize( bool bLargest ) const
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	const Point cKnob = pcLook->GetSliderKnobSize( const_cast<Slider*>( this ), m->m_eOrientation );
	const float vLine = line_height();
	const float vTicks = TICK_LENGTH + GAP;

	float vThick = m->m_eOrientation == HORIZONTAL ? cKnob.y : cKnob.x;
	if( m->TicksBefore() )
		vThick += vTicks;
	if( m->TicksAfter() )
		vThick += vTicks;

	const float vMinLabel = m->m_cMinLabel.size() ? graphics::MeasureText( m->m_cMinLabel ).x : 0.0f;
	const float vMaxLabel = m->m_cMaxLabel.size() ? graphics::MeasureText( m->m_cMaxLabel ).x : 0.0f;
	String cProgress = GetProgressString();
	const float vProgress = cProgress.size() ? graphics::MeasureText( cProgress ).x : 0.0f;

	if( m->m_eOrientation == HORIZONTAL )
	{
		if( m->HasLabels() )
			vThick += vLine + GAP;
		if( cProgress.size() )
			vThick += vLine + GAP;
		const float vLength = std::max( 100.0f, vMinLabel + vMaxLabel + 20.0f );
		if( bLargest )
			return Point( COORD_MAX, ceil( vThick ) );
		return Point( ceil( std::max( vLength, vProgress ) ), ceil( vThick ) );
	}
	else
	{
		float vWidth = vThick;
		if( m->HasLabels() )
			vWidth += GAP + std::max( vMinLabel, vMaxLabel );
		vWidth = std::max( vWidth, vProgress );
		float vHeight = 100.0f;
		if( cProgress.size() )
			vHeight += vLine + GAP;
		if( bLargest )
			return Point( ceil( vWidth ), COORD_MAX );
		return Point( ceil( vWidth ), vHeight );
	}
}

/* The band the knob moves in: its thickness is the knob's, placed after
   the progress string and the ticks before it */
static Rect knob_band( const Slider* pcSlider, const Rect& cBounds, orientation eOrientation, bool bTicksBefore, bool bProgress, const Point& cKnob )
{
	const float vLine = line_height();
	if( eOrientation == HORIZONTAL )
	{
		float y = cBounds.top;
		if( bProgress )
			y += vLine + GAP;
		if( bTicksBefore )
			y += TICK_LENGTH + GAP;
		return Rect( cBounds.left, y, cBounds.right, y + cKnob.y - 1.0f );
	}
	float x = cBounds.left;
	if( bTicksBefore )
		x += TICK_LENGTH + GAP;
	float vBottom = cBounds.bottom;
	if( bProgress )
		vBottom -= vLine + GAP;
	return Rect( x, cBounds.top, x + cKnob.x - 1.0f, vBottom );
}

Rect Slider::GetSliderFrame() const
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	const Point cKnob = pcLook->GetSliderKnobSize( const_cast<Slider*>( this ), m->m_eOrientation );
	const Rect cBand = knob_band( this, GetBounds(), m->m_eOrientation, m->TicksBefore(), m->m_cProgressFormat.size() > 0, cKnob );
	// The knob's centre stays half a knob in from each end
	if( m->m_eOrientation == HORIZONTAL )
	{
		const float vCy = floor( cBand.top + cKnob.y / 2.0f );
		return Rect( cBand.left + ceil( cKnob.x / 2.0f ), vCy, cBand.right - ceil( cKnob.x / 2.0f ), vCy );
	}
	const float vCx = floor( cBand.left + cKnob.x / 2.0f );
	return Rect( vCx, cBand.top + ceil( cKnob.y / 2.0f ), vCx, cBand.bottom - ceil( cKnob.y / 2.0f ) );
}

Rect Slider::GetKnobFrame() const
{
	const Point cKnob = graphics::ControlLook::Get()->GetSliderKnobSize( const_cast<Slider*>( this ), m->m_eOrientation );
	const float w = floor( cKnob.x / 2.0f );
	const float h = floor( cKnob.y / 2.0f );
	return Rect( -w, -h, cKnob.x - w - 1.0f, cKnob.y - h - 1.0f );
}

float Slider::PosToVal( const Point & cPos ) const
{
	const Rect cFrame = GetSliderFrame();
	float vFrac;
	if( m->m_eOrientation == HORIZONTAL )
		vFrac = cFrame.Width() > 0.0f ? ( cPos.x - cFrame.left ) / cFrame.Width() : 0.0f;
	else
		vFrac = cFrame.Height() > 0.0f ? 1.0f - ( cPos.y - cFrame.top ) / cFrame.Height() : 0.0f;
	vFrac = std::max( 0.0f, std::min( 1.0f, vFrac ) );
	if( m->m_nNumSteps > 1 )
		vFrac = floor( vFrac * ( m->m_nNumSteps - 1 ) + 0.5f ) / float( m->m_nNumSteps - 1 );
	return m->m_vMin + vFrac * ( m->m_vMax - m->m_vMin );
}

Point Slider::ValToPos( float vVal ) const
{
	const Rect cFrame = GetSliderFrame();
	float vFrac = m->m_vMax != m->m_vMin ? ( vVal - m->m_vMin ) / ( m->m_vMax - m->m_vMin ) : 0.0f;
	vFrac = std::max( 0.0f, std::min( 1.0f, vFrac ) );
	if( m->m_eOrientation == HORIZONTAL )
		return Point( floor( cFrame.left + cFrame.Width() * vFrac + 0.5f ), cFrame.top );
	return Point( cFrame.left, floor( cFrame.top + cFrame.Height() * ( 1.0f - vFrac ) + 0.5f ) );
}

bool Slider::Invoked( Message * pcMsg )
{
	pcMsg->AddBool( "final", !m->m_bTrack );
	return ( Control::Invoked( pcMsg ) );
}

void Slider::PostValueChange( const Variant & cNewValue )
{
	m->m_bChanged = true;
	Invalidate();
	Flush();
}

// Set the value as the user changed it: the message and on_changed()
static void user_set( Slider* pcSlider, float vValue, bool bFinal, CallbackList<float, bool>& cHandlers )
{
	const float vOld = pcSlider->GetValue().AsFloat();
	if( vOld != vValue )
		pcSlider->SetValue( vValue );
	if( vOld != vValue || bFinal )
		cHandlers( vValue, bFinal );
}

void Slider::SetSliderColors( const Color32_s & sColor1, const Color32_s & sColor2 )
{
	m->m_sSliderColor1 = sColor1;
	m->m_sSliderColor2 = sColor2;
}

void Slider::GetSliderColors( Color32_s * psColor1, Color32_s * psColor2 ) const
{
	if( psColor1 != NULL )
		*psColor1 = m->m_sSliderColor1;
	if( psColor2 != NULL )
		*psColor2 = m->m_sSliderColor2;
}

void Slider::SetSliderSize( float vSize )
{
	m->m_vSliderSize = vSize;
}

float Slider::GetSliderSize() const
{
	return m->m_vSliderSize;
}

void Slider::SetProgStrFormat( const String & cFormat )
{
	m->m_cProgressFormat = cFormat;
	Invalidate();
	Flush();
}

String Slider::GetProgStrFormat() const
{
	return m->m_cProgressFormat;
}

String Slider::GetProgressString() const
{
	if( m->m_cProgressFormat.size() == 0 )
		return "";
	char azBuffer[256];
	snprintf( azBuffer, sizeof( azBuffer ), m->m_cProgressFormat.c_str(), GetValue().AsDouble() );
	return String( azBuffer );
}

void Slider::SetStepCount( int nCount )
{
	m->m_nNumSteps = nCount;
}

int Slider::GetStepCount() const
{
	return m->m_nNumSteps;
}

void Slider::SetTickCount( int nCount )
{
	m->m_nNumTicks = nCount;
	Invalidate();
	Flush();
}

int Slider::GetTickCount() const
{
	return m->m_nNumTicks;
}

void Slider::SetTickFlags( uint32 nFlags )
{
	m->m_nTickFlags = nFlags;
	Invalidate();
	Flush();
}

uint32 Slider::GetTickFlags() const
{
	return m->m_nTickFlags;
}

void Slider::SetLimitLabels( const String & cMinLabel, const String & cMaxLabel )
{
	m->m_cMinLabel = cMinLabel;
	m->m_cMaxLabel = cMaxLabel;
	Invalidate();
	Flush();
}

void Slider::GetLimitLabels( String * pcMinLabel, String * pcMaxLabel )
{
	if( pcMinLabel != NULL )
		*pcMinLabel = m->m_cMinLabel;
	if( pcMaxLabel != NULL )
		*pcMaxLabel = m->m_cMaxLabel;
}

void Slider::SetSteps( float vSmall, float vBig )
{
	m->m_vSmallStep = vSmall;
	m->m_vBigStep = vBig;
}

void Slider::GetSteps( float* pvSmall, float* pvBig ) const
{
	if( pvSmall != NULL )
		*pvSmall = m->m_vSmallStep;
	if( pvBig != NULL )
		*pvBig = m->m_vBigStep;
}

void Slider::SetMinMax( float vMin, float vMax )
{
	m->m_vMin = vMin;
	m->m_vMax = vMax;
	Invalidate();
	Flush();
}

void Slider::GetMinMax( float* pvMin, float* pvMax ) const
{
	if( pvMin != NULL )
		*pvMin = m->m_vMin;
	if( pvMax != NULL )
		*pvMax = m->m_vMax;
}

HandlerId Slider::on_changed( ChangeHandler fnHandler )
{
	if( !fnHandler )
		return 0;
	return m->m_cChangeHandlers.Add( fnHandler, m->m_nNextId++ );
}

bool Slider::remove_handler( HandlerId nId )
{
	if( m->m_cChangeHandlers.Remove( nId ) )
		return true;
	return View::remove_handler( nId );
}

void Slider::EnableStatusChanged( bool bIsEnabled )
{
	if( !bIsEnabled )
		m->m_bHover = m->m_bTrack = false;
	Invalidate();
	Flush();
}

void Slider::Activated( bool bIsActive )
{
	Invalidate();
	Flush();
}

void Slider::MouseDown( const Point & cPosition, uint32 nButtons )
{
	if( nButtons != 1 || IsEnabled() == false )
	{
		View::MouseDown( cPosition, nButtons );
		return;
	}
	MakeFocus( true );

	// On the knob: drag it from where it was grabbed.  Elsewhere: jump the
	// knob there and drag it from its centre
	const Point cCentre = ValToPos( GetValue().AsFloat() );
	const Rect cKnob = GetKnobFrame() + cCentre;
	m->m_bTrack = true;
	m->m_bChanged = false;
	if( cKnob.DoIntersect( cPosition ) )
		m->m_cHitPos = cPosition - cCentre;
	else
	{
		m->m_cHitPos = Point( 0.0f, 0.0f );
		user_set( this, PosToVal( cPosition ), false, m->m_cChangeHandlers );
	}
	Invalidate();
	Flush();
}

void Slider::MouseUp( const Point & cPosition, uint32 nButtons, Message * pcData )
{
	if( nButtons != 1 || IsEnabled() == false || !m->m_bTrack )
	{
		View::MouseUp( cPosition, nButtons, pcData );
		return;
	}
	m->m_bTrack = false;
	Invoke();	// the 'final' message
	m->m_bChanged = false;
	m->m_cChangeHandlers( GetValue().AsFloat(), true );
	Invalidate();
	Flush();
}

void Slider::MouseMove( const Point & cNewPos, int nCode, uint32 nButtons, Message * pcData )
{
	if( IsEnabled() == false )
	{
		View::MouseMove( cNewPos, nCode, nButtons, pcData );
		return;
	}
	const bool bOver = ( nCode == MOUSE_INSIDE || nCode == MOUSE_ENTERED );
	if( bOver != m->m_bHover )
	{
		m->m_bHover = bOver;
		Invalidate();
		Flush();
	}
	if( m->m_bTrack )
		user_set( this, PosToVal( cNewPos - m->m_cHitPos ), false, m->m_cChangeHandlers );
	View::MouseMove( cNewPos, nCode, nButtons, pcData );
}

void Slider::KeyDown( const char *pzString, const char *pzRawString, uint32 nQualifiers )
{
	if( IsEnabled() == false )
	{
		View::KeyDown( pzString, pzRawString, nQualifiers );
		return;
	}
	if( GetShortcut() == ShortcutKey( pzRawString, nQualifiers ) )
	{
		MakeFocus();
		return;
	}
	if( pzString[0] == '\0' || pzString[1] != '\0' )
	{
		Control::KeyDown( pzString, pzRawString, nQualifiers );
		return;
	}
	const float vValue = GetValue().AsFloat();
	float vNew;
	// The step goes towards the maximum for up and right (a vertical
	// slider's maximum is at the top)
	switch( pzString[0] )
	{
		case VK_UP_ARROW:
		case VK_RIGHT_ARROW:	vNew = vValue + m->m_vSmallStep; break;
		case VK_DOWN_ARROW:
		case VK_LEFT_ARROW:		vNew = vValue - m->m_vSmallStep; break;
		case VK_PAGE_UP:		vNew = vValue + m->m_vBigStep; break;
		case VK_PAGE_DOWN:		vNew = vValue - m->m_vBigStep; break;
		case VK_HOME:			vNew = m->m_vMin; break;
		case VK_END:			vNew = m->m_vMax; break;
		default:
			Control::KeyDown( pzString, pzRawString, nQualifiers );
			return;
	}
	vNew = std::max( m->m_vMin, std::min( m->m_vMax, vNew ) );
	user_set( this, vNew, true, m->m_cChangeHandlers );
}

uint32 Slider::GetLookState() const
{
	uint32 nState = graphics::ControlLook::STATE_NORMAL;
	if( !IsEnabled() )
		return graphics::ControlLook::STATE_DISABLED;
	if( m->m_bHover )
		nState |= graphics::ControlLook::STATE_HOVER;
	if( m->m_bTrack )
		nState |= graphics::ControlLook::STATE_ACTIVE;
	if( HasFocus() )
		nState |= graphics::ControlLook::STATE_FOCUSED;
	return nState;
}

void Slider::Paint( const Rect & cUpdateRect )
{
	// Drawn in Paint( const Rect&, graphics::Graphics& ), by the control look
}

void Slider::Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	const Rect cBounds = GetBounds();
	const uint32 nState = GetLookState();
	const uint32 nTextState = nState & graphics::ControlLook::STATE_DISABLED;
	const Point cKnobSize = pcLook->GetSliderKnobSize( this, m->m_eOrientation );
	const String cProgress = GetProgressString();
	const Rect cBand = knob_band( this, cBounds, m->m_eOrientation, m->TicksBefore(), cProgress.size() > 0, cKnobSize );
	const Rect cFrame = GetSliderFrame();
	const Point cCentre = ValToPos( GetValue().AsFloat() );
	const float vLine = line_height();

	// The track and its filled part (from the minimum to the knob)
	Rect cTrack, cFill;
	if( m->m_eOrientation == HORIZONTAL )
	{
		cTrack = Rect( cFrame.left - 2.0f, cBand.top, cFrame.right + 2.0f, cBand.bottom );
		cFill = Rect( cTrack.left, cBand.top, cCentre.x, cBand.bottom );
	}
	else
	{
		cTrack = Rect( cBand.left, cFrame.top - 2.0f, cBand.right, cFrame.bottom + 2.0f );
		cFill = Rect( cBand.left, cCentre.y, cBand.right, cTrack.bottom );
	}
	pcLook->DrawSliderTrack( cGraphics, this, cTrack, cFill, m->m_eOrientation, nState & graphics::ControlLook::STATE_DISABLED );

	// The ticks
	if( m->TicksBefore() || m->TicksAfter() )
	{
		const uint32 nTickState = nState & graphics::ControlLook::STATE_DISABLED;
		if( m->m_eOrientation == HORIZONTAL )
		{
			if( m->TicksBefore() )
				pcLook->DrawSliderTicks( cGraphics, this, Rect( cFrame.left, cBand.top - GAP - TICK_LENGTH, cFrame.right, cBand.top - GAP - 1.0f ), m->m_nNumTicks, m->m_eOrientation, nTickState );
			if( m->TicksAfter() )
				pcLook->DrawSliderTicks( cGraphics, this, Rect( cFrame.left, cBand.bottom + GAP + 1.0f, cFrame.right, cBand.bottom + GAP + TICK_LENGTH ), m->m_nNumTicks, m->m_eOrientation, nTickState );
		}
		else
		{
			if( m->TicksBefore() )
				pcLook->DrawSliderTicks( cGraphics, this, Rect( cBand.left - GAP - TICK_LENGTH, cFrame.top, cBand.left - GAP - 1.0f, cFrame.bottom ), m->m_nNumTicks, m->m_eOrientation, nTickState );
			if( m->TicksAfter() )
				pcLook->DrawSliderTicks( cGraphics, this, Rect( cBand.right + GAP + 1.0f, cFrame.top, cBand.right + GAP + TICK_LENGTH, cFrame.bottom ), m->m_nNumTicks, m->m_eOrientation, nTickState );
		}
	}

	// The labels for the ends, and the value
	if( m->m_eOrientation == HORIZONTAL )
	{
		float y = cBand.bottom + GAP + 1.0f;
		if( m->TicksAfter() )
			y += TICK_LENGTH + GAP;
		const Rect cLabels( cBounds.left, y, cBounds.right, y + vLine - 1.0f );
		if( m->m_cMinLabel.size() )
			pcLook->DrawLabel( cGraphics, this, cLabels, m->m_cMinLabel, nTextState, graphics::TEXTLAYOUT_ALIGN_LEFT, graphics::TEXTLAYOUT_ALIGN_TOP );
		if( m->m_cMaxLabel.size() )
			pcLook->DrawLabel( cGraphics, this, cLabels, m->m_cMaxLabel, nTextState, graphics::TEXTLAYOUT_ALIGN_RIGHT, graphics::TEXTLAYOUT_ALIGN_TOP );
		if( cProgress.size() )
			pcLook->DrawLabel( cGraphics, this, Rect( cBounds.left, cBounds.top, cBounds.right, cBounds.top + vLine - 1.0f ), cProgress, nTextState, graphics::TEXTLAYOUT_ALIGN_CENTER, graphics::TEXTLAYOUT_ALIGN_TOP );
	}
	else
	{
		float x = cBand.right + GAP + 1.0f;
		if( m->TicksAfter() )
			x += TICK_LENGTH + GAP;
		if( m->m_cMaxLabel.size() )
			pcLook->DrawLabel( cGraphics, this, Rect( x, cFrame.top - vLine / 2.0f, cBounds.right, cFrame.top + vLine / 2.0f ), m->m_cMaxLabel, nTextState, graphics::TEXTLAYOUT_ALIGN_LEFT, graphics::TEXTLAYOUT_ALIGN_MIDDLE );
		if( m->m_cMinLabel.size() )
			pcLook->DrawLabel( cGraphics, this, Rect( x, cFrame.bottom - vLine / 2.0f, cBounds.right, cFrame.bottom + vLine / 2.0f ), m->m_cMinLabel, nTextState, graphics::TEXTLAYOUT_ALIGN_LEFT, graphics::TEXTLAYOUT_ALIGN_MIDDLE );
		if( cProgress.size() )
			pcLook->DrawLabel( cGraphics, this, Rect( cBounds.left, cBounds.bottom - vLine + 1.0f, cBounds.right, cBounds.bottom ), cProgress, nTextState, graphics::TEXTLAYOUT_ALIGN_CENTER, graphics::TEXTLAYOUT_ALIGN_BOTTOM );
	}

	// The knob, then the focus ring round it
	const Rect cKnob = GetKnobFrame() + cCentre;
	pcLook->DrawSliderKnob( cGraphics, this, cKnob, m->m_eOrientation, nState );
}
