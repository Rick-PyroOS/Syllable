#ifndef __TEXTVIEW__VIEW__H
#define __TEXTVIEW__VIEW__H

#include <gui/textview.h>
#include <gui/textfield.h>
#include <gui/stringview.h>
#include "../baseview.h"
#include "../../defines.h"

/* The old TextView beside the new multi-line TextField (TextArea) */
class TextViewsLayoutView : public BaseView{
public:
	TextViewsLayoutView(const os::Rect&);
private:
	os::TextView* textView1;
	os::TextView* textView2;
	os::TextArea* m_pcWrapped;
	os::TextArea* m_pcCode;
	os::TextArea* m_pcReadOnly;
	os::StringView* m_pcStatus;
private:
	void layout();
	void alignmentChanged(os::alignment);
	void stateChanged(uint32 nState);
	void styleChanged(struct Style s);
	void reset(os::alignment alignment, os::state state);
};

#endif
