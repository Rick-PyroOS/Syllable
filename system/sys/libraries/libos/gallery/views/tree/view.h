#ifndef __TREE__VIEW_H
#define __TREE__VIEW_H

#include "../baseview.h"
#include "../../defines.h"

#include <gui/itemlist.h>
#include <gui/itemmodel.h>
#include <gui/stringview.h>

/* os::ItemList over a TreeItemModel: on the left a small project tree,
   built up front; on the right /system, read a folder at a time as its
   nodes open (SetPopulateFunction()), as a table with a size column */
class TreeLayoutView : public BaseView {
public:
	TreeLayoutView(const os::Rect&);
	~TreeLayoutView();
private:
	void layout();
	void alignmentChanged(os::alignment);
	void stateChanged(uint32 nState);
	void styleChanged(struct Style s);
	void reset(os::alignment alignment, os::state state);

	os::TreeItemModel* m_pcProject;
	os::TreeItemModel* m_pcFiles;
	os::ItemList* m_pcProjectList;
	os::ItemList* m_pcFileList;
	os::StringView* m_pcEvents;
};

#endif
