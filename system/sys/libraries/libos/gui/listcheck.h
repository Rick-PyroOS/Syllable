/*  libos - the highlevel API library for Pyro
 *  Copyright (C) 2026 The Pyro developers
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

// What CheckRow (ListView) and TreeViewCheckNode (TreeView) share: a row
// with a check box, drawn by the control look.  Their rows paint through
// the old View calls, so this opens a graphics::GraphicsView on the list
// for the look; what the row draws with View calls after it goes on top.
// Private to libos.

#ifndef __LIBOS_GUI_LISTCHECK_H__
#define __LIBOS_GUI_LISTCHECK_H__

#include <gui/view.h>
#include <graphics/controllook.h>
#include <graphics/graphics_view.h>
#include <graphics/fillstyle.h>
#include <graphics/colour.h>
#include <math.h>

namespace os
{
namespace listcheck
{

// The check box's size
static const float SIZE = 14.0f;
// The room the check box takes, with the gap after it
static const float WIDTH = SIZE + 6.0f;

/* The check box's rectangle: at x, centred in the row */
static inline Rect check_rect( const Rect& cRow, float x )
{
	const float y = floor( cRow.top + ( cRow.Height() + 1.0f - SIZE ) / 2.0f );
	return Rect( x, y, x + SIZE - 1.0f, y + SIZE - 1.0f );
}

/* Draw the row's background (the list's, then the highlight over
   cHighlight when it is selected or highlighted), the check box at
   cCheck and the text in cText */
static inline void paint( View* pcView, const Rect& cRow, const Rect& cHighlight, const Rect& cCheck, bool bChecked,
						  bool bSelected, bool bHighlighted, bool bHasFocus, const String& cText, const Rect& cTextRect, bool bCheckBox )
{
	graphics::ControlLook* pcLook = graphics::ControlLook::Get();
	graphics::GraphicsView cGraphics( pcView );
	cGraphics.BeginUpdate();

	graphics::Colour cBackground( graphics::Colour::COL_TEXT_BACKGROUND );
	graphics::FillStyleSolid cFill( cBackground );
	cGraphics.SetFillStyle( cFill );
	cGraphics.FillRectangle( cRow );

	uint32 nRowState = 0;
	if( bSelected || bHighlighted )
		nRowState |= graphics::ControlLook::STATE_SELECTED;
	if( bHasFocus )
		nRowState |= graphics::ControlLook::STATE_FOCUSED;
	if( nRowState & graphics::ControlLook::STATE_SELECTED )
		pcLook->DrawListRow( cGraphics, pcView, cHighlight, 0, nRowState );

	if( bCheckBox )
		pcLook->DrawCheckBox( cGraphics, pcView, cCheck, bChecked ? graphics::ControlLook::STATE_CHECKED : 0 );

	uint32 nTextState = 0;
	if( ( nRowState & graphics::ControlLook::STATE_SELECTED ) && bHasFocus )
		nTextState |= graphics::ControlLook::STATE_ON_ACCENT;
	if( cText.size() > 0 && cTextRect.IsValid() )
		pcLook->DrawLabel( cGraphics, pcView, cTextRect, cText, nTextState, graphics::TEXTLAYOUT_ALIGN_LEFT, graphics::TEXTLAYOUT_ALIGN_MIDDLE );

	cGraphics.EndUpdate();
}

} // namespace listcheck
} // namespace os

#endif
