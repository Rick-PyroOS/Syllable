#ifndef __TABLE__VIEW_H
#define __TABLE__VIEW_H

#include "../baseview.h"
#include "../../defines.h"

#include <gui/itemlist.h>
#include <gui/itemmodel.h>
#include <gui/stringview.h>

/* os::ItemList with columns: a file table from a VectorItemModel, in two
   sections.  Click a column title to sort (each section on its own, numbers
   by value), click again to reverse; drag a title's right edge to resize */
class TableLayoutView : public BaseView {
public:
	TableLayoutView(const os::Rect&);
	~TableLayoutView();
private:
	void layout();
	void alignmentChanged(os::alignment);
	void stateChanged(uint32 nState);
	void styleChanged(struct Style s);
	void reset(os::alignment alignment, os::state state);

	os::VectorItemModel* m_pcFiles;
	os::ItemList* m_pcTable;
	os::StringView* m_pcEvents;
};

#endif
