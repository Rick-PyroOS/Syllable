#ifndef __TOOLTIPS__VIEW_H
#define __TOOLTIPS__VIEW_H

#include "../baseview.h"
#include "../../defines.h"

#include <vector>

#include <gui/button.h>

/* Tooltips: a plain and an arrow tip at each placement, a text tip, an
   image tip and a custom-view tip, and buttons at the page's edges to show
   a tip flipping to the side with room */
class ToolTipsLayoutView : public BaseView{
public:
	ToolTipsLayoutView(const os::Rect&);
private:
	void layout();
	void alignmentChanged(os::alignment);
	void stateChanged(uint32 nState);
	void styleChanged(struct Style s);
	void reset(os::alignment alignment, os::state state);

	os::HLayoutNode* _AddRow(os::VLayoutNode* pcRoot, const char* pzName, const char* pzTitle);
	os::Button* _AddButton(os::HLayoutNode* pcRow, const char* pzName, const char* pzLabel);
private:
	std::vector<os::Button*> m_cButtons;	/* follow the gallery's Normal/Disabled state */
};

#endif
