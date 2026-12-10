/*  libos - SizedItemList: an ItemList that asks a layout for a set size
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

#ifndef __F_GUI_SIZEDITEMLIST_H__
#define __F_GUI_SIZEDITEMLIST_H__

#include <gui/itemlist.h>

namespace os
{

/** \internal An ItemList whose smallest size is cSize, not ItemList's five
 *  rows 300 points wide: for libos's own dialogs (the font requester, the
 *  storage dialogs), which were laid out round the old list's size */
class SizedItemList : public ItemList
{
public:
	SizedItemList( const Rect& cFrame, const String& cName, ItemModel* pcModel, const Point& cSize,
		       uint32 nResizeMask = CF_FOLLOW_ALL )
		: ItemList( cFrame, cName, pcModel, nResizeMask ), m_cSize( cSize ) {}
	void SetMinSize( const Point& cSize ) { m_cSize = cSize; }
	virtual Point GetPreferredSize( bool bLargest ) const
	{
		return bLargest ? ItemList::GetPreferredSize( true ) : m_cSize;
	}
private:
	Point m_cSize;
};

}

#endif	// __F_GUI_SIZEDITEMLIST_H__
