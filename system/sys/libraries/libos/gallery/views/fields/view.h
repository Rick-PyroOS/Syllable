#ifndef __FIELDS__VIEW_H
#define __FIELDS__VIEW_H

#include "../baseview.h"
#include "../../defines.h"

#include <graphics/controllook.h>

/* Every state the control look can give a text field, drawn side by side
   with graphics::ControlLook's DrawTextField(), DrawCaret(),
   GetSelectionColours() and DrawFieldGlyph(), so the ones a mouse can't
   hold still (hover, the inactive window, validation) can be compared */
class FieldStatesView : public os::View {
public:
	FieldStatesView(const os::Rect& cFrame);

	virtual os::Point GetPreferredSize(bool bLargest) const;
	virtual void Paint(const os::Rect& cUpdateRect);
	virtual void Paint(const os::Rect& cUpdateRect, graphics::Graphics& cGraphics);
};

class FieldsLayoutView : public BaseView {
public:
	FieldsLayoutView(const os::Rect&);
private:
	void layout();
	void alignmentChanged(os::alignment);
	void stateChanged(uint32 nState);
	void styleChanged(struct Style s);
	void reset(os::alignment alignment, os::state state);
};

#endif
