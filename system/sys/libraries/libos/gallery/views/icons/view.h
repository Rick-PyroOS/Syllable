#ifndef __ICONS__VIEW_H
#define __ICONS__VIEW_H

#include "../baseview.h"
#include "../../defines.h"

#include <vector>

#include <gui/itemlist.h>
#include <gui/itemmodel.h>
#include <gui/frameview.h>
#include <gui/colorselector.h>
#include <gui/button.h>
#include <gui/checkbox.h>

/* An icon view (os::ItemList's grid, in its icon style) in its three
   views -- icons, a list with small icons, details -- sorted by name, with
   multi-select and a rectangle to select; group frames laid out with the
   look's spacing and borders, and the colour selector */
class IconsLayoutView : public BaseView{
public:
	IconsLayoutView(const os::Rect&);
	~IconsLayoutView();
	virtual void HandleMessage(os::Message* pcMessage);
private:
	void layout();
	void alignmentChanged(os::alignment);
	void stateChanged(uint32 nState);
	void styleChanged(struct Style s);
	void reset(os::alignment alignment, os::state state);
private:
	void setView(int nView);
	os::VectorItemModel* m_pcModel;
	os::ItemList* m_pcIcons;
	bool m_bAscending;
	os::ColorSelector* m_pcColours;
	std::vector<os::Control*> m_cControls;	/* follow the gallery's Normal/Disabled state */
};

#endif
