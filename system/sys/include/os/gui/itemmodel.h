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
	Kind eKind;
	bool bEnabled;
	void* pUserData;	///< the app's
	/** The text of columns 1, 2, ... in a list with columns (column 0 is
	 *  the icon, the title and the subtitle); ItemList::AddColumn() */
	std::vector<String> cCells;

	ItemData() : pcIcon( NULL ), eKind( ROW ), bEnabled( true ), pUserData( NULL ) {}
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

private:
	std::vector<ItemData> m_cItems;
	int m_nSections;
};

}

#endif	// __F_GUI_ITEMMODEL_H__
