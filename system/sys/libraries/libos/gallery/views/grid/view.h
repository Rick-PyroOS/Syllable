#ifndef __GRID__VIEW_H
#define __GRID__VIEW_H

#include "../baseview.h"
#include "../../defines.h"

#include <gui/itemlist.h>
#include <gui/itemmodel.h>
#include <gui/stringview.h>

/* os::ItemList in grid mode: 10,000 tiles in 100 sections from a
   LambdaItemModel.  The tiles wrap to the width; the arrow keys move in
   two dimensions and cross the section headers */
class GridLayoutView : public BaseView {
public:
	GridLayoutView(const os::Rect&);
	~GridLayoutView();
private:
	void layout();
	void alignmentChanged(os::alignment);
	void stateChanged(uint32 nState);
	void styleChanged(struct Style s);
	void reset(os::alignment alignment, os::state state);

	os::LambdaItemModel* m_pcTiles;
	os::ItemList* m_pcGrid;
	os::StringView* m_pcEvents;
};

#endif
