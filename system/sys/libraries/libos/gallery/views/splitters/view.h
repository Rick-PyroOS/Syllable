#ifndef __SPLITTERS__VIEW_H
#define __SPLITTERS__VIEW_H

#include "../baseview.h"
#include "../../defines.h"

#include <gui/splitter.h>
#include <gui/stringview.h>

/* Splitters: side by side, stacked, and one in another.  Drag a bar,
   double-click it to collapse a view, or click it and use the keys */
class SplittersLayoutView : public BaseView{
public:
	SplittersLayoutView(const os::Rect&);
private:
	void layout();
	void alignmentChanged(os::alignment);
	void stateChanged(uint32 nState);
	void styleChanged(struct Style s);
	void reset(os::alignment alignment, os::state state);

	os::StringView* _Title(const char* pzName, const char* pzText);
	void _Watch(os::Splitter* pcSplitter, const char* pzName);
private:
	os::StringView* m_pcStatus;
};

#endif
