#ifndef __FOLDER__VIEW_H
#define __FOLDER__VIEW_H

#include "../baseview.h"
#include "../../defines.h"

#include <gui/folderview.h>
#include <gui/button.h>
#include <gui/checkbox.h>
#include <gui/stringview.h>

/* os::FolderView with its file operations: a folder as icons, a list or a
   table.  Double-click a folder to open it, Backspace to go up; files that
   appear or go in the folder show up at once.  Right-click for the file
   operations; drag files to move them (Ctrl copies, Alt links) */
class FolderLayoutView : public BaseView {
public:
	FolderLayoutView(const os::Rect&);
	void AllAttached();
	void HandleMessage(os::Message* pcMessage);
private:
	void layout();
	void alignmentChanged(os::alignment);
	void stateChanged(uint32 nState);
	void styleChanged(struct Style s);
	void reset(os::alignment alignment, os::state state);

	os::FolderView* m_pcFolder;
	os::StringView* m_pcPath;
	os::Button* m_pcUp;
	os::Button* m_pcIcons;
	os::Button* m_pcList;
	os::Button* m_pcDetails;
	os::CheckBox* m_pcHidden;
};

#endif
