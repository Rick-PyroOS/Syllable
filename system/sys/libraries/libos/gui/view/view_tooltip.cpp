/*  libsyllable.so - the highlevel API library for Syllable
 *  Copyright (C) 1999 - 2001 Kurt Skauen
 *  Copyright (C) 2003 The Syllable Team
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

#include <algorithm>
#include <cmath>
#include <string.h>
#include <stdio.h>
#include <atheos/types.h>

#include <gui/window.h>
#include <gui/view.h>
#include <gui/scrollbar.h>
#include <util/application.h>
#include <util/message.h>
#include <util/string.h>
#include <atheos/time.h>
#include <gui/stringview.h>
#include <gui/font.h>
#include <gui/bitmap.h>
#include <gui/tooltip.h>
#include <appserver/protocol.h>
#include <util/appserverconfig.h>
#include <macros.h>
#include <util/locker.h>

#include <map>
#include <memory>
#include <gui/animate.h>
#include <string>

using namespace os;
#include "view_private.h"


/** Give the view a text tooltip.
 * \par Description:
 *	The tip shows when the pointer has rested on the view for a moment, in
 *	the application's one tooltip window (os::ToolTip), and hides when the
 *	pointer leaves, on a click or a key, or after a few seconds.  An empty
 *	text removes the tip.  Setting a tip again replaces the old one.
 * \sa SetToolTip( ToolTipFactory, tooltip_placement ), SetToolTipStyle()
 *****************************************************************************/
void View::SetToolTip(const os::String& t)
{
	m->m_cToolTipText = t;
	if( t.empty() )
		m->m_fnToolTip = ToolTipFactory();
	else
		m->m_fnToolTip = [t]() { return ( View* )new ToolTipView( Rect(), "tooltip_text", t ); };
	ToolTip::Hide( this );	// A tip of ours showing had the old text
}

/** Give the view a text tooltip shown at ePlacement. */
void View::SetToolTip( const os::String& cText, tooltip_placement ePlacement )
{
	m->m_eToolTipPlacement = ePlacement;
	SetToolTip( cText );
}

/** Give the view a tooltip of any content.
 * \par Description:
 *	fnContent makes the tip's content each time it is about to show, and
 *	the view it returns is deleted when the tip hides; it may return NULL
 *	to show nothing this time.  Its preferred size (at most
 *	os::ToolTip::MAX_WIDTH wide) sizes the tip.
 * \par Note:
 *	fnContent is called from this view's thread, with the tip window
 *	locked; the view it makes then lives in the tip window, so its hooks
 *	(Paint() and the others) run in that window's thread.  Copy what it
 *	shows from this view when it is made, or lock.
 * \sa SetToolTipPlacement(), SetToolTipStyle(), os::ToolTip
 *****************************************************************************/
void View::SetToolTip( ToolTipFactory fnContent, tooltip_placement ePlacement )
{
	m->m_cToolTipText = String();
	m->m_fnToolTip = fnContent;
	m->m_eToolTipPlacement = ePlacement;
	ToolTip::Hide( this );
}

os::String View::GetToolTip() const
{
	return m->m_cToolTipText;
}

/** Where the tooltip shows: at the pointer (the default), or on a side of
 *  the view, centred on it (the other side where the screen has no room). */
void View::SetToolTipPlacement( tooltip_placement ePlacement )
{
	m->m_eToolTipPlacement = ePlacement;
}

tooltip_placement View::GetToolTipPlacement() const
{
	return m->m_eToolTipPlacement;
}

/** How the tooltip is drawn: os::TIP_STYLE_PLAIN, a card, or
 *  os::TIP_STYLE_ARROW, a bubble pointing at the view (or the pointer). */
void View::SetToolTipStyle( tooltip_style eStyle )
{
	m->m_eToolTipStyle = eStyle;
}

tooltip_style View::GetToolTipStyle() const
{
	return m->m_eToolTipStyle;
}

// The pointer entered, moved over or left the view: start the tip's delay,
// note where it is, or take the tip down
void View::_ToolTipMouse( const Point& cPosition, int nCode )
{
	if( !m->m_fnToolTip )
		return;
	if( nCode == MOUSE_EXITED || nCode == MOUSE_OUTSIDE )
	{
		_CancelToolTip();
		return;
	}
	m->m_cToolTipPointer = ConvertToScreen( cPosition );
	if( nCode != MOUSE_ENTERED || m->m_nToolTipTimer >= 0 || GetLooper() == NULL )
		return;
	m->m_nToolTipTimer = GetLooper()->AddTimer( this, ToolTip::SHOW_DELAY, true, [this]() {
		m->m_nToolTipTimer = -1;
		Window* pcWnd = GetWindow();
		if( !m->m_fnToolTip || pcWnd == NULL || !pcWnd->IsActive() || !IsVisible() )
			return;
		Rect cAnchor = ConvertToScreen( GetBounds() );
		ToolTip::Show( this, m->m_fnToolTip, m->m_eToolTipPlacement, m->m_eToolTipStyle, cAnchor, m->m_cToolTipPointer );
	} );
}

// Stop a tip about to show, and hide ours if it is showing
void View::_CancelToolTip()
{
	if( m->m_nToolTipTimer >= 0 && GetLooper() != NULL )
		GetLooper()->RemoveTimer( m->m_nToolTipTimer );
	m->m_nToolTipTimer = -1;
	ToolTip::Hide( this );
}
