/*  libos - ItemModel, LambdaItemModel and VectorItemModel
 *  Copyright (C) 2026 The Pyro developers
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#include <gui/itemmodel.h>

#include <algorithm>
#include <ctype.h>

using namespace os;

ItemModel::ItemModel()
{
}

ItemModel::~ItemModel()
{
}

bool ItemModel::IsSection( ItemIndex nIndex ) const
{
	ItemData sItem;
	GetItem( nIndex, &sItem );
	return sItem.eKind == ItemData::SECTION;
}

bool ItemModel::HasSections() const
{
	return false;
}

String ItemModel::GetSearchText( ItemIndex nIndex ) const
{
	ItemData sItem;
	GetItem( nIndex, &sItem );
	return sItem.cTitle;
}

void ItemModel::AddListener( ItemModelListener* pcListener )
{
	if( std::find( m_cListeners.begin(), m_cListeners.end(), pcListener ) == m_cListeners.end() )
		m_cListeners.push_back( pcListener );
}

void ItemModel::RemoveListener( ItemModelListener* pcListener )
{
	m_cListeners.erase( std::remove( m_cListeners.begin(), m_cListeners.end(), pcListener ), m_cListeners.end() );
}

// A copy, so a listener can remove itself while it is told
void ItemModel::NotifyInserted( ItemIndex nFirst, int nCount )
{
	std::vector<ItemModelListener*> c = m_cListeners;
	for( size_t i = 0; i < c.size(); ++i )
		c[i]->ItemsInserted( nFirst, nCount );
}

void ItemModel::NotifyRemoved( ItemIndex nFirst, int nCount )
{
	std::vector<ItemModelListener*> c = m_cListeners;
	for( size_t i = 0; i < c.size(); ++i )
		c[i]->ItemsRemoved( nFirst, nCount );
}

void ItemModel::NotifyChanged( ItemIndex nFirst, int nCount )
{
	std::vector<ItemModelListener*> c = m_cListeners;
	for( size_t i = 0; i < c.size(); ++i )
		c[i]->ItemsChanged( nFirst, nCount );
}

void ItemModel::NotifyReset()
{
	std::vector<ItemModelListener*> c = m_cListeners;
	for( size_t i = 0; i < c.size(); ++i )
		c[i]->ModelReset();
}

// --- LambdaItemModel ---------------------------------------------------------

LambdaItemModel::LambdaItemModel( CountFunction fnCount, ItemFunction fnItem, SectionFunction fnIsSection )
	: m_fnCount( fnCount ), m_fnItem( fnItem ), m_fnIsSection( fnIsSection )
{
}

LambdaItemModel::~LambdaItemModel()
{
}

int LambdaItemModel::GetCount() const
{
	return m_fnCount ? m_fnCount() : 0;
}

void LambdaItemModel::GetItem( ItemIndex nIndex, ItemData* psItem ) const
{
	if( m_fnItem )
		m_fnItem( nIndex, psItem );
}

bool LambdaItemModel::IsSection( ItemIndex nIndex ) const
{
	return m_fnIsSection ? m_fnIsSection( nIndex ) : false;
}

bool LambdaItemModel::HasSections() const
{
	return ( bool )m_fnIsSection;
}

// --- VectorItemModel ---------------------------------------------------------

VectorItemModel::VectorItemModel() : m_nSections( 0 )
{
}

VectorItemModel::~VectorItemModel()
{
}

ItemIndex VectorItemModel::Add( const ItemData& sItem )
{
	Insert( m_cItems.size(), sItem );
	return m_cItems.size() - 1;
}

ItemIndex VectorItemModel::AddRow( const String& cTitle, const String& cSubtitle )
{
	ItemData sItem;
	sItem.cTitle = cTitle;
	sItem.cSubtitle = cSubtitle;
	return Add( sItem );
}

ItemIndex VectorItemModel::AddRow( const std::vector<String>& cColumns )
{
	ItemData sItem;
	if( !cColumns.empty() )
	{
		sItem.cTitle = cColumns[0];
		sItem.cCells.assign( cColumns.begin() + 1, cColumns.end() );
	}
	return Add( sItem );
}

ItemIndex VectorItemModel::AddSection( const String& cTitle )
{
	ItemData sItem;
	sItem.cTitle = cTitle;
	sItem.eKind = ItemData::SECTION;
	return Add( sItem );
}

void VectorItemModel::Insert( ItemIndex nIndex, const ItemData& sItem )
{
	m_cItems.insert( m_cItems.begin() + nIndex, sItem );
	if( sItem.eKind == ItemData::SECTION )
		m_nSections++;
	NotifyInserted( nIndex, 1 );
}

void VectorItemModel::Remove( ItemIndex nIndex, int nCount )
{
	for( int i = nIndex; i < nIndex + nCount; ++i )
		if( m_cItems[i].eKind == ItemData::SECTION )
			m_nSections--;
	m_cItems.erase( m_cItems.begin() + nIndex, m_cItems.begin() + nIndex + nCount );
	NotifyRemoved( nIndex, nCount );
}

void VectorItemModel::Set( ItemIndex nIndex, const ItemData& sItem )
{
	m_nSections += ( sItem.eKind == ItemData::SECTION ) - ( m_cItems[nIndex].eKind == ItemData::SECTION );
	m_cItems[nIndex] = sItem;
	NotifyChanged( nIndex, 1 );
}

const ItemData& VectorItemModel::At( ItemIndex nIndex ) const
{
	return m_cItems[nIndex];
}

void VectorItemModel::Assign( const std::vector<ItemData>& cItems )
{
	m_cItems = cItems;
	m_nSections = 0;
	for( size_t i = 0; i < m_cItems.size(); ++i )
		if( m_cItems[i].eKind == ItemData::SECTION )
			m_nSections++;
	NotifyReset();
}

void VectorItemModel::Clear()
{
	m_cItems.clear();
	m_nSections = 0;
	NotifyReset();
}

int VectorItemModel::GetCount() const
{
	return m_cItems.size();
}

void VectorItemModel::GetItem( ItemIndex nIndex, ItemData* psItem ) const
{
	*psItem = m_cItems[nIndex];
}

bool VectorItemModel::IsSection( ItemIndex nIndex ) const
{
	return m_cItems[nIndex].eKind == ItemData::SECTION;
}

bool VectorItemModel::HasSections() const
{
	return m_nSections > 0;
}

String VectorItemModel::GetSearchText( ItemIndex nIndex ) const
{
	return m_cItems[nIndex].cTitle;
}

// Compares the way people read: runs of digits by their value, the rest
// without case ("file9" < "file10", "9 KB" < "10 KB")
static int natural_compare( const char* a, const char* b )
{
	while( *a != 0 && *b != 0 )
	{
		if( isdigit( ( unsigned char )*a ) && isdigit( ( unsigned char )*b ) )
		{
			while( *a == '0' )
				a++;
			while( *b == '0' )
				b++;
			const char* pa = a;
			const char* pb = b;
			while( isdigit( ( unsigned char )*pa ) )
				pa++;
			while( isdigit( ( unsigned char )*pb ) )
				pb++;
			if( pa - a != pb - b )
				return ( pa - a ) < ( pb - b ) ? -1 : 1;
			for( ; a < pa; a++, b++ )
				if( *a != *b )
					return *a < *b ? -1 : 1;
			continue;
		}
		int ca = tolower( ( unsigned char )*a );
		int cb = tolower( ( unsigned char )*b );
		if( ca != cb )
			return ca < cb ? -1 : 1;
		a++;
		b++;
	}
	if( *a == 0 && *b == 0 )
		return 0;
	return *a == 0 ? -1 : 1;
}

static const String& column_text( const ItemData& sItem, int nColumn )
{
	static const String cEmpty;
	if( nColumn <= 0 )
		return sItem.cTitle;
	if( nColumn - 1 < ( int )sItem.cCells.size() )
		return sItem.cCells[nColumn - 1];
	return cEmpty;
}

void VectorItemModel::Sort( int nColumn, bool bAscending, std::vector<ItemIndex>* pcOldIndices )
{
	std::vector<ItemIndex> cOrder( m_cItems.size() );
	for( size_t i = 0; i < cOrder.size(); ++i )
		cOrder[i] = i;
	// Each run of rows between sections on its own
	size_t nStart = 0;
	while( nStart < cOrder.size() )
	{
		while( nStart < cOrder.size() && m_cItems[nStart].eKind == ItemData::SECTION )
			nStart++;
		size_t nEnd = nStart;
		while( nEnd < cOrder.size() && m_cItems[nEnd].eKind != ItemData::SECTION )
			nEnd++;
		std::stable_sort( cOrder.begin() + nStart, cOrder.begin() + nEnd, [&]( ItemIndex a, ItemIndex b ) {
			int n = natural_compare( column_text( m_cItems[a], nColumn ).c_str(), column_text( m_cItems[b], nColumn ).c_str() );
			return bAscending ? n < 0 : n > 0;
		} );
		nStart = nEnd;
	}
	std::vector<ItemData> cSorted;
	cSorted.reserve( m_cItems.size() );
	for( size_t i = 0; i < cOrder.size(); ++i )
		cSorted.push_back( m_cItems[cOrder[i]] );
	m_cItems.swap( cSorted );
	if( pcOldIndices != NULL )
		pcOldIndices->swap( cOrder );
	NotifyReset();
}
