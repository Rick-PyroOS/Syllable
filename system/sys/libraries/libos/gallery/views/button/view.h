#ifndef __BUTTON__VIEW_H
#define __BUTTON__VIEW_H

#include "../baseview.h"
#include "../../defines.h"

#include <vector>

#include <gui/button.h>
#include <gui/imagebutton.h>
#include <graphics/controllook.h>

/* Every state the control look can give a button, drawn side by side with
   graphics::ControlLook::DrawButton(), so the ones a mouse can't hold still
   (hover, pressed) can be seen and compared */
class ButtonStatesView : public os::View {
public:
	ButtonStatesView(const os::Rect& cFrame);

	virtual os::Point GetPreferredSize(bool bLargest) const;
	virtual void Paint(const os::Rect& cUpdateRect);
	virtual void Paint(const os::Rect& cUpdateRect, graphics::Graphics& cGraphics);
};

/* A flame gradient with buttons on it, to show that a button draws only
   itself: its rounded corners show the gradient behind it */
class GradientPanel : public os::View {
public:
	GradientPanel(const os::Rect& cFrame);

	virtual os::Point GetPreferredSize(bool bLargest) const;
	virtual void Paint(const os::Rect& cUpdateRect);
	virtual void Paint(const os::Rect& cUpdateRect, graphics::Graphics& cGraphics);
};

class ButtonLayoutView : public BaseView{
public:
	ButtonLayoutView(const os::Rect&);
	virtual void HandleMessage(os::Message* pcMessage);
protected:
private:
	void layout();
	void alignmentChanged(os::alignment);
	void stateChanged(uint32 nState);
	void styleChanged(struct Style s);
	void reset(os::alignment alignment, os::state state);

	os::Button* _AddButton(os::HLayoutNode* pcRow, const char* pzName, const char* pzLabel,
						   os::Button::InputMode eMode, bool bOn, bool bAlwaysDisabled, uint32 nCode = 0);
	os::HLayoutNode* _AddRow(os::VLayoutNode* pcRoot, const char* pzName, const char* pzTitle);
private:
	os::Button* m_pcDefault;
	os::ImageButton* button_2;
	std::vector<os::Button*> m_cButtons;	/* follow the gallery's Normal/Disabled state */
	std::vector<os::Button*> m_cRadios;		/* the radio-mode group: one on at a time */
};

#endif
