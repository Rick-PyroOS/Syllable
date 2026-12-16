#ifndef __STYLES__VIEW_H
#define __STYLES__VIEW_H

#include "../baseview.h"
#include "../../defines.h"

#include <vector>

#include <gui/button.h>
#include <gui/viewstyle.h>

/* Per-view style (gui/viewstyle.h): views with colours and corner radii of
   their own, and style classes from an application style file */
class StylesLayoutView : public BaseView{
public:
	StylesLayoutView(const os::Rect&);
private:
	void layout();
	void alignmentChanged(os::alignment);
	void stateChanged(uint32 nState);
	void styleChanged(struct Style s);
	void reset(os::alignment alignment, os::state state);

	os::HLayoutNode* _AddRow(os::VLayoutNode* pcRoot, const char* pzName, const char* pzTitle);
	os::View* _Add(os::HLayoutNode* pcRow, os::View* pcView, float vMinWidth = 80.0f);
	os::Button* _AddButton(os::HLayoutNode* pcRow, const char* pzName, const char* pzLabel);
private:
	std::vector<os::View*> m_cControls;	/* follow the gallery's Normal/Disabled state */
};

#endif
