#ifndef __NOTIFICATIONS__VIEW_H
#define __NOTIFICATIONS__VIEW_H

#include "../baseview.h"
#include "../../defines.h"

#include <vector>

#include <gui/button.h>
#include <gui/stringview.h>
#include <gui/toast.h>
#include <gui/osd.h>

/* Toasts and the on-screen display: a toast of each kind, with buttons,
   with progress, one that stays, six at once, the stack's corner; and the
   OSD for volume, brightness, mute and Caps Lock */
class NotificationsLayoutView : public BaseView{
public:
	NotificationsLayoutView(const os::Rect&);
	~NotificationsLayoutView();
private:
	void layout();
	void alignmentChanged(os::alignment);
	void stateChanged(uint32 nState);
	void styleChanged(struct Style s);
	void reset(os::alignment alignment, os::state state);

	os::HLayoutNode* _AddRow(os::VLayoutNode* pcRoot, const char* pzName, const char* pzTitle);
	os::Button* _AddButton(os::HLayoutNode* pcRow, const char* pzName, const char* pzLabel);
	void _Status(const os::String& cText);
	void _Progress();
	void _Volume(float vDelta);
private:
	std::vector<os::Button*> m_cButtons;	/* follow the gallery's Normal/Disabled state */
	os::StringView* m_pcStatus;
	std::vector<os::HandlerId> m_cHandlers;
	int m_nProgressToast;
	float m_vProgress;
	int32 m_nProgressTimer;
	float m_vVolume;
	float m_vBrightness;
	bool m_bMuted;
	bool m_bCapsLock;
	int m_nCount;
};

#endif
