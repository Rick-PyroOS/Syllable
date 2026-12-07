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
#include <graphics/defaultcontrollook.h>
#include <graphics/fillstyle.h>
#include <util/locker.h>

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
