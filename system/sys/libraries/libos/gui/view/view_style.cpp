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

// View's per-view style (gui/viewstyle.h): the colours, corner radius and
// style class the control look draws this view with in place of the theme's

#include <gui/view.h>
#include <gui/window.h>

using namespace os;
#include "view_private.h"

const char* os::style_role_name( style_role eRole )
{
	static const char* const apzNames[STYLE_ROLE_COUNT] = {
		"text", "background", "border", "icon", "caret", "selection",
		"selection_text", "placeholder", "focus", "hover_background"
	};
	if( eRole < 0 || eRole >= STYLE_ROLE_COUNT )
		return( "" );
	return( apzNames[eRole] );
}

const char* os::style_state_suffix( style_state eState )
{
	static const char* const apzSuffixes[STYLE_STATE_COUNT] = {
		"", "_hover", "_pressed", "_checked", "_disabled", "_focused"
	};
	if( eState < 0 || eState >= STYLE_STATE_COUNT )
		return( "" );
	return( apzSuffixes[eState] );
}

static inline bool valid_style( style_role eRole, style_state eState )
{
	return( eRole >= 0 && eRole < STYLE_ROLE_COUNT && eState >= 0 && eState < STYLE_STATE_COUNT );
}

static inline uint64 style_bit( style_role eRole, style_state eState )
{
	return( uint64( 1 ) << ( eRole * STYLE_STATE_COUNT + eState ) );
}

// A radius as given: RADIUS_THEME, RADIUS_PILL, or 0 to 64 points
static float clean_radius( float vRadius )
{
	if( vRadius == RADIUS_PILL )
		return( RADIUS_PILL );
	if( vRadius < 0.0f )
		return( RADIUS_THEME );
	return( vRadius > 64.0f ? 64.0f : vRadius );
}

/** Draw this view with a colour of its own.
 * \par Description:
 *	The control look uses sColour for eRole while the view is in eState
 *	(gui/viewstyle.h), in place of the theme's.  A state without a colour
 *	of its own falls back to the view's class, then to the normal colour,
 *	shaded by the look as it shades its own (lighter on hover, deeper
 *	pressed).  The view is repainted.
 * \par Example:
 * \code
 *	pcClose->SetStyleColour( STYLE_BACKGROUND, Color32_s( 232, 67, 46 ), STYLE_HOVER );
 *	pcClose->SetStyleColour( STYLE_ICON, Color32_s( 255, 255, 255 ), STYLE_HOVER );
 * \endcode
 * \sa ClearStyleColour(), SetStyleClass(), SetCornerRadius()
 *****************************************************************************/
void View::SetStyleColour( style_role eRole, const Color32_s& sColour, style_state eState )
{
	if( !valid_style( eRole, eState ) )
		return;
	if( m->m_pcStyle == NULL )
		m->m_pcStyle = new Private::Style;
	m->m_pcStyle->asColours[eRole * STYLE_STATE_COUNT + eState] = sColour;
	m->m_pcStyle->nSet |= style_bit( eRole, eState );
	Invalidate();
}

/** Go back to the class's or the theme's colour for eRole in eState. */
void View::ClearStyleColour( style_role eRole, style_state eState )
{
	if( m->m_pcStyle == NULL || !valid_style( eRole, eState ) )
		return;
	m->m_pcStyle->nSet &= ~style_bit( eRole, eState );
	Invalidate();
}

/** This view's own colour for eRole in eState.
 * \return false, leaving *psColour alone, if the view hasn't one (its
 *	class's and the theme's don't count: the look finds those).
 *****************************************************************************/
bool View::GetStyleColour( style_role eRole, style_state eState, Color32_s* psColour ) const
{
	if( m->m_pcStyle == NULL || !valid_style( eRole, eState ) || !( m->m_pcStyle->nSet & style_bit( eRole, eState ) ) )
		return( false );
	if( psColour != NULL )
		*psColour = m->m_pcStyle->asColours[eRole * STYLE_STATE_COUNT + eState];
	return( true );
}

void View::ClearStyle()
{
	if( m->m_pcStyle == NULL )
		return;
	delete m->m_pcStyle;
	m->m_pcStyle = NULL;
	Invalidate();
}

/** The radius of all four corners.
 * \par Description:
 *	In points, 0 for square corners; RADIUS_PILL for half the control's
 *	height (round ends); RADIUS_THEME for the class's or the theme's
 *	radius (the default).  Buttons, text fields, check boxes and focus
 *	rings follow it.
 * \sa SetCornerRadii()
 *****************************************************************************/
void View::SetCornerRadius( float vRadius )
{
	SetCornerRadii( vRadius, vRadius, vRadius, vRadius );
}

/** Each corner's radius, clockwise from the top left.
 * \par Description:
 *	As SetCornerRadius(), corner by corner: buttons joined in a row
 *	round only their outer corners.
 *****************************************************************************/
void View::SetCornerRadii( float vTopLeft, float vTopRight, float vBottomRight, float vBottomLeft )
{
	if( m->m_pcStyle == NULL )
	{
		if( vTopLeft == RADIUS_THEME && vTopRight == RADIUS_THEME && vBottomRight == RADIUS_THEME && vBottomLeft == RADIUS_THEME )
			return;
		m->m_pcStyle = new Private::Style;
	}
	m->m_pcStyle->avRadius[CORNER_TOP_LEFT] = clean_radius( vTopLeft );
	m->m_pcStyle->avRadius[CORNER_TOP_RIGHT] = clean_radius( vTopRight );
	m->m_pcStyle->avRadius[CORNER_BOTTOM_RIGHT] = clean_radius( vBottomRight );
	m->m_pcStyle->avRadius[CORNER_BOTTOM_LEFT] = clean_radius( vBottomLeft );
	Invalidate();
}

/** A corner's radius as set: RADIUS_THEME if it wasn't (the look then
 *  uses the class's or the theme's), or RADIUS_PILL. */
float View::GetCornerRadius( view_corner eCorner ) const
{
	if( m->m_pcStyle == NULL || eCorner < CORNER_TOP_LEFT || eCorner > CORNER_BOTTOM_LEFT )
		return( RADIUS_THEME );
	return( m->m_pcStyle->avRadius[eCorner] );
}

/** Draw this view with a style class from the theme or the application's
 *  style file (gui/viewstyle.h); "" for none.
 * \par Description:
 *	A class is a named set of colours and a radius, light and dark apart,
 *	so many views (a close button in every tab, say) share one look that
 *	a theme can change.  The view's own colours and radius win over it.
 *****************************************************************************/
void View::SetStyleClass( const String& cClass )
{
	if( m->m_pcStyle == NULL )
	{
		if( cClass.empty() )
			return;
		m->m_pcStyle = new Private::Style;
	}
	m->m_pcStyle->cClass = cClass;
	Invalidate();
}

String View::GetStyleClass() const
{
	return( m->m_pcStyle != NULL ? m->m_pcStyle->cClass : String() );
}

bool View::HasStyle() const
{
	if( m->m_pcStyle == NULL )
		return( false );
	if( m->m_pcStyle->nSet != 0 || !m->m_pcStyle->cClass.empty() )
		return( true );
	for( int i = 0; i < 4; ++i )
		if( m->m_pcStyle->avRadius[i] != RADIUS_THEME )
			return( true );
	return( false );
}
