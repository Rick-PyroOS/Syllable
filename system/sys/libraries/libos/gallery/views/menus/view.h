#ifndef __DROPDOWN__VIEW__H
#define __DROPDOWN__VIEW__H

#include <gui/popupmenu.h>
#include <gui/dropdownmenu.h>
#include <gui/menu.h>
#include <gui/stringview.h>
#include <gui/frameview.h>

#include <vector>
#include <gui/bitmap.h>
#include <gui/image.h>

#include "../../defines.h"
#include "../baseview.h"


/* Dropdown menus and popup menus, one row per state, at their own width */
class MenusLayoutView : public BaseView{
public:
	MenusLayoutView(const os::Rect&);
private:
	os::DropdownMenu* makeDropdown(const char* pzName);
	os::PopupMenu* addPopup(os::VLayoutNode* pcParent, const char* pzLabel, const char* pzNote, os::PopupMenu* pcPopup);
	void addRow(os::VLayoutNode* pcParent, const char* pzLabel, const char* pzNote, os::View* pcControl);
	void showChoice(const os::String& cText);

	// Follow the page's state (the toolbar's State menu), apart from the
	// ones that are always disabled
	std::vector<os::DropdownMenu*> m_cDropdowns;
	std::vector<os::PopupMenu*> m_cPopups;
	os::StringView* m_pcChoice;
	// Icons for the icon rows: kept for the page's life
	std::vector<os::Bitmap*> m_cIcons;
	os::Bitmap* icon(const char* pzResource);
private:
	void layout();
	void alignmentChanged(os::alignment);
	void stateChanged(uint32 nState);
	void styleChanged(struct Style s);
	void reset(os::alignment alignment, os::state state);
};

#endif
