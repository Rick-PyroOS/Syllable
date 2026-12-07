#ifndef __CODE__VIEW_H
#define __CODE__VIEW_H

#include "../baseview.h"
#include "../../defines.h"

#include <gui/codeeditor.h>
#include <gui/button.h>
#include <gui/stringview.h>

#include <vector>

/* os::CodeEditor: a row of languages, each loading a sample, over the
   editor, and the caret's line, column and language below it */
class CodeLayoutView : public BaseView {
public:
	CodeLayoutView(const os::Rect&);
	void AllAttached();
	void HandleMessage(os::Message* pcMessage);
private:
	void layout();
	void alignmentChanged(os::alignment);
	void stateChanged(uint32 nState);
	void styleChanged(struct Style s);
	void reset(os::alignment alignment, os::state state);
	void load(int nSample);
	void showCaret();

	os::CodeEditor* m_pcEditor;
	os::StringView* m_pcStatus;
	std::vector<os::Button*> m_cButtons;
};

#endif
