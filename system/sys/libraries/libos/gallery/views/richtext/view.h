#ifndef __RICHTEXT__VIEW_H
#define __RICHTEXT__VIEW_H

#include "../baseview.h"
#include "../../defines.h"

#include <gui/richtextcontrol.h>
#include <gui/button.h>
#include <gui/stringview.h>

#include <vector>

/* os::RichTextControl: a toolbar of formatting buttons over the editor,
   the style at the caret below it, and the document as Markdown, kept up
   to date as you type */
class RichTextLayoutView : public BaseView {
public:
	RichTextLayoutView(const os::Rect&);
	void AllAttached();
	void HandleMessage(os::Message* pcMessage);
private:
	void layout();
	void alignmentChanged(os::alignment);
	void stateChanged(uint32 nState);
	void styleChanged(struct Style s);
	void reset(os::alignment alignment, os::state state);
	void showStyle();

	os::RichTextControl* m_pcEditor;
	os::TextArea* m_pcMarkdown;
	os::StringView* m_pcStatus;
	std::vector<os::Button*> m_cButtons;
};

#endif
