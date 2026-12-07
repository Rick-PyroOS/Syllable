#ifndef __ITEMLIST__VIEW_H
#define __ITEMLIST__VIEW_H

#include "../baseview.h"
#include "../../defines.h"

#include <gui/itemlist.h>
#include <gui/itemmodel.h>
#include <gui/stringview.h>

/* os::ItemList, the fast list: on the left a launcher-style list from a
   VectorItemModel (sections, icons, subtitles, accessory text and
   shortcuts as key caps); on the right 100,000 rows from a
   LambdaItemModel, with a section every 1,000 rows and multi-select */
class ItemListLayoutView : public BaseView {
public:
	ItemListLayoutView(const os::Rect&);
	~ItemListLayoutView();
private:
	void layout();
	void alignmentChanged(os::alignment);
	void stateChanged(uint32 nState);
	void styleChanged(struct Style s);
	void reset(os::alignment alignment, os::state state);

	os::VectorItemModel* m_pcCommands;
	os::LambdaItemModel* m_pcBig;
	os::ItemList* m_pcCommandList;
	os::ItemList* m_pcBigList;
	os::StringView* m_pcEvents;
	os::StringView* m_pcTiming;
};

#endif
