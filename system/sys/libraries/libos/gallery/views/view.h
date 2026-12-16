#ifndef  __VIEWS_H__
#define  __VIEWS_H__

#include <gui/window.h>
#include <gui/tabview.h>
#include <gui/view.h>
#include <gui/menu.h>
#include <gui/toolbar.h>
#include <gui/statusbar.h>
#include <gui/layoutview.h>
#include <gui/layoutview.h>
#include <gui/radiomenu.h>
#include <gui/checkmenu.h>
#include <gui/splash.h>

#include "../defines.h"

#include "bars/view.h"
#include "button/view.h"
#include "code/view.h"
#include "controls/view.h"
#include "dates/view.h"
#include "fields/view.h"
#include "folder/view.h"
#include "grid/view.h"
#include "icons/view.h"
#include "itemlist/view.h"
#include "table/view.h"
#include "label/view.h"
#include "lists/view.h"
#include "menus/view.h"
#include "notifications/view.h"
#include "splitters/view.h"
#include "styles/view.h"
#include "vectoricons/view.h"
#include "animation/view.h"
#include "charts/view.h"
#include "richtext/view.h"
#include "tooltips/view.h"
#include "tree/view.h"
#include "views/view.h"


class WidgetGalleryView : public os::View{
public:
	WidgetGalleryView(const os::Rect& cFrame);
	void AllAttached();
	virtual void HandleMessage(os::Message*);
public:
	BaseView* GetTab(uint32);
	BaseView* GetActiveTab();
private:
	void _SetupMenus();
	void _SetupToolBars();
	void _SetupStatusBars();

private:
	int32 m_nState;
	int32 m_nAlignment;
	os::Menu* m_pcMenu;
	os::Menu* alignmentMenu;
	os::RadioMenu* statesMenu;
	os::ToolBar* m_pcToolBar;
	os::StatusBar* m_pcStatusBar;
	os::TabView* m_pcTabView;
	ButtonLayoutView* buttonView;
	BarsLayoutView* barsView;

	ControlsLayoutView* controlsLayoutView;
	DatesLayoutView* datesLayoutView;
	LabelsLayoutView* labelView;
	ListsAndTreesLayoutView* listsAndTreesViewLayoutView;
	MenusLayoutView* menuView;
	ViewsLayoutView* viewsView;
	FieldsLayoutView* fieldsView;
	ItemListLayoutView* itemListView;
	TableLayoutView* tableView;
	GridLayoutView* gridView;
	TreeLayoutView* treeView;
	FolderLayoutView* folderView;
	RichTextLayoutView* richTextView;
	CodeLayoutView* codeView;
	ToolTipsLayoutView* toolTipsView;
	NotificationsLayoutView* notificationsView;
	SplittersLayoutView* splittersView;
	StylesLayoutView* stylesView;
	VectorIconsLayoutView* vectorIconsView;
	AnimationLayoutView* animationView;
	ChartsLayoutView* chartsView;
	IconsLayoutView* iconsView;
	os::LayoutView* m_pcLayoutView;
	os::VLayoutNode* m_pcRootNode;
};

#endif
