#ifndef __TOP_VIEW_H__
#define __TOP_VIEW_H__

#include <gui/window.h>
#include <gui/layoutview.h>
#include <gui/itemlist.h>
#include <gui/textfield.h>
#include "providers/provider.h"
#include <gui/window.h>
#include <gui/view.h>

class TopView : public os::View{
public:
	TopView(os::Window* parent,const os::Rect& cFrame);
	void MakeFocus(bool bFocus);
private:
	void _Layout();
	void _FillSuggestionsAndFavourites();
	void _BuildApplications();
	void _BuildFavourites();
	void _BuildSuggestions();
	void _BuildCalendarEvents();
	
	virtual void HandleMessage(os::Message* pcMessage);
	virtual void TimerTick(int nID);
	void _Query();
	void _ShowResults(os::Message* pcMessage);
	void _LaunchSelected();
	os::Point GetPreferredSize(bool);
	os::String GetContent() const;
private:

	os::TextField* m_pcSearchField;
	os::ItemList* m_pcItemList;
	os::VectorItemModel* m_pcCommandModel;
	
	os::LayoutView* m_pcLayoutView;
	os::VLayoutNode* m_pcRoot;
	os::Window* m_pcParent;

	/* Only touched with the window locked (window thread, or MakeFocus), so no lock of its own */
	int32 m_nGeneration;
	os::KeyEvent m_sPreviousEvent;
};

#endif














