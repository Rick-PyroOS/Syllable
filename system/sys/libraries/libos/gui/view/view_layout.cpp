/*  libos - os::View: its sizes and its layout (gui/layout.h)
 *  Copyright (C) 2026 The Pyro team
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#include <algorithm>
#include <gui/view.h>
#include <gui/layout.h>
#include "view_private.h"

using namespace os;

// An explicit size's set parts over cSize
static Point apply_explicit( Point cSize, const Point& cExplicit )
{
	if( cExplicit.x >= 0.0f )
		cSize.x = cExplicit.x;
	if( cExplicit.y >= 0.0f )
		cSize.y = cExplicit.y;
	return cSize;
}

Point View::GetMinSize() const
{
	if( m->m_pcLayout != NULL )
		return m->m_pcLayout->GetLayoutMinSize();
	return GetPreferredSize( false );
}

Point View::GetMaxSize() const
{
	if( m->m_pcLayout != NULL )
		return m->m_pcLayout->GetLayoutMaxSize();
	return GetPreferredSize( true );
}

LayoutAlignment View::GetDefaultAlignment() const
{
	return LayoutAlignment( ALIGN_LEFT, ALIGN_CENTER );
}

bool View::HasHeightForWidth() const
{
	return m->m_pcLayout != NULL && m->m_pcLayout->HasHeightForWidth();
}

void View::GetHeightForWidth( float vWidth, float* pvMin, float* pvMax, float* pvPreferred ) const
{
	if( m->m_pcLayout != NULL )
	{
		m->m_pcLayout->GetHeightForWidth( vWidth, pvMin, pvMax, pvPreferred );
		return;
	}
	const Point cMin = GetLayoutMinSize(), cMax = GetLayoutMaxSize(), cPref = GetLayoutPreferredSize();
	if( pvMin ) *pvMin = cMin.y;
	if( pvMax ) *pvMax = cMax.y;
	if( pvPreferred ) *pvPreferred = cPref.y;
}

void View::SetExplicitMinSize( const Point& cSize )
{
	m->m_cExplicitMin = cSize;
	InvalidateLayout();
}

void View::SetExplicitMaxSize( const Point& cSize )
{
	m->m_cExplicitMax = cSize;
	InvalidateLayout();
}

void View::SetExplicitPreferredSize( const Point& cSize )
{
	m->m_cExplicitPreferred = cSize;
	InvalidateLayout();
}

void View::SetExplicitAlignment( const LayoutAlignment& cAlignment )
{
	m->m_cExplicitAlignment = cAlignment;
	m->m_bExplicitAlignment = true;
	InvalidateLayout();
}

Point View::GetLayoutMinSize() const
{
	Point c = apply_explicit( GetMinSize(), m->m_cExplicitMin );
	return Point( std::max( 0.0f, ceilf( c.x ) ), std::max( 0.0f, ceilf( c.y ) ) );
}

Point View::GetLayoutMaxSize() const
{
	const Point cMin = GetLayoutMinSize();
	Point c = apply_explicit( GetMaxSize(), m->m_cExplicitMax );
	return Point( std::max( cMin.x, std::min( c.x, SIZE_UNLIMITED ) ), std::max( cMin.y, std::min( c.y, SIZE_UNLIMITED ) ) );
}

Point View::GetLayoutPreferredSize() const
{
	const Point cMin = GetLayoutMinSize(), cMax = GetLayoutMaxSize();
	Point c = GetPreferredSize( false );
	c = apply_explicit( Point( ceilf( c.x ), ceilf( c.y ) ), m->m_cExplicitPreferred );
	return Point( std::min( cMax.x, std::max( cMin.x, c.x ) ), std::min( cMax.y, std::max( cMin.y, c.y ) ) );
}

LayoutAlignment View::GetLayoutAlignment() const
{
	return m->m_bExplicitAlignment ? m->m_cExplicitAlignment : GetDefaultAlignment();
}

void View::SetLayout( Layout* pcLayout )
{
	if( pcLayout == m->m_pcLayout )
		return;
	Layout* pcOld = m->m_pcLayout;
	m->m_pcLayout = NULL;
	delete pcOld;
	m->m_pcLayout = pcLayout;
	if( pcLayout != NULL )
	{
		pcLayout->_SetOwner( this );
		m->m_bLayoutValid = false;
	}
	InvalidateLayout();
}

Layout* View::GetLayout() const
{
	return m->m_pcLayout;
}

// Lays the children out in the bounds, if there is a layout
void View::_DoLayout()
{
	if( m->m_pcLayout == NULL || m->m_bInLayout )
		return;
	m->m_bInLayout = true;
	m->m_pcLayout->SetFrame( GetNormalizedBounds() );
	m->m_bLayoutValid = true;
	m->m_bInLayout = false;
}

void View::InvalidateLayout()
{
	if( m->m_bInLayout )
		return;		// Our own layout is setting our children's frames
	m->m_bLayoutValid = false;
	if( m->m_pcLayout != NULL )
		m->m_pcLayout->_InvalidateCache();

	View* pcParent = m->m_pcParent;
	if( pcParent != NULL && !pcParent->m->m_bInLayout )
	{
		LayoutItem* pcItem = pcParent->m->m_pcLayout != NULL ? pcParent->m->m_pcLayout->FindView( this ) : NULL;
		if( pcItem != NULL )
		{
			// The layouts it is in, and so the parent, lay out again
			pcItem->InvalidateLayout();
		}
	}
	if( m->m_pcLayout != NULL && !m->m_bLayoutValid )
		_DoLayout();
}

// Out of the parent's layout (removed from it, or deleted)
void View::_LeaveParentLayout()
{
	View* pcParent = m->m_pcParent;
	if( pcParent == NULL || pcParent->m->m_pcLayout == NULL )
		return;
	LayoutItem* pcItem = pcParent->m->m_pcLayout->FindView( this );
	if( pcItem == NULL )
		return;
	Layout* pcIn = pcItem->GetParentLayout();
	if( pcIn != NULL )
		pcIn->RemoveItem( pcItem );
	delete pcItem;
}
