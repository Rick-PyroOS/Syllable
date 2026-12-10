#ifndef __ANIMATION__VIEW_H
#define __ANIMATION__VIEW_H

#include "../baseview.h"
#include "../../defines.h"

#include <gui/animate.h>
#include <gui/button.h>
#include <gui/stringview.h>
#include <gui/dropdownmenu.h>

#include <functional>
#include <vector>

class AnimationStage;
class AnimationCard;

/* os::animate: a stage with cards, and a button for each preset.  The
   motion setting at the top turns animation down or off */
class AnimationLayoutView : public BaseView{
public:
	AnimationLayoutView(const os::Rect&);
private:
	void layout();
	void alignmentChanged(os::alignment);
	void stateChanged(uint32 nState);
	void styleChanged(struct Style s);
	void reset(os::alignment alignment, os::state state);

	os::Button* _Button(const char* pzLabel, std::function<void()> fnClick);
	void _Home();
private:
	AnimationStage* m_pcStage;
	AnimationCard* m_pcCard;
	AnimationCard* m_pcOther;
	std::vector<AnimationCard*> m_cRow;
	os::StringView* m_pcCount;
	os::StringView* m_pcStatus;
	os::DropdownMenu* m_pcMotion;
};

#endif
