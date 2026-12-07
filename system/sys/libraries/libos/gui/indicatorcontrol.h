/*  libos - the highlevel API library for Pyro
 *  Copyright (C) 2026 The Pyro developers
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

// What CheckBox and RadioButton share: an indicator (the box or circle)
// with a label beside it, drawn by the control look.  Private to libos.

#ifndef __LIBOS_GUI_INDICATORCONTROL_H__
#define __LIBOS_GUI_INDICATORCONTROL_H__

#include <gui/control.h>
#include <graphics/controllook.h>
#include <graphics/graphics.h>
#include <graphics/textmetrics.h>
#include <math.h>
#include <algorithm>

namespace os
{
namespace indicator
{

/* Transparent, as Button is: no background of its own */
static inline uint32 flags( uint32 nFlags )
{
	return ( ( nFlags | WID_TRANSPARENT ) & ~WID_CLEAR_BACKGROUND );
}

static inline Point preferred_size( const Control* pcControl )
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	Control* pcView = const_cast<Control*>( pcControl );
	const Point cIndicator = pcLook->GetIndicatorSize( pcView );
	const String cLabel = pcControl->GetLabel();
	if( cLabel.size() == 0 )
		return Point( cIndicator.x + 2.0f, cIndicator.y + 2.0f );
	os::font_height sHeight;
	graphics::GetFontHeight( &sHeight );
	const Point cText = graphics::MeasureText( cLabel );
	const float vLine = sHeight.ascender + sHeight.descender + sHeight.line_gap;
	return Point( ceil( cIndicator.x + pcLook->GetIndicatorSpacing( pcView ) + cText.x + 4.0f ),
				  ceil( std::max( std::max( cIndicator.y, cText.y ), vLine ) + 4.0f ) );
}

/* The indicator's rectangle: at the left, centred vertically */
static inline Rect indicator_rect( Control* pcControl )
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	const Rect cBounds = pcControl->GetBounds();
	const Point cIndicator = pcLook->GetIndicatorSize( pcControl );
	const float vTop = floor( cBounds.top + ( cBounds.Height() + 1.0f - cIndicator.y ) / 2.0f );
	return Rect( cBounds.left + 1.0f, vTop, cBounds.left + cIndicator.x, vTop + cIndicator.y - 1.0f );
}

static inline uint32 base_state( Control* pcControl, bool bHover, bool bPressed )
{
	uint32 nState = graphics::ControlLook::STATE_NORMAL;
	if( !pcControl->IsEnabled() )
		return graphics::ControlLook::STATE_DISABLED;
	if( bHover )
		nState |= graphics::ControlLook::STATE_HOVER;
	if( bPressed )
		nState |= graphics::ControlLook::STATE_ACTIVE;
	if( pcControl->HasFocus() )
		nState |= graphics::ControlLook::STATE_FOCUSED;
	return nState;
}

/* Draw the label beside the indicator, and the focus ring round the label */
static inline void paint_label( graphics::Graphics& cGraphics, Control* pcControl, const Rect& cIndicator, uint32 nState )
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	const String cLabel = pcControl->GetLabel();
	const Rect cBounds = pcControl->GetBounds();
	if( cLabel.size() == 0 )
	{
		if( nState & graphics::ControlLook::STATE_FOCUSED )
		{
			Rect cRing = cIndicator;
			cRing.Resize( -3.0f, -3.0f, 3.0f, 3.0f );
			pcLook->DrawFocusRing( cGraphics, pcControl, cRing, nState );
		}
		return;
	}
	Rect cText = cBounds;
	cText.left = cIndicator.right + 1.0f + pcLook->GetIndicatorSpacing( pcControl );
	// Only the label's own state: it isn't checked or pressed
	const uint32 nLabelState = nState & graphics::ControlLook::STATE_DISABLED;
	pcLook->DrawLabel( cGraphics, pcControl, cText, cLabel, nLabelState,
					   graphics::TEXTLAYOUT_ALIGN_LEFT, graphics::TEXTLAYOUT_ALIGN_MIDDLE );
	if( nState & graphics::ControlLook::STATE_FOCUSED )
	{
		const Point cSize = graphics::MeasureText( cLabel );
		const float vCy = cBounds.top + ( cBounds.Height() + 1.0f ) / 2.0f;
		Rect cRing( cText.left - 3.0f, floor( vCy - cSize.y / 2.0f ) - 2.0f,
					std::min( cBounds.right, (float)ceil( cText.left + cSize.x ) + 3.0f ), ceil( vCy + cSize.y / 2.0f ) + 2.0f );
		pcLook->DrawFocusRing( cGraphics, pcControl, cRing, nState );
	}
}

static inline bool is_press_key( const char* pzString )
{
	return pzString[0] != '\0' && pzString[1] == '\0' && ( pzString[0] == VK_ENTER || pzString[0] == ' ' );
}

} // namespace indicator
} // namespace os

#endif
