#ifndef __BARS__VIEW__H
#define __BARS__VIEW__H

#include "../baseview.h"
#include "../../defines.h"

#include <gui/toolbar.h>
#include <gui/statusbar.h>
#include <gui/frameview.h>
#include <gui/scrollbar.h>
#include <gui/splitter.h>
#include <gui/tabview.h>
#include <gui/button.h>

/* Bars, frames, tabs and alerts: the toolbar, status bar, frame view,
   scroll bars, a splitter, a tab view and the alert requester */
class BarsLayoutView : public BaseView{
public:
	BarsLayoutView(const os::Rect&);
private:
	void layout();
	void alignmentChanged(os::alignment);
	void stateChanged(uint32 nState);
	void styleChanged(struct Style s);
	void reset(os::alignment alignment, os::state state);
private:
	os::StatusBar* m_pcStatusBar;
	os::ScrollBar* m_pcHScroll;
	os::ScrollBar* m_pcVScroll;
	os::Button* m_apcAlertButtons[3];
};

#endif
