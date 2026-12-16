/*  libos - ItemModel: the data behind an ItemList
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
 */

#ifndef __F_GUI_ITEMMODEL_H__
#define __F_GUI_ITEMMODEL_H__

#include <atheos/types.h>
#include <util/string.h>

#include <functional>
#include <vector>

namespace os
{

class Bitmap;
class Image;

typedef int ItemIndex;

/** What one row shows.  An ItemList asks the model for it as it paints, and
 *  keeps nothing: fill it in fresh each time. */
struct ItemData
{
	enum Kind
	{
		ROW,		///< a selectable row
		SECTION		///< a section header, not selectable
	};

	String cTitle;
	String cSubtitle;	///< a second, quieter line (optional)
	String cAccessory;	///< quiet text at the right end (optional)
	String cShortcut;	///< drawn as a key cap at the right end ("Ctrl+O", optional)
	Bitmap* pcIcon;		///< not owned; drawn scaled to the icon size (optional)
	/** Not owned; drawn in place of pcIcon (optional).  An os::VectorImage
	 *  stays sharp at any icon size, and a one-colour one is drawn in the
	 *  row's text colour (the selection's on a selected row). */
	Image* pcImage;
	Kind eKind;
	bool bEnabled;
	void* pUserData;	///< the app's
	/** The text of columns 1, 2, ... in a list with columns (column 0 is
	 *  the icon, the title and the subtitle); ItemList::AddColumn() */
	std::vector<String> cCells;

	/** A row in a tree: its open/close triangle */
	enum Expander
	{
		EXPANDER_NONE,		///< a leaf (in a tree, it still gets the room)
		EXPANDER_COLLAPSED,
		EXPANDER_EXPANDED
	};
	Expander eExpander;
	int nIndent;		///< the depth in a tree, 0 at the top

	/** A check box before the title (the row's own, apart from its
	 *  selection); ItemModel::SetChecked() changes it */
	enum Check
	{
		CHECK_NONE,	///< no check box
		CHECK_OFF,
		CHECK_ON
	};
	Check eCheck;

	ItemData() : pcIcon( NULL ), pcImage( NULL ), eKind( ROW ), bEnabled( true ), pUserData( NULL ), eExpander( EXPANDER_NONE ), nIndent( 0 ), eCheck( CHECK_NONE ) {}
};

/** Told about changes to an ItemModel.  ItemList is one. */
class ItemModelListener
{
public:
	virtual ~ItemModelListener() {}
	virtual void ItemsInserted( ItemIndex nFirst, int nCount ) = 0;
	virtual void ItemsRemoved( ItemIndex nFirst, int nCount ) = 0;
	virtual void ItemsChanged( ItemIndex nFirst, int nCount ) = 0;
	/** Everything changed: count, rows and order */
	virtual void ModelReset() = 0;
	/** The model is being deleted: forget it, and don't call it again
	 *  (not even RemoveListener()).  The default does nothing */
	virtual void ModelDeleted() {}
};

/** \brief The data behind an ItemList.
 * \ingroup gui
 * \par Description:
 *	The app owns the data; a model hands out one row at a time.  Subclass
 *	it (GetCount(), GetItem(), and IsSection() if there are sections),
 *	or use LambdaItemModel or VectorItemModel.  Tell the lists about
 *	changes with the Notify*() calls; a search refresh is one
 *	NotifyReset(), not n inserts.
 *****************************************************************************/
class ItemModel
{
public:
	ItemModel();
	virtual ~ItemModel();

	virtual int GetCount() const = 0;
	virtual void GetItem( ItemIndex nIndex, ItemData* psItem ) const = 0;
	/** Asked for every row on a reset when HasSections() is true, so
	 *  make it cheap.  The default asks GetItem(). */
	virtual bool IsSection( ItemIndex nIndex ) const;
	/** False (the default): no row is a section, and IsSection() is never asked */
	virtual bool HasSections() const;
	/** For type-to-select; the default is GetItem()'s title */
	virtual String GetSearchText( ItemIndex nIndex ) const;

	/** True for a tree: rows are indented by ItemData::nIndent and get room
	 *  for an expander.  The default is false */
	virtual bool IsTree() const;
	/** Open or close a row's children (a tree); false if it has none.
	 *  The default does nothing */
	virtual bool SetExpanded( ItemIndex nIndex, bool bExpanded );
	/** A tree row's parent row, or -1 (at the top, or not a tree) */
	virtual ItemIndex GetParent( ItemIndex nIndex ) const;
	/** Tick or clear a row's check box (ItemData::eCheck); false if the
	 *  row has none or the model can't change it.  The default does
	 *  nothing.  A model that changes it sends ItemsChanged() */
	virtual bool SetChecked( ItemIndex nIndex, bool bChecked );
	/** Sort the rows by column nColumn's text (column 0 is the title), as
	 *  a click on a column title asks; false if the model can't.  For each
	 *  new row, pcOldIndices (if not NULL) gets the row it was, so a list
	 *  can keep its selection.  The default does nothing */
	virtual bool SortRows( int nColumn, bool bAscending, std::vector<ItemIndex>* pcOldIndices );

	void AddListener( ItemModelListener* pcListener );
	void RemoveListener( ItemModelListener* pcListener );

	void NotifyInserted( ItemIndex nFirst, int nCount );
	void NotifyRemoved( ItemIndex nFirst, int nCount );
	void NotifyChanged( ItemIndex nFirst, int nCount );
	void NotifyReset();

private:
	ItemModel( const ItemModel& );
	ItemModel& operator=( const ItemModel& );

	std::vector<ItemModelListener*> m_cListeners;
	uint32 __reserved[4];
};

/** \brief A model made of two lambdas, so a small list needs no subclass.
 * \par Example:
 * \code
 *	os::LambdaItemModel cModel( [&]() { return int( cResults.size() ); },
 *		[&]( os::ItemIndex i, os::ItemData* p ) { p->cTitle = cResults[i].name; } );
 *	...
 *	cModel.NotifyReset();	// after cResults changed
 * \endcode
 *****************************************************************************/
class LambdaItemModel : public ItemModel
{
public:
	typedef std::function<int()> CountFunction;
	typedef std::function<void( ItemIndex, ItemData* )> ItemFunction;
	typedef std::function<bool( ItemIndex )> SectionFunction;

	/** fnIsSection may be empty: no sections */
	LambdaItemModel( CountFunction fnCount, ItemFunction fnItem, SectionFunction fnIsSection = SectionFunction() );
	~LambdaItemModel();

	virtual int GetCount() const;
	virtual void GetItem( ItemIndex nIndex, ItemData* psItem ) const;
	virtual bool IsSection( ItemIndex nIndex ) const;
	virtual bool HasSections() const;

private:
	CountFunction m_fnCount;
	ItemFunction m_fnItem;
	SectionFunction m_fnIsSection;
};

/** \brief A model that holds its rows in a vector. */
class VectorItemModel : public ItemModel
{
public:
	VectorItemModel();
	~VectorItemModel();

	ItemIndex Add( const ItemData& sItem );
	ItemIndex AddRow( const String& cTitle, const String& cSubtitle = String() );
	ItemIndex AddSection( const String& cTitle );
	/** A row for a list with columns: cColumns[0] is the title, the rest
	 *  go in ItemData::cCells */
	ItemIndex AddRow( const std::vector<String>& cColumns );
	void Insert( ItemIndex nIndex, const ItemData& sItem );
	void Remove( ItemIndex nIndex, int nCount = 1 );
	void Set( ItemIndex nIndex, const ItemData& sItem );
	const ItemData& At( ItemIndex nIndex ) const;
	/** Replace everything with one reset */
	void Assign( const std::vector<ItemData>& cItems );
	void Clear();
	/** Sort the rows of each section (sections keep their places) by
	 *  column nColumn's text, numbers by value ("9 KB" before "10 KB").
	 *  Stable.  Sends ModelReset().
	 * \param pcOldIndices if not NULL, gets for each new index the
	 *	index it had before, so a list can keep its selection */
	void Sort( int nColumn, bool bAscending, std::vector<ItemIndex>* pcOldIndices = NULL );

	virtual int GetCount() const;
	virtual void GetItem( ItemIndex nIndex, ItemData* psItem ) const;
	virtual bool IsSection( ItemIndex nIndex ) const;
	virtual bool HasSections() const;
	virtual String GetSearchText( ItemIndex nIndex ) const;
	virtual bool SetChecked( ItemIndex nIndex, bool bChecked );
	virtual bool SortRows( int nColumn, bool bAscending, std::vector<ItemIndex>* pcOldIndices );

private:
	std::vector<ItemData> m_cItems;
	int m_nSections;
};

}


namespace os
{

/** \brief A tree for ItemList: nodes with children that open and close.
 * \par Description:
 *	The list shows the nodes whose parents are all expanded, in order,
 *	indented by depth.  Expanding a node inserts its open subtree after it
 *	and collapsing removes it, so the list repaints only what changed.
 * \par
 *	For a big or slow tree (a file system), add a node with bHasChildren
 *	and no children, and give SetPopulateFunction(): it is called the
 *	first time the node opens, to add its children then.
 * \par
 *	Adding many nodes under an open parent costs O(visible rows) each;
 *	wrap a big build in BeginUpdate() / EndUpdate(), which send one reset.
 * \code
 *	TreeItemModel cTree;
 *	TreeItemModel::Node* pcDocs = cTree.AddNode( NULL, "Documents" );
 *	cTree.AddNode( pcDocs, "notes.txt" );
 *	cTree.SetExpanded( pcDocs, true );
 *	ItemList* pcList = new ItemList( Rect(), "tree", &cTree );
 * \endcode
 *****************************************************************************/
class TreeItemModel : public ItemModel
{
public:
	struct Node;
	typedef std::function<void( TreeItemModel& cModel, Node* pcNode )> PopulateFunction;

	TreeItemModel();
	~TreeItemModel();

	/** Add a node at the end of pcParent's children (NULL: at the top).
	 *  bHasChildren shows an expander before it has any (lazy children) */
	Node* AddNode( Node* pcParent, const ItemData& sItem, bool bHasChildren = false );
	Node* AddNode( Node* pcParent, const String& cTitle, Bitmap* pcIcon = NULL, bool bHasChildren = false );
	/** Remove a node and its subtree */
	void RemoveNode( Node* pcNode );
	void Clear();

	void SetExpanded( Node* pcNode, bool bExpanded );
	bool IsExpanded( const Node* pcNode ) const;
	/** Open every node that has children (populating as needed) */
	void ExpandAll();
	void SetPopulateFunction( PopulateFunction fnPopulate );

	void BeginUpdate();
	void EndUpdate();

	const ItemData& GetData( const Node* pcNode ) const;
	void SetData( Node* pcNode, const ItemData& sItem );
	Node* GetParentNode( const Node* pcNode ) const;
	int GetChildCount( const Node* pcNode ) const;	///< NULL: the top level
	Node* GetChild( const Node* pcNode, int nIndex ) const;
	int GetDepth( const Node* pcNode ) const;

	/** The node shown at a row, or NULL */
	Node* GetNode( ItemIndex nIndex ) const;
	/** The row a node is shown at, or -1 (a parent is collapsed) */
	ItemIndex IndexOf( const Node* pcNode ) const;

	/** Sort every node's children by column nColumn's text (column 0 is
	 *  the title), numbers by value; the tree's shape stays.  Sends
	 *  ModelReset() */
	void Sort( int nColumn, bool bAscending );

	// From ItemModel
	virtual int GetCount() const;
	virtual void GetItem( ItemIndex nIndex, ItemData* psItem ) const;
	virtual String GetSearchText( ItemIndex nIndex ) const;
	virtual bool IsTree() const;
	virtual bool SetExpanded( ItemIndex nIndex, bool bExpanded );
	virtual ItemIndex GetParent( ItemIndex nIndex ) const;
	virtual bool SetChecked( ItemIndex nIndex, bool bChecked );
	virtual bool SortRows( int nColumn, bool bAscending, std::vector<ItemIndex>* pcOldIndices );

private:
	TreeItemModel( const TreeItemModel& );
	TreeItemModel& operator=( const TreeItemModel& );

	class Private;
	Private* m;
};

}

#endif	// __F_GUI_ITEMMODEL_H__
