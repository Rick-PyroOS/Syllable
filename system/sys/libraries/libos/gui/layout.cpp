/*  libos - layouts: os::GroupLayout, os::GridLayout, os::CardLayout
 *  Copyright (C) 2026 The Pyro team
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#include <algorithm>
#include <math.h>
#include <vector>
#include <gui/layout.h>
#include <gui/view.h>
#include <graphics/controllook.h>
#include "view/view_private.h"

using namespace os;

const float Layout::LOOK_SPACING = -1.0f;

namespace
{

// Adds sizes without passing "unlimited"
float add_sizes( float a, float b )
{
	return std::min( SIZE_UNLIMITED, a + b );
}

// One item's (or one column's) say along a line
struct Span
{
	Span() : vMin( 0.0f ), vMax( 0.0f ), vPref( 0.0f ), vWeight( 1.0f ) {}
	float vMin, vMax, vPref, vWeight;
};

// Lengths for the spans in vLength: from the preferred ones, growing by
// weight up to the maxima or shrinking towards the minima.  Returns what
// is left over.
float solve( const std::vector<Span>& cSpans, float vLength, std::vector<float>& cOut )
{
	const size_t n = cSpans.size();
	cOut.assign( n, 0.0f );
	float vMin = 0.0f, vPref = 0.0f;
	for( size_t i = 0; i < n; ++i )
	{
		vMin += cSpans[i].vMin;
		vPref += cSpans[i].vPref;
	}
	if( vLength >= vPref )
	{
		float vExtra = vLength - vPref;
		std::vector<bool> cDone( n, false );
		for( size_t i = 0; i < n; ++i )
		{
			cOut[i] = cSpans[i].vPref;
			cDone[i] = cSpans[i].vWeight <= 0.0f || cSpans[i].vPref >= cSpans[i].vMax;
		}
		while( vExtra > 0.01f )
		{
			float vWeights = 0.0f;
			for( size_t i = 0; i < n; ++i )
				if( !cDone[i] )
					vWeights += cSpans[i].vWeight;
			if( vWeights <= 0.0f )
				break;
			// The items that would pass their maximum get it, and the rest is shared again
			bool bCapped = false;
			for( size_t i = 0; i < n; ++i )
			{
				if( cDone[i] )
					continue;
				const float vShare = vExtra * cSpans[i].vWeight / vWeights;
				if( cOut[i] + vShare >= cSpans[i].vMax )
				{
					vExtra -= cSpans[i].vMax - cOut[i];
					cOut[i] = cSpans[i].vMax;
					cDone[i] = true;
					bCapped = true;
				}
			}
			if( bCapped )
				continue;
			for( size_t i = 0; i < n; ++i )
				if( !cDone[i] )
					cOut[i] += vExtra * cSpans[i].vWeight / vWeights;
			vExtra = 0.0f;
		}
		return std::max( 0.0f, vExtra );
	}
	if( vLength > vMin && vPref > vMin )
	{
		const float vCut = ( vPref - vLength ) / ( vPref - vMin );
		for( size_t i = 0; i < n; ++i )
			cOut[i] = cSpans[i].vPref - ( cSpans[i].vPref - cSpans[i].vMin ) * vCut;
		return 0.0f;
	}
	for( size_t i = 0; i < n; ++i )
		cOut[i] = cSpans[i].vMin;
	return 0.0f;
}

// Where in vSpace something vSize long goes
float align_offset( float vSpace, float vSize, alignment eAlign )
{
	if( vSize >= vSpace )
		return 0.0f;
	switch( eAlign )
	{
		case ALIGN_RIGHT:
		case ALIGN_BOTTOM:
			return vSpace - vSize;
		case ALIGN_CENTER:
			return floorf( ( vSpace - vSize ) / 2.0f );
		default:
			return 0.0f;
	}
}

// A view in a layout
class ViewItem : public LayoutItem
{
public:
	ViewItem( View* pcView ) : m_pcView( pcView ) {}
	virtual Point GetMinSize() { return m_pcView->GetLayoutMinSize(); }
	virtual Point GetMaxSize() { return m_pcView->GetLayoutMaxSize(); }
	virtual Point GetPreferredSize() { return m_pcView->GetLayoutPreferredSize(); }
	virtual LayoutAlignment GetAlignment() { return m_pcView->GetLayoutAlignment(); }
	virtual bool HasHeightForWidth() { return m_pcView->HasHeightForWidth(); }
	virtual void GetHeightForWidth( float vWidth, float* pvMin, float* pvMax, float* pvPreferred )
	{
		m_pcView->GetHeightForWidth( vWidth, pvMin, pvMax, pvPreferred );
	}
	virtual bool IsVisible();
	virtual void SetFrame( const Rect& cFrame );
	virtual Rect GetFrame() const { return m_pcView->GetFrame(); }
	virtual View* GetView() const { return m_pcView; }
private:
	View* m_pcView;
};

// Empty space (glue, struts)
class SpaceItem : public LayoutItem
{
public:
	SpaceItem( const Point& cMin, const Point& cMax ) : m_cMin( cMin ), m_cMax( cMax ) {}
	virtual Point GetMinSize() { return m_cMin; }
	virtual Point GetMaxSize() { return m_cMax; }
	virtual Point GetPreferredSize() { return m_cMin; }
	virtual void SetFrame( const Rect& cFrame ) { m_cFrame = cFrame; }
	virtual Rect GetFrame() const { return m_cFrame; }
private:
	Point m_cMin, m_cMax;
	Rect m_cFrame;
};

}

bool ViewItem::IsVisible()
{
	return Layout::_IsViewShown( m_pcView );
}

void ViewItem::SetFrame( const Rect& cFrame )
{
	if( m_pcView->GetFrame() != cFrame )
		m_pcView->SetFrame( cFrame );		// lays its own layout out if it is sized
	Layout::_LayOutView( m_pcView );		// and if not, but its items changed
}

// ------------------------------------------------------------------
// LayoutItem

LayoutItem::LayoutItem()
	: m_pcParent( NULL ), m_cExplicitMin( SIZE_UNSET, SIZE_UNSET ), m_cExplicitMax( SIZE_UNSET, SIZE_UNSET ),
	  m_cExplicitPreferred( SIZE_UNSET, SIZE_UNSET ), m_bExplicitAlignment( false )
{
}

LayoutItem::~LayoutItem()
{
}

LayoutAlignment LayoutItem::GetAlignment()
{
	return LayoutAlignment( ALIGN_LEFT, ALIGN_CENTER );
}

bool LayoutItem::HasHeightForWidth()
{
	return false;
}

void LayoutItem::GetHeightForWidth( float vWidth, float* pvMin, float* pvMax, float* pvPreferred )
{
	if( pvMin ) *pvMin = GetLayoutMinSize().y;
	if( pvMax ) *pvMax = GetLayoutMaxSize().y;
	if( pvPreferred ) *pvPreferred = GetLayoutPreferredSize().y;
}

bool LayoutItem::IsVisible()
{
	return true;
}

View* LayoutItem::GetView() const
{
	return NULL;
}

void LayoutItem::SetExplicitMinSize( const Point& cSize ) { m_cExplicitMin = cSize; InvalidateLayout(); }
void LayoutItem::SetExplicitMaxSize( const Point& cSize ) { m_cExplicitMax = cSize; InvalidateLayout(); }
void LayoutItem::SetExplicitPreferredSize( const Point& cSize ) { m_cExplicitPreferred = cSize; InvalidateLayout(); }

void LayoutItem::SetExplicitAlignment( const LayoutAlignment& cAlignment )
{
	m_cExplicitAlignment = cAlignment;
	m_bExplicitAlignment = true;
	InvalidateLayout();
}

static Point explicit_over( Point c, const Point& cExplicit )
{
	if( cExplicit.x >= 0.0f ) c.x = cExplicit.x;
	if( cExplicit.y >= 0.0f ) c.y = cExplicit.y;
	return c;
}

Point LayoutItem::GetLayoutMinSize()
{
	Point c = explicit_over( GetMinSize(), m_cExplicitMin );
	return Point( std::max( 0.0f, c.x ), std::max( 0.0f, c.y ) );
}

Point LayoutItem::GetLayoutMaxSize()
{
	const Point cMin = GetLayoutMinSize();
	Point c = explicit_over( GetMaxSize(), m_cExplicitMax );
	return Point( std::max( cMin.x, std::min( SIZE_UNLIMITED, c.x ) ), std::max( cMin.y, std::min( SIZE_UNLIMITED, c.y ) ) );
}

Point LayoutItem::GetLayoutPreferredSize()
{
	const Point cMin = GetLayoutMinSize(), cMax = GetLayoutMaxSize();
	Point c = explicit_over( GetPreferredSize(), m_cExplicitPreferred );
	return Point( std::min( cMax.x, std::max( cMin.x, c.x ) ), std::min( cMax.y, std::max( cMin.y, c.y ) ) );
}

LayoutAlignment LayoutItem::GetLayoutAlignment()
{
	return m_bExplicitAlignment ? m_cExplicitAlignment : GetAlignment();
}

Layout* LayoutItem::GetParentLayout() const
{
	return m_pcParent;
}

void LayoutItem::InvalidateLayout()
{
	if( m_pcParent != NULL )
		m_pcParent->InvalidateLayout();
}

// ------------------------------------------------------------------
// Layout

class Layout::Private
{
public:
	Private() : m_pcOwner( NULL ), m_cInsets( 0.0f, 0.0f, 0.0f, 0.0f ), m_bValid( false ), m_bInvalidating( false ) {}
	std::vector<LayoutItem*> m_cItems;
	View* m_pcOwner;
	Rect m_cFrame;
	Rect m_cInsets;			// LOOK_SPACING for the look's, side by side
	Point m_cMin, m_cMax, m_cPref;	// Cached, with the insets
	bool m_bValid;
	bool m_bInvalidating;
};

Layout::Layout()
{
	m = new Private;
}

Layout::~Layout()
{
	std::vector<LayoutItem*> cItems = m->m_cItems;
	m->m_cItems.clear();
	for( size_t i = 0; i < cItems.size(); ++i )
	{
		cItems[i]->m_pcParent = NULL;
		delete cItems[i];
	}
	delete m;
}

View* Layout::GetOwner() const
{
	return m->m_pcOwner;
}

LayoutItem* Layout::AddView( View* pcView )
{
	return _AddItem( new ViewItem( pcView ) );
}

LayoutItem* Layout::_AddItem( LayoutItem* pcItem, int nIndex )
{
	if( nIndex < 0 || nIndex > int( m->m_cItems.size() ) )
		nIndex = int( m->m_cItems.size() );
	m->m_cItems.insert( m->m_cItems.begin() + nIndex, pcItem );
	pcItem->m_pcParent = this;
	ItemAdded( pcItem, nIndex );
	if( m->m_pcOwner != NULL )
	{
		if( Layout* pcNested = dynamic_cast<Layout*>( pcItem ) )
			pcNested->_SetOwner( m->m_pcOwner );
		else if( View* pcView = pcItem->GetView() )
		{
			if( pcView->GetParent() == NULL )
				m->m_pcOwner->AddChild( pcView );
		}
	}
	InvalidateLayout();
	return pcItem;
}

bool Layout::RemoveView( View* pcView )
{
	LayoutItem* pcItem = FindView( pcView );
	if( pcItem == NULL )
		return false;
	pcItem->GetParentLayout()->RemoveItem( pcItem );
	delete pcItem;
	return true;
}

bool Layout::RemoveItem( LayoutItem* pcItem )
{
	const int nIndex = IndexOfItem( pcItem );
	if( nIndex < 0 )
		return false;
	m->m_cItems.erase( m->m_cItems.begin() + nIndex );
	pcItem->m_pcParent = NULL;
	ItemRemoved( pcItem, nIndex );
	InvalidateLayout();
	return true;
}

int Layout::GetItemCount() const
{
	return int( m->m_cItems.size() );
}

LayoutItem* Layout::GetItemAt( int nIndex ) const
{
	return nIndex >= 0 && nIndex < int( m->m_cItems.size() ) ? m->m_cItems[nIndex] : NULL;
}

int Layout::IndexOfItem( const LayoutItem* pcItem ) const
{
	for( size_t i = 0; i < m->m_cItems.size(); ++i )
		if( m->m_cItems[i] == pcItem )
			return int( i );
	return -1;
}

int Layout::IndexOfView( const View* pcView ) const
{
	for( size_t i = 0; i < m->m_cItems.size(); ++i )
		if( m->m_cItems[i]->GetView() == pcView )
			return int( i );
	return -1;
}

LayoutItem* Layout::FindView( const View* pcView ) const
{
	for( size_t i = 0; i < m->m_cItems.size(); ++i )
	{
		if( m->m_cItems[i]->GetView() == pcView )
			return m->m_cItems[i];
		if( Layout* pcNested = dynamic_cast<Layout*>( m->m_cItems[i] ) )
			if( LayoutItem* pcItem = pcNested->FindView( pcView ) )
				return pcItem;
	}
	return NULL;
}

void Layout::SetInsets( float vLeft, float vTop, float vRight, float vBottom )
{
	m->m_cInsets = Rect( vLeft, vTop, vRight, vBottom );
	InvalidateLayout();
}

void Layout::SetInsets( float vAll )
{
	SetInsets( vAll, vAll, vAll, vAll );
}

Rect Layout::GetInsets() const
{
	Rect c = m->m_cInsets;
	if( c.left < 0.0f || c.top < 0.0f || c.right < 0.0f || c.bottom < 0.0f )
	{
		const Rect cLook = graphics::ControlLook::Get()->GetLayoutBorders( m->m_pcOwner );
		if( c.left < 0.0f ) c.left = cLook.left;
		if( c.top < 0.0f ) c.top = cLook.top;
		if( c.right < 0.0f ) c.right = cLook.right;
		if( c.bottom < 0.0f ) c.bottom = cLook.bottom;
	}
	return c;
}

float Layout::_Spacing( float vSpacing ) const
{
	return vSpacing < 0.0f ? graphics::ControlLook::Get()->GetLayoutSpacing( m->m_pcOwner ) : vSpacing;
}

void Layout::Relayout()
{
	SetFrame( m->m_cFrame );
}

LayoutItem* Layout::CreateGlue()
{
	return new SpaceItem( Point( 0.0f, 0.0f ), Point( SIZE_UNLIMITED, SIZE_UNLIMITED ) );
}

LayoutItem* Layout::CreateStrut( float vSize )
{
	return new SpaceItem( Point( vSize, vSize ), Point( vSize, vSize ) );
}

LayoutItem* Layout::CreateSpace( const Point& cMin, const Point& cMax )
{
	return new SpaceItem( cMin, cMax );
}

void Layout::_Derive()
{
	if( m->m_bValid )
		return;
	Point cMin, cMax, cPref;
	DeriveSizes( &cMin, &cMax, &cPref );
	const Rect cInsets = GetInsets();
	const Point cAdd( cInsets.left + cInsets.right, cInsets.top + cInsets.bottom );
	m->m_cMin = cMin + cAdd;
	m->m_cMax = Point( add_sizes( cMax.x, cAdd.x ), add_sizes( cMax.y, cAdd.y ) );
	m->m_cPref = cPref + cAdd;
	m->m_bValid = true;
}

Point Layout::GetMinSize() { _Derive(); return m->m_cMin; }
Point Layout::GetMaxSize() { _Derive(); return m->m_cMax; }
Point Layout::GetPreferredSize() { _Derive(); return m->m_cPref; }

bool Layout::HasHeightForWidth()
{
	for( size_t i = 0; i < m->m_cItems.size(); ++i )
		if( m->m_cItems[i]->IsVisible() && m->m_cItems[i]->HasHeightForWidth() )
			return true;
	return false;
}

void Layout::GetHeightForWidth( float vWidth, float* pvMin, float* pvMax, float* pvPreferred )
{
	const Rect cInsets = GetInsets();
	float vMin = 0.0f, vMax = 0.0f, vPref = 0.0f;
	DeriveHeightForWidth( std::max( 0.0f, vWidth - cInsets.left - cInsets.right ), &vMin, &vMax, &vPref );
	const float vAdd = cInsets.top + cInsets.bottom;
	if( pvMin ) *pvMin = vMin + vAdd;
	if( pvMax ) *pvMax = add_sizes( vMax, vAdd );
	if( pvPreferred ) *pvPreferred = vPref + vAdd;
}

void Layout::DeriveHeightForWidth( float vWidth, float* pvMin, float* pvMax, float* pvPreferred )
{
	Point cMin, cMax, cPref;
	DeriveSizes( &cMin, &cMax, &cPref );
	*pvMin = cMin.y;
	*pvMax = cMax.y;
	*pvPreferred = cPref.y;
}

bool Layout::IsVisible()
{
	return true;
}

void Layout::SetFrame( const Rect& cFrame )
{
	m->m_cFrame = cFrame;
	const Rect cInsets = GetInsets();
	Rect cContent( cFrame.left + cInsets.left, cFrame.top + cInsets.top, cFrame.right - cInsets.right, cFrame.bottom - cInsets.bottom );
	DoLayout( cContent );
}

Rect Layout::GetFrame() const
{
	return m->m_cFrame;
}

void Layout::_InvalidateCache()
{
	m->m_bValid = false;
}

void Layout::InvalidateLayout()
{
	m->m_bValid = false;
	if( m->m_bInvalidating )
		return;
	m->m_bInvalidating = true;
	if( GetParentLayout() != NULL )
		GetParentLayout()->InvalidateLayout();
	else if( m->m_pcOwner != NULL && m->m_pcOwner->m->m_pcLayout == this )
		m->m_pcOwner->InvalidateLayout();
	m->m_bInvalidating = false;
}

void Layout::ItemAdded( LayoutItem* pcItem, int nIndex ) {}
void Layout::ItemRemoved( LayoutItem* pcItem, int nIndex ) {}

void Layout::_SetOwner( View* pcOwner )
{
	m->m_pcOwner = pcOwner;
	m->m_bValid = false;
	for( size_t i = 0; i < m->m_cItems.size(); ++i )
	{
		if( Layout* pcNested = dynamic_cast<Layout*>( m->m_cItems[i] ) )
			pcNested->_SetOwner( pcOwner );
		else if( View* pcView = m->m_cItems[i]->GetView() )
		{
			if( pcOwner != NULL && pcView->GetParent() == NULL )
				pcOwner->AddChild( pcView );
		}
	}
}

bool Layout::_IsViewShown( View* pcView )
{
	return pcView->m->m_nOwnHides == 0;
}

void Layout::_LayOutView( View* pcView )
{
	if( pcView->m->m_pcLayout != NULL && !pcView->m->m_bLayoutValid )
		pcView->_DoLayout();
}

void Layout::_Place( LayoutItem* pcItem, const Rect& cCell )
{
	const Point cMax = pcItem->GetLayoutMaxSize();
	const LayoutAlignment cAlign = pcItem->GetLayoutAlignment();
	const float vCellW = cCell.Width() + 1.0f, vCellH = cCell.Height() + 1.0f;
	const float vW = std::min( vCellW, cMax.x );
	float vH = std::min( vCellH, cMax.y );
	if( pcItem->HasHeightForWidth() )
	{
		float vMin = 0.0f, vMaxH = 0.0f, vPref = 0.0f;
		pcItem->GetHeightForWidth( vW, &vMin, &vMaxH, &vPref );
		vH = std::min( vCellH, std::max( vMin, vMaxH ) );
	}
	const float x = floorf( cCell.left + align_offset( vCellW, vW, cAlign.eHorizontal ) );
	const float y = floorf( cCell.top + align_offset( vCellH, vH, cAlign.eVertical ) );
	pcItem->SetFrame( Rect( x, y, x + floorf( vW ) - 1.0f, y + floorf( vH ) - 1.0f ) );
}

// ------------------------------------------------------------------
// GroupLayout

class GroupLayout::Private
{
public:
	orientation m_eOrientation;
	float m_vSpacing;
	std::vector<float> m_cWeights;
};

GroupLayout::GroupLayout( orientation eOrientation, float vSpacing )
{
	m = new Private;
	m->m_eOrientation = eOrientation;
	m->m_vSpacing = vSpacing;
}

GroupLayout::~GroupLayout()
{
	delete m;
}

LayoutItem* GroupLayout::AddView( View* pcView, float vWeight ) { return AddItem( -1, new ViewItem( pcView ), vWeight ); }
LayoutItem* GroupLayout::AddView( int nIndex, View* pcView, float vWeight ) { return AddItem( nIndex, new ViewItem( pcView ), vWeight ); }
LayoutItem* GroupLayout::AddItem( LayoutItem* pcItem, float vWeight ) { return AddItem( -1, pcItem, vWeight ); }

LayoutItem* GroupLayout::AddItem( int nIndex, LayoutItem* pcItem, float vWeight )
{
	_AddItem( pcItem, nIndex );
	SetItemWeight( IndexOfItem( pcItem ), vWeight );
	return pcItem;
}

void GroupLayout::ItemAdded( LayoutItem* pcItem, int nIndex )
{
	m->m_cWeights.insert( m->m_cWeights.begin() + nIndex, 1.0f );
}

void GroupLayout::ItemRemoved( LayoutItem* pcItem, int nIndex )
{
	m->m_cWeights.erase( m->m_cWeights.begin() + nIndex );
}

void GroupLayout::SetItemWeight( int nIndex, float vWeight )
{
	if( nIndex < 0 || nIndex >= int( m->m_cWeights.size() ) )
		return;
	m->m_cWeights[nIndex] = vWeight;
	InvalidateLayout();
}

float GroupLayout::GetItemWeight( int nIndex ) const
{
	return nIndex >= 0 && nIndex < int( m->m_cWeights.size() ) ? m->m_cWeights[nIndex] : 0.0f;
}

void GroupLayout::SetSpacing( float vSpacing ) { m->m_vSpacing = vSpacing; InvalidateLayout(); }
float GroupLayout::GetSpacing() const { return _Spacing( m->m_vSpacing ); }
void GroupLayout::SetOrientation( orientation eOrientation ) { m->m_eOrientation = eOrientation; InvalidateLayout(); }
orientation GroupLayout::GetOrientation() const { return m->m_eOrientation; }

// Along the group: x for a row, y for a column
static float along( const Point& c, bool bVertical ) { return bVertical ? c.y : c.x; }
static float across( const Point& c, bool bVertical ) { return bVertical ? c.x : c.y; }

void GroupLayout::DeriveSizes( Point* pcMin, Point* pcMax, Point* pcPreferred )
{
	const bool bVertical = m->m_eOrientation == VERTICAL;
	float vMin = 0.0f, vMax = 0.0f, vPref = 0.0f, vCMin = 0.0f, vCMax = 0.0f, vCPref = 0.0f;
	int nShown = 0;
	for( int i = 0; i < GetItemCount(); ++i )
	{
		LayoutItem* pcItem = GetItemAt( i );
		if( !pcItem->IsVisible() )
			continue;
		const Point cMin = pcItem->GetLayoutMinSize(), cMax = pcItem->GetLayoutMaxSize(), cPref = pcItem->GetLayoutPreferredSize();
		vMin += along( cMin, bVertical );
		vMax = add_sizes( vMax, along( cMax, bVertical ) );
		vPref += along( cPref, bVertical );
		vCMin = std::max( vCMin, across( cMin, bVertical ) );
		vCMax = std::max( vCMax, across( cMax, bVertical ) );
		vCPref = std::max( vCPref, across( cPref, bVertical ) );
		nShown++;
	}
	if( nShown > 1 )
	{
		const float vGaps = GetSpacing() * ( nShown - 1 );
		vMin += vGaps;
		vMax = add_sizes( vMax, vGaps );
		vPref += vGaps;
	}
	vCMax = std::max( vCMax, vCMin );
	*pcMin = bVertical ? Point( vCMin, vMin ) : Point( vMin, vCMin );
	*pcMax = bVertical ? Point( vCMax, vMax ) : Point( vMax, vCMax );
	*pcPreferred = bVertical ? Point( vCPref, vPref ) : Point( vPref, vCPref );
}

// The spans of the shown items along the group; for a column, the heights
// at vWidth of the items whose height depends on their width
static void group_spans( GroupLayout* pcGroup, const std::vector<float>& cWeights, bool bVertical, float vWidth,
						 std::vector<LayoutItem*>& cItems, std::vector<Span>& cSpans )
{
	for( int i = 0; i < pcGroup->GetItemCount(); ++i )
	{
		LayoutItem* pcItem = pcGroup->GetItemAt( i );
		if( !pcItem->IsVisible() )
			continue;
		Span s;
		const Point cMin = pcItem->GetLayoutMinSize(), cMax = pcItem->GetLayoutMaxSize(), cPref = pcItem->GetLayoutPreferredSize();
		s.vMin = along( cMin, bVertical );
		s.vMax = along( cMax, bVertical );
		s.vPref = along( cPref, bVertical );
		if( bVertical && vWidth >= 0.0f && pcItem->HasHeightForWidth() )
		{
			pcItem->GetHeightForWidth( std::min( vWidth, cMax.x ), &s.vMin, &s.vMax, &s.vPref );
			s.vMax = std::max( s.vMax, s.vMin );
			s.vPref = std::min( s.vMax, std::max( s.vMin, s.vPref ) );
		}
		s.vWeight = cWeights[i];
		cItems.push_back( pcItem );
		cSpans.push_back( s );
	}
}

void GroupLayout::DeriveHeightForWidth( float vWidth, float* pvMin, float* pvMax, float* pvPreferred )
{
	const bool bVertical = m->m_eOrientation == VERTICAL;
	std::vector<LayoutItem*> cItems;
	std::vector<Span> cSpans;
	group_spans( this, m->m_cWeights, bVertical, vWidth, cItems, cSpans );
	const float vGaps = cItems.size() > 1 ? GetSpacing() * ( cItems.size() - 1 ) : 0.0f;
	float vMin = 0.0f, vMax = 0.0f, vPref = 0.0f;
	if( bVertical )
	{
		for( size_t i = 0; i < cSpans.size(); ++i )
		{
			vMin += cSpans[i].vMin;
			vMax = add_sizes( vMax, cSpans[i].vMax );
			vPref += cSpans[i].vPref;
		}
		vMin += vGaps;
		vPref += vGaps;
		vMax = add_sizes( vMax, vGaps );
	}
	else
	{
		// The widths the row would give them, then their heights at those
		std::vector<float> cWidths;
		solve( cSpans, vWidth - vGaps, cWidths );
		for( size_t i = 0; i < cItems.size(); ++i )
		{
			float a = 0.0f, b = 0.0f, c = 0.0f;
			if( cItems[i]->HasHeightForWidth() )
				cItems[i]->GetHeightForWidth( cWidths[i], &a, &b, &c );
			else
			{
				a = cItems[i]->GetLayoutMinSize().y;
				b = cItems[i]->GetLayoutMaxSize().y;
				c = cItems[i]->GetLayoutPreferredSize().y;
			}
			vMin = std::max( vMin, a );
			vMax = std::max( vMax, b );
			vPref = std::max( vPref, c );
		}
	}
	*pvMin = vMin;
	*pvMax = std::max( vMax, vMin );
	*pvPreferred = std::min( *pvMax, std::max( vMin, vPref ) );
}

void GroupLayout::DoLayout( const Rect& cContent )
{
	const bool bVertical = m->m_eOrientation == VERTICAL;
	const float vWidth = cContent.Width() + 1.0f, vHeight = cContent.Height() + 1.0f;
	std::vector<LayoutItem*> cItems;
	std::vector<Span> cSpans;
	group_spans( this, m->m_cWeights, bVertical, vWidth, cItems, cSpans );
	if( cItems.empty() )
		return;
	const float vSpacing = GetSpacing();
	const float vGaps = vSpacing * ( cItems.size() - 1 );
	std::vector<float> cLengths;
	solve( cSpans, ( bVertical ? vHeight : vWidth ) - vGaps, cLengths );

	// Space left over stays at the end: glue moves things along
	float vPos = bVertical ? cContent.top : cContent.left;
	for( size_t i = 0; i < cItems.size(); ++i )
	{
		const float vStart = floorf( vPos );
		const float vEnd = floorf( vPos + cLengths[i] ) - 1.0f;
		const Rect cCell = bVertical ? Rect( cContent.left, vStart, cContent.right, vEnd )
									 : Rect( vStart, cContent.top, vEnd, cContent.bottom );
		_Place( cItems[i], cCell );
		vPos += cLengths[i] + vSpacing;
	}
}

// ------------------------------------------------------------------
// GridLayout

namespace
{
struct GridCell
{
	int nColumn, nRow, nColumnSpan, nRowSpan;
};
struct GridLine
{
	GridLine() : vWeight( 1.0f ), vMin( -1.0f ), vMax( -1.0f ) {}
	float vWeight, vMin, vMax;
};
}

class GridLayout::Private
{
public:
	float m_vHSpacing, m_vVSpacing;
	std::vector<GridCell> m_cCells;
	std::vector<GridLine> m_cColumns, m_cRows;

	GridLine& Line( std::vector<GridLine>& cLines, int n )
	{
		if( n >= int( cLines.size() ) )
			cLines.resize( n + 1 );
		return cLines[n];
	}
};

GridLayout::GridLayout( float vHSpacing, float vVSpacing )
{
	m = new Private;
	m->m_vHSpacing = vHSpacing;
	m->m_vVSpacing = vVSpacing;
}

GridLayout::~GridLayout()
{
	delete m;
}

LayoutItem* GridLayout::AddView( View* pcView, int nColumn, int nRow, int nColumnSpan, int nRowSpan )
{
	return AddItem( new ViewItem( pcView ), nColumn, nRow, nColumnSpan, nRowSpan );
}

LayoutItem* GridLayout::AddItem( LayoutItem* pcItem, int nColumn, int nRow, int nColumnSpan, int nRowSpan )
{
	_AddItem( pcItem );
	GridCell& c = m->m_cCells[IndexOfItem( pcItem )];
	c.nColumn = std::max( 0, nColumn );
	c.nRow = std::max( 0, nRow );
	c.nColumnSpan = std::max( 1, nColumnSpan );
	c.nRowSpan = std::max( 1, nRowSpan );
	InvalidateLayout();
	return pcItem;
}

void GridLayout::ItemAdded( LayoutItem* pcItem, int nIndex )
{
	// Layout::AddView(): a row of its own at the bottom
	GridCell c = { 0, GetRowCount(), 1, 1 };
	m->m_cCells.insert( m->m_cCells.begin() + nIndex, c );
}

void GridLayout::ItemRemoved( LayoutItem* pcItem, int nIndex )
{
	m->m_cCells.erase( m->m_cCells.begin() + nIndex );
}

int GridLayout::GetColumnCount() const
{
	int n = 0;
	for( size_t i = 0; i < m->m_cCells.size(); ++i )
		n = std::max( n, m->m_cCells[i].nColumn + m->m_cCells[i].nColumnSpan );
	return n;
}

int GridLayout::GetRowCount() const
{
	int n = 0;
	for( size_t i = 0; i < m->m_cCells.size(); ++i )
		n = std::max( n, m->m_cCells[i].nRow + m->m_cCells[i].nRowSpan );
	return n;
}

void GridLayout::SetColumnWeight( int n, float v ) { m->Line( m->m_cColumns, n ).vWeight = v; InvalidateLayout(); }
void GridLayout::SetRowWeight( int n, float v ) { m->Line( m->m_cRows, n ).vWeight = v; InvalidateLayout(); }
void GridLayout::SetMinColumnWidth( int n, float v ) { m->Line( m->m_cColumns, n ).vMin = v; InvalidateLayout(); }
void GridLayout::SetMaxColumnWidth( int n, float v ) { m->Line( m->m_cColumns, n ).vMax = v; InvalidateLayout(); }
void GridLayout::SetMinRowHeight( int n, float v ) { m->Line( m->m_cRows, n ).vMin = v; InvalidateLayout(); }
void GridLayout::SetMaxRowHeight( int n, float v ) { m->Line( m->m_cRows, n ).vMax = v; InvalidateLayout(); }

void GridLayout::SetSpacing( float vHSpacing, float vVSpacing )
{
	m->m_vHSpacing = vHSpacing;
	m->m_vVSpacing = vVSpacing;
	InvalidateLayout();
}

// The columns (bVertical false) or rows: what their items need
static void grid_spans( GridLayout* pcGrid, const std::vector<GridCell>& cCells, std::vector<GridLine>& cLines,
						int nCount, bool bVertical, float vSpacing, std::vector<Span>& cSpans )
{
	cSpans.assign( nCount, Span() );
	std::vector<bool> cUsed( nCount, false );
	// One-line items first, then those spanning several: what they need over the lines' sum is shared out
	for( int nPass = 0; nPass < 2; ++nPass )
	{
		for( int i = 0; i < pcGrid->GetItemCount(); ++i )
		{
			LayoutItem* pcItem = pcGrid->GetItemAt( i );
			if( !pcItem->IsVisible() )
				continue;
			const int nFirst = bVertical ? cCells[i].nRow : cCells[i].nColumn;
			const int nSpan = bVertical ? cCells[i].nRowSpan : cCells[i].nColumnSpan;
			if( ( nSpan > 1 ) != ( nPass == 1 ) )
				continue;
			const float vMin = along( pcItem->GetLayoutMinSize(), bVertical );
			const float vMax = along( pcItem->GetLayoutMaxSize(), bVertical );
			const float vPref = along( pcItem->GetLayoutPreferredSize(), bVertical );
			if( nSpan == 1 )
			{
				Span& s = cSpans[nFirst];
				s.vMin = std::max( s.vMin, vMin );
				s.vPref = std::max( s.vPref, vPref );
				s.vMax = std::max( s.vMax, vMax );
				cUsed[nFirst] = true;
				continue;
			}
			float vHaveMin = vSpacing * ( nSpan - 1 ), vHavePref = vHaveMin;
			bool bCanGrow = false;
			for( int n = nFirst; n < nFirst + nSpan; ++n )
			{
				vHaveMin += cSpans[n].vMin;
				vHavePref += cSpans[n].vPref;
				bCanGrow = bCanGrow || cSpans[n].vMax > cSpans[n].vPref;
			}
			for( int n = nFirst; n < nFirst + nSpan; ++n )
			{
				Span& s = cSpans[n];
				if( vMin > vHaveMin )
					s.vMin += ( vMin - vHaveMin ) / nSpan;
				if( vPref > vHavePref )
					s.vPref += ( vPref - vHavePref ) / nSpan;
				if( !bCanGrow && vMax > vHavePref )
					s.vMax = SIZE_UNLIMITED;	// It grows, so they do
				cUsed[n] = true;
			}
		}
	}
	for( int n = 0; n < nCount; ++n )
	{
		Span& s = cSpans[n];
		const GridLine cLine = n < int( cLines.size() ) ? cLines[n] : GridLine();
		if( !cUsed[n] )
			s.vWeight = 0.0f;	// An empty one takes no space over
		else
			s.vWeight = cLine.vWeight;
		if( cLine.vMin >= 0.0f )
			s.vMin = std::max( s.vMin, cLine.vMin );
		if( cLine.vMax >= 0.0f )
			s.vMax = std::min( s.vMax, cLine.vMax );
		s.vMax = std::max( s.vMax, s.vMin );
		s.vPref = std::min( s.vMax, std::max( s.vMin, s.vPref ) );
	}
}

void GridLayout::DeriveSizes( Point* pcMin, Point* pcMax, Point* pcPreferred )
{
	float a[2][3] = { { 0, 0, 0 }, { 0, 0, 0 } };
	for( int nAxis = 0; nAxis < 2; ++nAxis )
	{
		const bool bVertical = nAxis == 1;
		const int nCount = bVertical ? GetRowCount() : GetColumnCount();
		const float vSpacing = _Spacing( bVertical ? m->m_vVSpacing : m->m_vHSpacing );
		std::vector<Span> cSpans;
		grid_spans( this, m->m_cCells, bVertical ? m->m_cRows : m->m_cColumns, nCount, bVertical, vSpacing, cSpans );
		for( int n = 0; n < nCount; ++n )
		{
			a[nAxis][0] += cSpans[n].vMin;
			a[nAxis][1] = add_sizes( a[nAxis][1], cSpans[n].vMax );
			a[nAxis][2] += cSpans[n].vPref;
		}
		if( nCount > 1 )
		{
			a[nAxis][0] += vSpacing * ( nCount - 1 );
			a[nAxis][1] = add_sizes( a[nAxis][1], vSpacing * ( nCount - 1 ) );
			a[nAxis][2] += vSpacing * ( nCount - 1 );
		}
	}
	*pcMin = Point( a[0][0], a[1][0] );
	*pcMax = Point( a[0][1], a[1][1] );
	*pcPreferred = Point( a[0][2], a[1][2] );
}

void GridLayout::DoLayout( const Rect& cContent )
{
	std::vector<float> acStarts[2], acLengths[2];
	float avSpacing[2];
	for( int nAxis = 0; nAxis < 2; ++nAxis )
	{
		const bool bVertical = nAxis == 1;
		const int nCount = bVertical ? GetRowCount() : GetColumnCount();
		avSpacing[nAxis] = _Spacing( bVertical ? m->m_vVSpacing : m->m_vHSpacing );
		std::vector<Span> cSpans;
		grid_spans( this, m->m_cCells, bVertical ? m->m_cRows : m->m_cColumns, nCount, bVertical, avSpacing[nAxis], cSpans );
		const float vLength = bVertical ? cContent.Height() + 1.0f : cContent.Width() + 1.0f;
		solve( cSpans, vLength - ( nCount > 1 ? avSpacing[nAxis] * ( nCount - 1 ) : 0.0f ), acLengths[nAxis] );
		float vPos = bVertical ? cContent.top : cContent.left;
		for( int n = 0; n < nCount; ++n )
		{
			acStarts[nAxis].push_back( vPos );
			vPos += acLengths[nAxis][n] + avSpacing[nAxis];
		}
	}
	for( int i = 0; i < GetItemCount(); ++i )
	{
		LayoutItem* pcItem = GetItemAt( i );
		if( !pcItem->IsVisible() )
			continue;
		const GridCell& c = m->m_cCells[i];
		const int nLastColumn = c.nColumn + c.nColumnSpan - 1, nLastRow = c.nRow + c.nRowSpan - 1;
		Rect cCell( floorf( acStarts[0][c.nColumn] ), floorf( acStarts[1][c.nRow] ),
					floorf( acStarts[0][nLastColumn] + acLengths[0][nLastColumn] ) - 1.0f,
					floorf( acStarts[1][nLastRow] + acLengths[1][nLastRow] ) - 1.0f );
		_Place( pcItem, cCell );
	}
}

// ------------------------------------------------------------------
// CardLayout

class CardLayout::Private
{
public:
	int m_nVisible;
	std::vector<bool> m_cHiddenByUs;
};

CardLayout::CardLayout()
{
	m = new Private;
	m->m_nVisible = -1;
}

CardLayout::~CardLayout()
{
	delete m;
}

LayoutItem* CardLayout::AddView( View* pcView ) { return _AddItem( new ViewItem( pcView ) ); }
LayoutItem* CardLayout::AddItem( LayoutItem* pcItem ) { return _AddItem( pcItem ); }

void CardLayout::ItemAdded( LayoutItem* pcItem, int nIndex )
{
	m->m_cHiddenByUs.insert( m->m_cHiddenByUs.begin() + nIndex, false );
	if( m->m_nVisible < 0 )
		m->m_nVisible = nIndex;
	else if( nIndex <= m->m_nVisible )
		m->m_nVisible++;
	_ShowItems();
}

void CardLayout::ItemRemoved( LayoutItem* pcItem, int nIndex )
{
	if( m->m_cHiddenByUs[nIndex] && pcItem->GetView() != NULL )
		pcItem->GetView()->Show( true );
	m->m_cHiddenByUs.erase( m->m_cHiddenByUs.begin() + nIndex );
	if( m->m_nVisible == nIndex )
		m->m_nVisible = GetItemCount() > 0 ? std::min( nIndex, GetItemCount() - 1 ) : -1;
	else if( m->m_nVisible > nIndex )
		m->m_nVisible--;
	_ShowItems();
}

void CardLayout::SetVisibleItem( int nIndex )
{
	if( nIndex < 0 || nIndex >= GetItemCount() || nIndex == m->m_nVisible )
		return;
	m->m_nVisible = nIndex;
	_ShowItems();
	InvalidateLayout();
}

int CardLayout::GetVisibleIndex() const
{
	return m->m_nVisible;
}

// The shown card's view shown, the others hidden (views in nested layouts stay as they are)
void CardLayout::_ShowItems()
{
	for( int i = 0; i < GetItemCount(); ++i )
	{
		View* pcView = GetItemAt( i )->GetView();
		if( pcView == NULL )
			continue;
		const bool bShow = i == m->m_nVisible;
		if( bShow == !m->m_cHiddenByUs[i] )
			continue;
		m->m_cHiddenByUs[i] = !bShow;
		pcView->Show( bShow );
	}
}

void CardLayout::DeriveSizes( Point* pcMin, Point* pcMax, Point* pcPreferred )
{
	Point cMin( 0.0f, 0.0f ), cMax( 0.0f, 0.0f ), cPref( 0.0f, 0.0f );
	for( int i = 0; i < GetItemCount(); ++i )
	{
		LayoutItem* pcItem = GetItemAt( i );
		const Point a = pcItem->GetLayoutMinSize(), b = pcItem->GetLayoutMaxSize(), c = pcItem->GetLayoutPreferredSize();
		cMin = Point( std::max( cMin.x, a.x ), std::max( cMin.y, a.y ) );
		cMax = Point( std::max( cMax.x, b.x ), std::max( cMax.y, b.y ) );
		cPref = Point( std::max( cPref.x, c.x ), std::max( cPref.y, c.y ) );
	}
	*pcMin = cMin;
	*pcMax = cMax;
	*pcPreferred = cPref;
}

void CardLayout::DoLayout( const Rect& cContent )
{
	// Every card in place, so the next one shown is ready
	for( int i = 0; i < GetItemCount(); ++i )
		_Place( GetItemAt( i ), cContent );
}
