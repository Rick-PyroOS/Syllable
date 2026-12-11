/*  libos - ItemModel, LambdaItemModel and VectorItemModel
 *  Copyright (C) 2026 The Pyro developers
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#include <gui/itemmodel.h>
#include "itemlistcore.h"

#include <algorithm>
#include <map>
#include <ctype.h>

using namespace os;

ItemModel::ItemModel()
{
}

ItemModel::~ItemModel()
{
	// A model that dies before its lists (a member of the view or window
	// that holds them) leaves them nothing to call
	std::vector<ItemModelListener*> cListeners;
	cListeners.swap( m_cListeners );
	for( size_t i = 0; i < cListeners.size(); ++i )
		cListeners[i]->ModelDeleted();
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

bool ItemModel::IsTree() const
{
	return false;
}

bool ItemModel::SetExpanded( ItemIndex nIndex, bool bExpanded )
{
	return false;
}

ItemIndex ItemModel::GetParent( ItemIndex nIndex ) const
{
	return -1;
}

bool ItemModel::SetChecked( ItemIndex nIndex, bool bChecked )
{
	return false;
}

bool ItemModel::SortRows( int nColumn, bool bAscending, std::vector<ItemIndex>* pcOldIndices )
{
	return false;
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
			int n = itemlist::natural_compare( column_text( m_cItems[a], nColumn ).c_str(), column_text( m_cItems[b], nColumn ).c_str() );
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

bool VectorItemModel::SortRows( int nColumn, bool bAscending, std::vector<ItemIndex>* pcOldIndices )
{
	Sort( nColumn, bAscending, pcOldIndices );
	return true;
}

bool VectorItemModel::SetChecked( ItemIndex nIndex, bool bChecked )
{
	if( nIndex < 0 || nIndex >= ( int )m_cItems.size() || m_cItems[nIndex].eCheck == ItemData::CHECK_NONE )
		return false;
	m_cItems[nIndex].eCheck = bChecked ? ItemData::CHECK_ON : ItemData::CHECK_OFF;
	NotifyChanged( nIndex, 1 );
	return true;
}

// ===========================================================================
// TreeItemModel

struct TreeItemModel::Node
{
	ItemData sData;
	Node* pcParent;
	std::vector<Node*> cChildren;
	int nDepth;
	bool bExpanded;
	bool bHasChildren;	// shows an expander before it has children
	bool bPopulated;	// the populate function ran for it

	Node() : pcParent( NULL ), nDepth( 0 ), bExpanded( false ), bHasChildren( false ), bPopulated( false ) {}
	~Node()
	{
		for( size_t i = 0; i < cChildren.size(); ++i )
			delete cChildren[i];
	}
	bool ShowsExpander() const { return bHasChildren || !cChildren.empty(); }
};

class TreeItemModel::Private
{
public:
	Node cRoot;			// the invisible top: its children are the top level
	std::vector<Node*> cVisible;	// the rows, in order
	PopulateFunction fnPopulate;
	int nUpdateDepth;
	int nSortColumn;		// the last Sort(), for children read later; -1: none
	bool bSortAscending;

	Private() : nUpdateDepth( 0 ), nSortColumn( -1 ), bSortAscending( true )
	{
		cRoot.nDepth = -1;
		cRoot.bExpanded = true;
		cRoot.bPopulated = true;
	}

	// Is the node shown: every parent up to the root is expanded
	bool IsShown( const Node* pcNode ) const
	{
		for( const Node* p = pcNode->pcParent; p != NULL; p = p->pcParent )
			if( !p->bExpanded )
				return false;
		return true;
	}
	// Add pcNode's open subtree (not pcNode) to cOut
	void CollectOpen( const Node* pcNode, std::vector<Node*>* pcOut ) const
	{
		if( !pcNode->bExpanded )
			return;
		for( size_t i = 0; i < pcNode->cChildren.size(); ++i )
		{
			pcOut->push_back( pcNode->cChildren[i] );
			CollectOpen( pcNode->cChildren[i], pcOut );
		}
	}
	void Rebuild()
	{
		cVisible.clear();
		CollectOpen( &cRoot, &cVisible );
	}
	// The row of a shown node: a search outward from nHint (or the start)
	int Find( const Node* pcNode ) const
	{
		for( size_t i = 0; i < cVisible.size(); ++i )
			if( cVisible[i] == pcNode )
				return i;
		return -1;
	}
	// The rows taken by a shown node's open subtree, after its row
	int SubtreeRows( int nIndex ) const
	{
		int nDepth = cVisible[nIndex]->nDepth;
		int n = nIndex + 1;
		while( n < ( int )cVisible.size() && cVisible[n]->nDepth > nDepth )
			n++;
		return n - nIndex - 1;
	}
};

TreeItemModel::TreeItemModel()
{
	m = new Private;
}

TreeItemModel::~TreeItemModel()
{
	delete m;
}

TreeItemModel::Node* TreeItemModel::AddNode( Node* pcParent, const ItemData& sItem, bool bHasChildren )
{
	if( pcParent == NULL )
		pcParent = &m->cRoot;
	Node* pcNode = new Node;
	pcNode->sData = sItem;
	pcNode->pcParent = pcParent;
	pcNode->nDepth = pcParent->nDepth + 1;
	pcNode->bHasChildren = bHasChildren;
	bool bHadExpander = pcParent->ShowsExpander();
	pcParent->cChildren.push_back( pcNode );
	if( m->nUpdateDepth > 0 )
		return pcNode;

	bool bParentShown = ( pcParent == &m->cRoot ) || m->IsShown( pcParent );
	int nParent = ( pcParent == &m->cRoot ) ? -1 : ( bParentShown ? m->Find( pcParent ) : -1 );
	if( bParentShown && pcParent->bExpanded )
	{
		// After the parent's open subtree, which the new node now ends
		int nAt = ( nParent < 0 ) ? m->cVisible.size() : nParent + 1 + m->SubtreeRows( nParent );
		m->cVisible.insert( m->cVisible.begin() + nAt, pcNode );
		NotifyInserted( nAt, 1 );
	}
	else if( nParent >= 0 && !bHadExpander )
		NotifyChanged( nParent, 1 );	// its expander appears
	return pcNode;
}

TreeItemModel::Node* TreeItemModel::AddNode( Node* pcParent, const String& cTitle, Bitmap* pcIcon, bool bHasChildren )
{
	ItemData sItem;
	sItem.cTitle = cTitle;
	sItem.pcIcon = pcIcon;
	return AddNode( pcParent, sItem, bHasChildren );
}

void TreeItemModel::RemoveNode( Node* pcNode )
{
	if( pcNode == NULL || pcNode == &m->cRoot )
		return;
	Node* pcParent = pcNode->pcParent;
	int nIndex = m->nUpdateDepth > 0 ? -1 : m->Find( pcNode );
	int nRows = nIndex >= 0 ? 1 + m->SubtreeRows( nIndex ) : 0;
	pcParent->cChildren.erase( std::find( pcParent->cChildren.begin(), pcParent->cChildren.end(), pcNode ) );
	if( nRows > 0 )
		m->cVisible.erase( m->cVisible.begin() + nIndex, m->cVisible.begin() + nIndex + nRows );
	delete pcNode;
	if( nRows > 0 )
		NotifyRemoved( nIndex, nRows );
	if( m->nUpdateDepth == 0 && pcParent != &m->cRoot && !pcParent->ShowsExpander() )
	{
		int nParent = m->Find( pcParent );
		if( nParent >= 0 )
			NotifyChanged( nParent, 1 );	// its expander goes
	}
}

void TreeItemModel::Clear()
{
	for( size_t i = 0; i < m->cRoot.cChildren.size(); ++i )
		delete m->cRoot.cChildren[i];
	m->cRoot.cChildren.clear();
	m->cVisible.clear();
	if( m->nUpdateDepth == 0 )
		NotifyReset();
}

static void sort_children( TreeItemModel::Node* pcNode, int nColumn, bool bAscending );

void TreeItemModel::SetExpanded( Node* pcNode, bool bExpanded )
{
	if( pcNode == NULL || pcNode == &m->cRoot || pcNode->bExpanded == bExpanded )
		return;
	if( bExpanded && pcNode->bHasChildren && !pcNode->bPopulated && m->fnPopulate )
	{
		// The children are added while it is closed: no rows change yet
		pcNode->bPopulated = true;
		m->nUpdateDepth++;
		m->fnPopulate( *this, pcNode );
		m->nUpdateDepth--;
		// Children read after a Sort() go in its order too
		if( m->nSortColumn >= 0 )
			sort_children( pcNode, m->nSortColumn, m->bSortAscending );
	}
	pcNode->bPopulated = true;
	int nIndex = ( m->nUpdateDepth == 0 && m->IsShown( pcNode ) ) ? m->Find( pcNode ) : -1;
	if( !bExpanded && nIndex >= 0 )
	{
		int nRows = m->SubtreeRows( nIndex );
		pcNode->bExpanded = false;
		if( nRows > 0 )
		{
			m->cVisible.erase( m->cVisible.begin() + nIndex + 1, m->cVisible.begin() + nIndex + 1 + nRows );
			NotifyRemoved( nIndex + 1, nRows );
		}
		NotifyChanged( nIndex, 1 );
		return;
	}
	pcNode->bExpanded = bExpanded;
	if( nIndex < 0 )
		return;
	std::vector<Node*> cOpen;
	m->CollectOpen( pcNode, &cOpen );
	m->cVisible.insert( m->cVisible.begin() + nIndex + 1, cOpen.begin(), cOpen.end() );
	NotifyChanged( nIndex, 1 );
	if( !cOpen.empty() )
		NotifyInserted( nIndex + 1, cOpen.size() );
}

bool TreeItemModel::IsExpanded( const Node* pcNode ) const
{
	return pcNode != NULL && pcNode->bExpanded;
}

static void expand_all( TreeItemModel& cModel, TreeItemModel::Node* pcNode )
{
	for( int i = 0; i < cModel.GetChildCount( pcNode ); ++i )
	{
		TreeItemModel::Node* pcChild = cModel.GetChild( pcNode, i );
		cModel.SetExpanded( pcChild, true );
		expand_all( cModel, pcChild );
	}
}

void TreeItemModel::ExpandAll()
{
	BeginUpdate();
	expand_all( *this, NULL );
	EndUpdate();
}

void TreeItemModel::SetPopulateFunction( PopulateFunction fnPopulate )
{
	m->fnPopulate = fnPopulate;
}

void TreeItemModel::BeginUpdate()
{
	m->nUpdateDepth++;
}

void TreeItemModel::EndUpdate()
{
	if( m->nUpdateDepth > 0 && --m->nUpdateDepth == 0 )
	{
		m->Rebuild();
		NotifyReset();
	}
}

const ItemData& TreeItemModel::GetData( const Node* pcNode ) const
{
	return pcNode->sData;
}

void TreeItemModel::SetData( Node* pcNode, const ItemData& sItem )
{
	pcNode->sData = sItem;
	int nIndex = m->nUpdateDepth == 0 ? m->Find( pcNode ) : -1;
	if( nIndex >= 0 )
		NotifyChanged( nIndex, 1 );
}

TreeItemModel::Node* TreeItemModel::GetParentNode( const Node* pcNode ) const
{
	if( pcNode == NULL || pcNode->pcParent == &m->cRoot )
		return NULL;
	return pcNode->pcParent;
}

int TreeItemModel::GetChildCount( const Node* pcNode ) const
{
	return ( pcNode == NULL ? &m->cRoot : pcNode )->cChildren.size();
}

TreeItemModel::Node* TreeItemModel::GetChild( const Node* pcNode, int nIndex ) const
{
	const Node* p = pcNode == NULL ? &m->cRoot : pcNode;
	if( nIndex < 0 || nIndex >= ( int )p->cChildren.size() )
		return NULL;
	return p->cChildren[nIndex];
}

int TreeItemModel::GetDepth( const Node* pcNode ) const
{
	return pcNode != NULL ? pcNode->nDepth : -1;
}

TreeItemModel::Node* TreeItemModel::GetNode( ItemIndex nIndex ) const
{
	if( nIndex < 0 || nIndex >= ( int )m->cVisible.size() )
		return NULL;
	return m->cVisible[nIndex];
}

ItemIndex TreeItemModel::IndexOf( const Node* pcNode ) const
{
	if( pcNode == NULL || !m->IsShown( pcNode ) )
		return -1;
	return m->Find( pcNode );
}

int TreeItemModel::GetCount() const
{
	return m->cVisible.size();
}

void TreeItemModel::GetItem( ItemIndex nIndex, ItemData* psItem ) const
{
	const Node* pcNode = m->cVisible[nIndex];
	*psItem = pcNode->sData;
	psItem->nIndent = pcNode->nDepth;
	if( !pcNode->ShowsExpander() || ( pcNode->bPopulated && pcNode->cChildren.empty() ) )
		psItem->eExpander = ItemData::EXPANDER_NONE;
	else
		psItem->eExpander = pcNode->bExpanded ? ItemData::EXPANDER_EXPANDED : ItemData::EXPANDER_COLLAPSED;
}

String TreeItemModel::GetSearchText( ItemIndex nIndex ) const
{
	return m->cVisible[nIndex]->sData.cTitle;
}

bool TreeItemModel::IsTree() const
{
	return true;
}

bool TreeItemModel::SetExpanded( ItemIndex nIndex, bool bExpanded )
{
	Node* pcNode = GetNode( nIndex );
	if( pcNode == NULL || !pcNode->ShowsExpander() )
		return false;
	SetExpanded( pcNode, bExpanded );
	return true;
}

ItemIndex TreeItemModel::GetParent( ItemIndex nIndex ) const
{
	if( nIndex < 0 || nIndex >= ( int )m->cVisible.size() )
		return -1;
	int nDepth = m->cVisible[nIndex]->nDepth;
	for( int i = nIndex - 1; i >= 0; --i )
		if( m->cVisible[i]->nDepth < nDepth )
			return i;
	return -1;
}

bool TreeItemModel::SetChecked( ItemIndex nIndex, bool bChecked )
{
	Node* pcNode = GetNode( nIndex );
	if( pcNode == NULL || pcNode->sData.eCheck == ItemData::CHECK_NONE )
		return false;
	pcNode->sData.eCheck = bChecked ? ItemData::CHECK_ON : ItemData::CHECK_OFF;
	NotifyChanged( nIndex, 1 );
	return true;
}

static void sort_children( TreeItemModel::Node* pcNode, int nColumn, bool bAscending )
{
	std::stable_sort( pcNode->cChildren.begin(), pcNode->cChildren.end(), [&]( TreeItemModel::Node* a, TreeItemModel::Node* b ) {
		int n = itemlist::natural_compare( column_text( a->sData, nColumn ).c_str(), column_text( b->sData, nColumn ).c_str() );
		return bAscending ? n < 0 : n > 0;
	} );
	for( size_t i = 0; i < pcNode->cChildren.size(); ++i )
		sort_children( pcNode->cChildren[i], nColumn, bAscending );
}

void TreeItemModel::Sort( int nColumn, bool bAscending )
{
	SortRows( nColumn, bAscending, NULL );
}

bool TreeItemModel::SortRows( int nColumn, bool bAscending, std::vector<ItemIndex>* pcOldIndices )
{
	std::vector<Node*> cBefore = m->cVisible;
	m->nSortColumn = nColumn;
	m->bSortAscending = bAscending;
	sort_children( &m->cRoot, nColumn, bAscending );
	m->Rebuild();
	if( pcOldIndices != NULL )
	{
		std::map<const Node*, ItemIndex> cWas;
		for( size_t i = 0; i < cBefore.size(); ++i )
			cWas[cBefore[i]] = i;
		pcOldIndices->resize( m->cVisible.size() );
		for( size_t i = 0; i < m->cVisible.size(); ++i )
			( *pcOldIndices )[i] = cWas[m->cVisible[i]];
	}
	if( m->nUpdateDepth == 0 )
		NotifyReset();
	return true;
}
