#ifndef __VECTORICONS__VIEW_H
#define __VECTORICONS__VIEW_H

#include "../baseview.h"
#include "../../defines.h"

#include <vector>

#include <gui/button.h>
#include <gui/textfield.h>
#include <gui/itemlist.h>
#include <gui/menu.h>

/* os::VectorImage: SVG icons by theme name on buttons, a menu, a list and
   text fields, drawn as vectors in each control's colour for its state */
class VectorIconsLayoutView : public BaseView{
public:
	VectorIconsLayoutView(const os::Rect&);
	~VectorIconsLayoutView();
	virtual void HandleMessage(os::Message* pcMessage);
private:
	void layout();
	void alignmentChanged(os::alignment);
	void stateChanged(uint32 nState);
	void styleChanged(struct Style s);
	void reset(os::alignment alignment, os::state state);

	os::HLayoutNode* _AddRow(os::VLayoutNode* pcRoot, const char* pzName, const char* pzTitle);
	os::View* _Add(os::HLayoutNode* pcRow, os::View* pcView, float vMinWidth = 0.0f);
private:
	std::vector<os::View*> m_cControls;	/* follow the gallery's Normal/Disabled state */
	os::TextField* m_pcPassword;
	os::Button* m_pcMenuButton;
	os::Menu* m_pcMenu;
	os::VectorItemModel* m_pcModel;
	std::vector<os::Image*> m_cImages;	/* the list's, not owned by it */
};

#endif
