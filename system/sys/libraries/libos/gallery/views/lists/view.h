#ifndef __LISTS_AND_TREES__VIEW__H
#define __LISTS_AND_TREES__VIEW__H

#include "../baseview.h"

#include <gui/itemlist.h>
#include <gui/itemmodel.h>
#include <gui/directoryview.h>
#include <gui/stringview.h>

#include "../../defines.h"

/* What ListView and TreeView did, on os::ItemList: a sortable table with
   check-box rows and resizable columns, a tree with check boxes, and
   DirectoryView (now a FolderView) on /system.  Multi-select with Shift,
   Ctrl or a rectangle; the page's Disabled state disables all three */
class ListsAndTreesLayoutView : public BaseView{
public:
	ListsAndTreesLayoutView(const os::Rect&);
	~ListsAndTreesLayoutView();
private:
	os::VectorItemModel* m_pcTable;
	os::TreeItemModel* m_pcTree;
	os::ItemList* m_pcTableList;
	os::ItemList* m_pcTreeList;
	os::DirectoryView* m_pcDirectory;
	os::StringView* m_pcEvents;
private:
	void layout();
	void alignmentChanged(os::alignment);
	void stateChanged(uint32 nState);
	void styleChanged(struct Style s);
	void reset(os::alignment alignment, os::state state);
};

#endif
