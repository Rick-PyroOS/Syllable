#include "view.h"
#include "../common.h"
#include "../messages.h"
#include "../application.h"
#include <gui/imageview.h>
#include <gui/statusbar.h>
#include <gui/layoutview.h>
#include <util/application.h>
#include <unistd.h>
#include <iostream>

WidgetGalleryView::WidgetGalleryView(const os::Rect& cFrame) : os::View(cFrame, "View",os::CF_FOLLOW_ALL) {
	m_pcLayoutView = new os::LayoutView(GetBounds(),"",NULL);
	m_pcRootNode = new os::VLayoutNode("");
	m_nAlignment = os::ALIGN_LEFT;
	m_nState = os::NORMAL;

	// Pages are made the first time their tab is shown (lazy tabs)
	buttonView = NULL;
	barsView = NULL;
	controlsLayoutView = NULL;
	datesLayoutView = NULL;
	labelView = NULL;
	listsAndTreesViewLayoutView = NULL;
	menuView = NULL;
	fieldsView = NULL;
	itemListView = NULL;
	tableView = NULL;
	gridView = NULL;
	treeView = NULL;
	folderView = NULL;
	richTextView = NULL;
	codeView = NULL;
	toolTipsView = NULL;
	notificationsView = NULL;
	splittersView = NULL;
	stylesView = NULL;
	vectorIconsView = NULL;
	animationView = NULL;
	chartsView = NULL;
	iconsView = NULL;
	viewsView = NULL;

	_SetupMenus();
	_SetupToolBars();


	m_pcTabView = new os::TabView(os::Rect(),"_main_view",os::CF_FOLLOW_ALL);
	m_pcTabView->SetMessage(new os::Message(M_TAB_CHANGED));
	m_pcTabView->AppendLazyTab("Animation", [this, cFrame]() { return (os::View*)(animationView = new AnimationLayoutView(cFrame)); });
	m_pcTabView->AppendLazyTab("Bars, Tabs and Alerts", [this, cFrame]() { return (os::View*)(barsView = new BarsLayoutView(cFrame)); });
	m_pcTabView->AppendLazyTab("Buttons", [this, cFrame]() { return (os::View*)(buttonView = new ButtonLayoutView(cFrame)); });
	m_pcTabView->AppendLazyTab("Calendar and Time Selectors", [this, cFrame]() { return (os::View*)(datesLayoutView = new DatesLayoutView(cFrame)); });
	m_pcTabView->AppendLazyTab("Charts and Gauges", [this, cFrame]() { return (os::View*)(chartsView = new ChartsLayoutView(cFrame)); });
	m_pcTabView->AppendLazyTab("Code", [this, cFrame]() { return (os::View*)(codeView = new CodeLayoutView(cFrame)); });
	m_pcTabView->AppendLazyTab("Controls", [this, cFrame]() { return (os::View*)(controlsLayoutView = new ControlsLayoutView(cFrame)); });
	m_pcTabView->AppendLazyTab("Dropdown and Popup Menus", [this, cFrame]() { return (os::View*)(menuView = new MenusLayoutView(cFrame)); });
	m_pcTabView->AppendLazyTab("Folder", [this, cFrame]() { return (os::View*)(folderView = new FolderLayoutView(cFrame)); });
	m_pcTabView->AppendLazyTab("Grid", [this, cFrame]() { return (os::View*)(gridView = new GridLayoutView(cFrame)); });
	m_pcTabView->AppendLazyTab("Icons, Frames and Colours", [this, cFrame]() { return (os::View*)(iconsView = new IconsLayoutView(cFrame)); });
	m_pcTabView->AppendLazyTab("Item List", [this, cFrame]() { return (os::View*)(itemListView = new ItemListLayoutView(cFrame)); });
	m_pcTabView->AppendLazyTab("Labels", [this, cFrame]() { return (os::View*)(labelView = new LabelsLayoutView(cFrame)); });
	m_pcTabView->AppendLazyTab("Lists & Trees", [this, cFrame]() { return (os::View*)(listsAndTreesViewLayoutView = new ListsAndTreesLayoutView(cFrame)); });
	m_pcTabView->AppendLazyTab("Notifications", [this, cFrame]() { return (os::View*)(notificationsView = new NotificationsLayoutView(cFrame)); });
	m_pcTabView->AppendLazyTab("Rich Text", [this, cFrame]() { return (os::View*)(richTextView = new RichTextLayoutView(cFrame)); });
	m_pcTabView->AppendLazyTab("Splitters", [this, cFrame]() { return (os::View*)(splittersView = new SplittersLayoutView(cFrame)); });
	m_pcTabView->AppendLazyTab("Styles", [this, cFrame]() { return (os::View*)(stylesView = new StylesLayoutView(cFrame)); });
	m_pcTabView->AppendLazyTab("Table", [this, cFrame]() { return (os::View*)(tableView = new TableLayoutView(cFrame)); });
	m_pcTabView->AppendLazyTab("Tooltips", [this, cFrame]() { return (os::View*)(toolTipsView = new ToolTipsLayoutView(cFrame)); });
	m_pcTabView->AppendLazyTab("Tree", [this, cFrame]() { return (os::View*)(treeView = new TreeLayoutView(cFrame)); });
	m_pcTabView->AppendLazyTab("Text Fields", [this, cFrame]() { return (os::View*)(fieldsView = new FieldsLayoutView(cFrame)); });
	m_pcTabView->AppendLazyTab("Vector Icons", [this, cFrame]() { return (os::View*)(vectorIconsView = new VectorIconsLayoutView(cFrame)); });
	m_pcTabView->AppendLazyTab("Views", [this, cFrame]() { return (os::View*)(viewsView = new ViewsLayoutView(cFrame)); });

	m_pcRootNode->AddChild(m_pcTabView,1);

	// WidgetGallery --tab TITLE opens on that tab (for screenshots)
	for (int i = 0; i < m_pcTabView->GetTabCount(); i++) {
		if (g_cInitialTab != "" && m_pcTabView->GetTabTitle(i) == g_cInitialTab) {
			m_pcTabView->SetSelection(i, false);
			break;
		}
	}

	_SetupStatusBars();
}

void WidgetGalleryView::_SetupMenus(){
	m_pcMenu = new os::Menu( os::Rect(0,0,1,1), "main_menu", os::ITEMS_IN_ROW, os::CF_FOLLOW_LEFT | os::CF_FOLLOW_RIGHT, os::WID_FULL_UPDATE_ON_H_RESIZE );
	m_pcMenu->SetName("_menu");
	m_pcMenu->ResizeTo(GetBounds().Width(),25);

	os::Menu* appMenu = new os::Menu(os::Rect(), "Application", os::ITEMS_IN_COLUMN, os::CF_FOLLOW_LEFT | os::CF_FOLLOW_RIGHT | os::CF_FOLLOW_TOP );
	appMenu->AddAction("Splash Screen",new os::Message(M_SPLASH_SCREEN));


	os::Menu* normalMenu = new os::Menu(os::Rect(), "Normal", os::ITEMS_IN_COLUMN, os::CF_FOLLOW_LEFT | os::CF_FOLLOW_RIGHT | os::CF_FOLLOW_TOP );
	// Each kind of item: shortcuts, check items, a group of radio items in
	// a sub-menu, a sub-menu of sub-menus, separators
	normalMenu->AddAction("New", new os::Message(), "CTRL+N");
	normalMenu->AddAction("Open...", new os::Message(), "CTRL+O");
	os::Menu* recentMenu = new os::Menu(os::Rect(), "Open Recent", os::ITEMS_IN_COLUMN);
	recentMenu->AddAction("notes.txt", new os::Message());
	recentMenu->AddAction("schedule.ics", new os::Message());
	os::Menu* olderMenu = new os::Menu(os::Rect(), "Older", os::ITEMS_IN_COLUMN);
	olderMenu->AddAction("2025 report.pdf", new os::Message());
	recentMenu->AddItem(new os::MenuSeparator());
	recentMenu->AddItem(olderMenu);
	normalMenu->AddItem(recentMenu);
	normalMenu->AddAction("Save", new os::Message(), "CTRL+S");
	normalMenu->AddItem(new os::MenuSeparator());
	normalMenu->AddItem(new os::CheckMenu("Show Tool Bar", new os::Message(), true));
	normalMenu->AddItem(new os::CheckMenu("Word Wrap", new os::Message(), false));
	os::CheckMenu* disabledCheck = new os::CheckMenu("Read Only", new os::Message(), true);
	normalMenu->AddItem(disabledCheck);
	disabledCheck->SetEnable(false);
	os::RadioMenu* sizeMenu = new os::RadioMenu(os::Rect(), "Text Size", os::ITEMS_IN_COLUMN);
	os::RadioMenuItem* pcSize;
	sizeMenu->AddItem(new os::RadioMenuItem("Small", new os::Message()));
	sizeMenu->AddItem(pcSize = new os::RadioMenuItem("Medium", new os::Message()));
	pcSize->SetRadio(true);
	sizeMenu->AddItem(new os::RadioMenuItem("Large", new os::Message()));
	normalMenu->AddItem(sizeMenu);
	normalMenu->AddItem(new os::MenuSeparator());
	normalMenu->AddAction("Close", new os::Message(), "CTRL+W");

	os::Menu* disabledMenu = new os::Menu(os::Rect(), "Disabled", os::ITEMS_IN_COLUMN, os::CF_FOLLOW_LEFT | os::CF_FOLLOW_RIGHT | os::CF_FOLLOW_TOP );
	disabledMenu->AddItem(new os::MenuItem("Disabled MenuItem",new os::Message() ));

	os::Menu* disabledSubMenu = new os::Menu(os::Rect(),"Disabled Menu",os::ITEMS_IN_COLUMN);
	disabledSubMenu->AddItem(new os::MenuItem("Disabled SubMenu Item",new os::Message()));
	disabledSubMenu->SetEnable(false);
	disabledMenu->AddItem(disabledSubMenu);
	disabledMenu->GetItemAt(0)->SetEnable(false);
	// A disabled item with an icon, to show the greyed icon
	disabledMenu->AddAction("Disabled with icon", new os::Message(), "", GetImageFromResource("align_left.svg", os::Point(16,16)));
	disabledMenu->GetItemAt(disabledMenu->GetItemCount() - 1)->SetEnable(false);

	os::Menu* iconMenu = new os::Menu(os::Rect(), "Icon", os::ITEMS_IN_COLUMN, os::CF_FOLLOW_LEFT | os::CF_FOLLOW_RIGHT | os::CF_FOLLOW_TOP );
	App* app = (App*) os::Application::GetInstance();
	std::map<os::String,uint32> alignments = app->GetAlignments();
	for (std::map<os::String, uint32>::const_iterator it = alignments.begin(); it != alignments.end(); ++it){
		os::String alignment = it->first;
		os::String lower = os::String(alignment).Lower();
		os::Message* alignmentMessage = new os::Message();
		iconMenu->AddAction(alignment.c_str(), alignmentMessage, "",GetImageFromResource(os::String().Format("align_%s.svg", lower.c_str()),os::Point(16,16)));
	}

	m_pcMenu->AddItem(appMenu);
	m_pcMenu->AddItem(normalMenu);
	m_pcMenu->AddItem(disabledMenu);
	m_pcMenu->AddItem(iconMenu);
	m_pcRootNode->AddChild(m_pcMenu,0);
}

void WidgetGalleryView::_SetupToolBars() {
	m_pcToolBar = new os::ToolBar( os::Rect(0,0,1,1), "_tool_bar",os::CF_FOLLOW_LEFT | os::CF_FOLLOW_RIGHT );

	App* app = (App*) os::Application::GetInstance();

	alignmentMenu = new os::Menu(os::Rect(), "Alignment", os::ITEMS_IN_COLUMN, os::CF_FOLLOW_LEFT | os::CF_FOLLOW_RIGHT | os::CF_FOLLOW_TOP );
	std::map<os::String,uint32> alignments = app->GetAlignments();
	for (std::map<os::String, uint32>::const_iterator it = alignments.begin(); it != alignments.end(); ++it){
		os::String alignment = it->first;
		os::String lower = os::String(alignment).Lower();
		os::Message* alignmentMessage = new os::Message(M_ALIGNMENT_CHANGED);
		alignmentMessage->AddInt32("selection",it->second);
		alignmentMenu->AddAction(alignment.c_str(), alignmentMessage, "",GetImageFromResource(os::String().Format("align_%s.svg", lower.c_str()),os::Point(16,16)));
	}

	statesMenu = new os::RadioMenu(os::Rect(), "State", os::ITEMS_IN_COLUMN, os::CF_FOLLOW_LEFT | os::CF_FOLLOW_RIGHT | os::CF_FOLLOW_TOP );
	std::map<os::String,uint32> states = app->GetStates();
	for (std::map<os::String, uint32>::const_iterator it = states.begin(); it != states.end(); ++it){
		os::String state = it->first;
		os::Message* stateMessage = new os::Message(M_STATE_CHANGED);
		stateMessage->AddInt32("selection",it->second);
		os::RadioMenuItem* item = new os::RadioMenuItem(state.c_str(), stateMessage);
		item->SetRadio(it->second == m_nState);
		statesMenu->AddItem(item);
	}


	m_pcToolBar->AddPopupMenu("_alignment","Alignment", GetImageFromResource(os::String().Format("align_%s.svg",os::String("left").c_str())),alignmentMenu);
	m_pcToolBar->AddSeparator("");
	m_pcToolBar->AddPopupMenu("_state","Normal", GetImageFromResource(os::String().Format("toggle_on.svg")),statesMenu);

	m_pcToolBar->ResizeTo(GetBounds().Width(),40);
	m_pcRootNode->AddChild(m_pcToolBar,0);
}

void WidgetGalleryView::_SetupStatusBars() {
	m_pcStatusBar = new os::StatusBar( os::Rect(), "_status_bar",os::CF_FOLLOW_LEFT | os::CF_FOLLOW_RIGHT );
	m_pcStatusBar->AddPanel( "message", "Message" );
	os::StatusPanel* panel = new os::StatusPanel("","",1.0,0);
	panel->AddChild(
			new os::ImageView(os::Rect(0,0,24,24),"Image",GetImageFromResource("icon.svg")),
			false
	);
	m_pcStatusBar->AddChild(panel);

	m_pcStatusBar->ResizeTo(GetBounds().Width(),25);
	m_pcRootNode->AddChild(m_pcStatusBar,0);
}

void WidgetGalleryView::AllAttached(){
	m_pcRootNode->FindNode("_tool_bar")->AdjustPrefSize(new os::Point(GetBounds().Width(),40),new os::Point(GetBounds().Width(),40));
	m_pcRootNode->FindNode("_status_bar")->AdjustPrefSize(new os::Point(GetBounds().Width(),25),new os::Point(GetBounds().Width(),25));
	m_pcRootNode->FindNode("_menu")->AdjustPrefSize(new os::Point(GetBounds().Width(),25),new os::Point(GetBounds().Width(),25));

	statesMenu->SetTargetForItems(this);
	alignmentMenu->SetTargetForItems(this);
	m_pcMenu->SetTargetForItems(this);

	m_pcLayoutView->SetRoot(m_pcRootNode);
	m_pcRootNode->Layout();
	AddChild(m_pcLayoutView);
	// After AddChild(): TabView::AllAttached() makes the window its target
	m_pcTabView->SetTarget(this);
	m_pcLayoutView->InvalidateLayout();
}

void WidgetGalleryView::HandleMessage(os::Message *pcMessage) {
	switch (pcMessage->GetCode()) {

		case M_SPLASH_SCREEN:{
			os::Splash* splash = os::Splash::Go((os::BitmapImage*)GetImageFromResource("splash.svg",os::Point(400,266)),"");
			splash->SetTextColor(os::Color32_s(255,255,255,0));
			for (int i=0; i<100; i++){
				splash->SetText(os::String().Format("Progress: %.2f %%", (i/100.0f)*100));
				splash->SetProgress(i / 100.0f);
				usleep(50000);
			}
			splash->OkToQuit();
			break;
		}
		case M_TAB_CHANGED: {
			BaseView *view = GetActiveTab();
			if (view != NULL)
				view->reset((os::alignment)m_nAlignment,(os::state)m_nState);
			break;
		}

		case M_ALIGNMENT_CHANGED: {
			int32 selection;
			if (pcMessage->FindInt32("selection", &selection) == 0) {
				m_nAlignment = selection;
				App* application =  (App*) os::Application::GetInstance();
				os::PopupMenu* menu = (os::PopupMenu*)m_pcToolBar->FindNode("_alignment")->GetView();
				os::Image* image = GetImageFromResource(
						os::String().Format("align_%s.svg",application->GetAlignment(selection).Lower().c_str())
				);
				menu->SetIcon(image);
				for (int i = 0; i < m_pcTabView->GetTabCount(); i++) {
					BaseView *view = GetTab(i);
					if (view == NULL)
						continue;	// Not made yet: gets the state when shown
					view->alignmentChanged((os::alignment)(selection));
				}
			}
			break;
		}
		case M_STATE_CHANGED: {
			int32 selection;
			if (pcMessage->FindInt32("selection", &selection) == 0) {
				m_nState = selection;
				App* application =  (App*) os::Application::GetInstance();
				os::PopupMenu* menu = (os::PopupMenu*)m_pcToolBar->FindNode("_state")->GetView();
				menu->SetLabel(application->GetState(selection));

				for (int i = 0; i < m_pcTabView->GetTabCount(); i++) {
					BaseView *view = GetTab(i);
					if (view == NULL)
						continue;	// Not made yet: gets the state when shown
					view->stateChanged((os::state)(selection));
				}
			}
			break;
		}
		case M_STYLE_CHANGED: {
			int32 selection;
			if (pcMessage->FindInt32("selection", &selection) == 0) {
				for (int i = 0; i < m_pcTabView->GetTabCount(); i++) {
					BaseView *view = GetTab(i);
					if (view == NULL)
						continue;
					struct Style s = {};
					view->styleChanged(s);
				}
			}
			break;
		}
		default:
			View::HandleMessage(pcMessage);
			break;
	}
}

BaseView* WidgetGalleryView::GetTab(uint32 i) {
	if (m_pcTabView) {
		BaseView *view = (BaseView *) m_pcTabView->GetTabView(i);
		return view;
	}
	return NULL;
}

BaseView* WidgetGalleryView::GetActiveTab(){
	if (m_pcTabView){
		return GetTab(m_pcTabView->GetSelection());
	}
	return NULL;
}

