#include <stdio.h>
#include "view.h"

#include <gui/requesters.h>
#include <gui/stringview.h>
#include <gui/window.h>
#include <gui/menu.h>
#include <gui/action.h>
#include <gui/actionlist.h>
#include <gui/textfield.h>
#include <gui/toolbarhost.h>
#include <gui/wizard.h>
#include <gui/layout.h>
#include <gui/radiobutton.h>
#include <gui/animate.h>
#include <gui/tabview.h>
#include <gui/dropdownmenu.h>
#include <gui/checkbox.h>
#include <memory>
#include <algorithm>
#include <functional>
#include <vector>

BarsLayoutView::BarsLayoutView(const os::Rect& cFrame) : BaseView(cFrame){
	m_pcStatusBar = NULL;
	m_pcHScroll = NULL;
	m_pcVScroll = NULL;
}

// A window with the window's own bars: the standard menus, a menu of
// its own between Edit and View, a toolbar and a status bar around a
// text field
static void open_bars_window(){
	os::Window* pcWindow = new os::Window(os::Rect(120, 120, 759, 419), "bars_demo", "Window bars", os::WND_BARS);
	pcWindow->Lock();
	// Its menus and toolbar are made from actions: the standard ones and
	// its own Format menu, which the menu bar puts between Edit and View
	pcWindow->AddStandardActions();
	os::StatusBar* pcStatus = pcWindow->GetStatusBar();
	pcStatus->AddPanel("status", "Ready");
	pcStatus->AddPanel("mode", "UTF-8", 6, os::StatusPanel::F_FIXED);
	pcWindow->AddAction(os::Action("Format", "bold", "_Bold", 0).SetShortcut("CTRL+B").SetIcon("format-text-bold")
		.SetCheckable(true).SetHandler([pcStatus](os::Action& a){ pcStatus->SetText("status", a.IsChecked() ? "Bold on" : "Bold off"); }));
	pcWindow->AddAction(os::Action("Format", "left", "Align _left", 0).SetIcon("format-justify-left")
		.SetCheckable(true).SetChecked(true).SetRadioGroup("align").SetHandler([pcStatus](os::Action&){ pcStatus->SetText("status", "Aligned left"); }));
	pcWindow->AddAction(os::Action("Format", "center", "_Centre", 0).SetIcon("format-justify-center")
		.SetCheckable(true).SetRadioGroup("align").SetHandler([pcStatus](os::Action&){ pcStatus->SetText("status", "Centred"); }));
	pcWindow->GetActionList().SetSeparatorBefore("Format", "left", NULL);
	pcWindow->BuildMenuBar();
	pcWindow->BuildToolBar(pcWindow->GetActionList().FilterTo("Edit", NULL));
	// More toolbars in the window's bands: drag them by their grips (to
	// the left or right edge too), right-click one for the list
	os::ToolBar* pcFormat = new os::ToolBar("format", "Format");
	pcFormat->AddAction(pcWindow->FindAction("bold"));
	pcFormat->AddSeparator();
	pcFormat->AddAction(pcWindow->FindAction("left"));
	pcFormat->AddAction(pcWindow->FindAction("center"));
	pcWindow->GetToolBars()->AddToolBar(pcFormat, 0);
	os::ToolBar* pcFile = new os::ToolBar("file", "File");
	os::Menu* pcNewMenu = new os::Menu(os::Rect(), "New", os::ITEMS_IN_COLUMN);
	pcNewMenu->AddAction("Text document", [pcStatus](os::Action&){ pcStatus->SetText("status", "New text document"); });
	pcNewMenu->AddAction("Spreadsheet", [pcStatus](os::Action&){ pcStatus->SetText("status", "New spreadsheet"); });
	os::Action* pcNew = new os::Action("File", "new", "_New", (os::Message*)NULL);
	pcNew->SetIcon("document-new").SetShortcut("CTRL+N").SetHandler([pcStatus](os::Action&){ pcStatus->SetText("status", "New document"); });
	pcWindow->AddAction(pcNew);
	pcFile->AddAction(pcNew, pcNewMenu);
	pcFile->AddAction("Open", "document-open", [pcStatus](os::Action&){ pcStatus->SetText("status", "Open..."); });
	pcFile->AddAction("Save", "document-save", [pcStatus](os::Action&){ pcStatus->SetText("status", "Saved"); });
	pcWindow->GetToolBars()->AddToolBar(pcFile, 1);
	os::ToolBar* pcFind = new os::ToolBar("find", "Find");
	pcFind->AddWidget(new os::TextField(os::Rect(), "find_text", "", NULL), 140, os::ToolBar::TB_FREE_WIDTH);
	pcFind->AddAction("Find", "edit-find", [pcStatus](os::Action&){ pcStatus->SetText("status", "Find"); });
	pcWindow->GetToolBars()->AddToolBar(pcFind, 1);
	// Hidden from the toolbar and the menu alike
	pcWindow->FindAction("delete")->SetVisible(false);
	os::Rect cContent = pcWindow->GetContentView()->GetBounds();
	os::TextField* pcText = new os::TextField(cContent.Resize(8, 8, -8, -8), "text",
		"Try the Edit menu on this text, F10 or Alt+E for the menu bar, and View to hide the bars.", NULL, os::CF_FOLLOW_ALL);
	pcText->SetMultiLine(true);
	pcWindow->AddChild(pcText);
	pcText->MakeFocus();
	pcWindow->Unlock();
	pcWindow->Show();
	pcWindow->MakeFocus();
}

static os::StringView* page_label(const char* pzText);

// A wizard page whose views go down it (a column layout), no wider than 360
class DemoPage : public os::WizardPage {
public:
	DemoPage(const char* pzName, const char* pzTitle, const char* pzSubtitle) : os::WizardPage(pzName, pzTitle, pzSubtitle) {
		m_pcLayout = new os::GroupLayout(os::VERTICAL, 8.0f);
		SetLayout(m_pcLayout);
	}
	void Add(os::View* pcView) {
		pcView->SetExplicitMaxSize(os::Point(360.0f, os::SIZE_UNSET));
		m_pcLayout->AddView(pcView);
	}
	int m_nNext = -1;
	std::function<void(int)> m_fnEntered;
	virtual int NextPage() { return m_nNext; }
	virtual void Entered(int nDirection) { if (m_fnEntered) m_fnEntered(nDirection); }
private:
	os::GroupLayout* m_pcLayout;
};

// Five steps: a page that must be filled in, a branch (Company only for
// a business), a slow step (Next spins for two seconds; the name "fail"
// makes it fail), and the end
static void open_wizard(){
	os::Wizard* pcWizard = new os::Wizard(os::Rect(160, 140, 799, 559), "wizard_demo", "New account");
	pcWizard->Lock();
	DemoPage* pcName = new DemoPage("name", "Your name", "Who is this account for? Type \"fail\" to see a step fail.");
	os::TextField* pcNameField = new os::TextField(os::Rect(), "name_field", "", NULL);
	pcName->Add(pcNameField);
	pcName->SetComplete(false);
	pcNameField->on_changed([pcName](const os::String& cText){ pcName->SetComplete(cText.size() > 0); });
	pcName->m_fnEntered = [pcNameField](int){ pcNameField->MakeFocus(); };

	DemoPage* pcKind = new DemoPage("kind", "Kind of account", "A business account asks for the company's name.");
	os::RadioButton* pcPersonal = new os::RadioButton(os::Rect(), "personal", "Personal", NULL);
	os::RadioButton* pcBusiness = new os::RadioButton(os::Rect(), "business", "Business", NULL);
	pcPersonal->SetValue(true);
	pcKind->Add(pcPersonal);
	pcKind->Add(pcBusiness);
	pcPersonal->on_toggled([pcKind](bool bOn){ if (bOn) pcKind->m_nNext = 3; });
	pcBusiness->on_toggled([pcKind](bool bOn){ if (bOn) pcKind->m_nNext = -1; });
	pcKind->m_nNext = 3;

	DemoPage* pcCompany = new DemoPage("company", "Company", "The name the invoices go to.");
	pcCompany->Add(new os::TextField(os::Rect(), "company_field", "", NULL));

	DemoPage* pcSetUp = new DemoPage("setup", "Set up", "");
	pcSetUp->Add(page_label("Next makes the account. That takes a moment: the Next button shows it is working, and Back waits."));

	DemoPage* pcDone = new DemoPage("done", "Done", "");
	pcDone->Add(page_label("The account is ready."));

	pcWizard->AddPage(pcName);
	pcWizard->AddPage(pcKind);
	pcWizard->AddPage(pcCompany);
	pcWizard->AddPage(pcSetUp);
	pcWizard->AddPage(pcDone);
	pcWizard->SetCancelConfirm("Stop making the account? Nothing has been saved.");
	pcWizard->on_next([pcWizard, pcNameField](int nPage){
		if (nPage != 3)
			return os::STEP_CONTINUE;
		bool bFail = pcNameField->GetText() == "fail";
		os::animate(0.0f, 1.0f, [](float){}).force().over(2000).owner(pcWizard->GetView()).then([pcWizard, bFail](){
			if (bFail)
				pcWizard->Fail("The server didn't answer. Check the connection and try again.");
			else
				pcWizard->Proceed();
		});
		return os::STEP_WAIT;
	});
	pcWizard->Unlock();
	pcWizard->Show();
	pcWizard->MakeFocus();
}

static os::StringView* page_label(const char* pzText){
	os::StringView* pcLabel = new os::StringView(os::Rect(), "page", pzText, os::DTF_ALIGN_LEFT | os::DTF_ALIGN_TOP);
	pcLabel->SetWrap(true);
	pcLabel->SetStyle(os::StringView::STYLE_SECONDARY);
	return pcLabel;
}

void BarsLayoutView::layout(){
	os::VLayoutNode* root = new os::VLayoutNode("bars_root");
	root->SetVAlignment(os::ALIGN_TOP);

	// A toolbar over a status bar, in a frame
	os::FrameView* pcBarsFrame = new os::FrameView(os::Rect(), "bars_frame", "Toolbar and status bar");
	os::VLayoutNode* pcBarsNode = new os::VLayoutNode("bars_node");
	os::ToolBar* pcToolBar = new os::ToolBar(os::Rect(), "toolbar");
	pcToolBar->AddAction("New", "document-new", [this](os::Action&){ if (m_pcStatusBar) m_pcStatusBar->SetText("status", "New clicked"); });
	pcToolBar->AddAction("Open", "document-open", [this](os::Action&){ if (m_pcStatusBar) m_pcStatusBar->SetText("status", "Open clicked"); });
	pcToolBar->AddSeparator("sep");
	pcToolBar->AddAction("Save", "document-save", [this](os::Action&){ if (m_pcStatusBar) m_pcStatusBar->SetText("status", "Save clicked"); });
	// Weighted, so the node shares out space, but no taller than they want
	os::LayoutNode* pcToolNode = pcBarsNode->AddChild(pcToolBar, 1.0f);
	pcToolNode->LimitMaxSize(os::Point(os::COORD_MAX, pcToolBar->GetPreferredSize(false).y));
	pcBarsNode->AddChild(new os::VLayoutSpacer("", 24, 24));
	m_pcStatusBar = new os::StatusBar(os::Rect(), "statusbar");
	m_pcStatusBar->AddPanel("status", "Ready");
	m_pcStatusBar->AddPanel("line", "Ln 12, Col 4", 12, os::StatusPanel::F_FIXED);
	m_pcStatusBar->AddPanel("mode", "UTF-8", 6, os::StatusPanel::F_FIXED);
	os::LayoutNode* pcStatusNode = pcBarsNode->AddChild(m_pcStatusBar, 1.0f);
	pcStatusNode->LimitMaxSize(os::Point(os::COORD_MAX, m_pcStatusBar->GetPreferredSize(false).y));
	pcBarsNode->AddChild(new os::VLayoutSpacer("", 8, 8));
	os::Button* pcBarsWindow = new os::Button(os::Rect(), "bars_window", "Window with bars...", NULL);
	pcBarsWindow->on_click([](){ open_bars_window(); });
	os::Button* pcWizard = new os::Button(os::Rect(), "wizard_window", "Wizard...", NULL);
	pcWizard->on_click([](){ open_wizard(); });
	os::HLayoutNode* pcWindowsRow = new os::HLayoutNode("windows_row");
	os::LayoutNode* pcBarsWindowNode = pcWindowsRow->AddChild(pcBarsWindow, 0.0f);
	pcBarsWindowNode->LimitMaxSize(pcBarsWindow->GetPreferredSize(false));
	pcWindowsRow->AddChild(new os::HLayoutSpacer("", 8, 8));
	os::LayoutNode* pcWizardNode = pcWindowsRow->AddChild(pcWizard, 0.0f);
	pcWizardNode->LimitMaxSize(pcWizard->GetPreferredSize(false));
	pcWindowsRow->AddChild(new os::HLayoutSpacer(""));
	pcWindowsRow->LimitMaxSize(os::Point(os::COORD_MAX, pcWizard->GetPreferredSize(false).y));
	pcWindowsRow->SetWeight(0.0f);
	pcBarsNode->AddChild(pcWindowsRow);
	pcBarsFrame->SetRoot(pcBarsNode);
	root->AddChild(pcBarsFrame, 0.0f);
	root->AddChild(new os::VLayoutSpacer("", 8, 8));

	// Alerts, and scroll bars, side by side
	os::HLayoutNode* pcRow = new os::HLayoutNode("row");

	os::FrameView* pcAlertFrame = new os::FrameView(os::Rect(), "alert_frame", "Alerts");
	os::HLayoutNode* pcAlertNode = new os::HLayoutNode("alert_node");
	m_apcAlertButtons[0] = new os::Button(os::Rect(), "info", "Information", NULL);
	m_apcAlertButtons[0]->on_click([](){
		os::Alert* pcAlert = new os::Alert("Information", "Your settings were saved. They take effect the next time you log in.", os::Alert::ALERT_INFO, 0, "OK", NULL);
		pcAlert->SetHeading("Settings saved");
		pcAlert->Go((os::Invoker*)NULL);
	});
	m_apcAlertButtons[0]->SetToolTip("Shows an information alert");
	m_apcAlertButtons[1] = new os::Button(os::Rect(), "delete", "Delete...", NULL);
	m_apcAlertButtons[1]->on_click([this](){
		os::Alert* pcAlert = new os::Alert("Delete file", "This can't be undone.", os::Alert::ALERT_WARNING, 0, "Cancel", "Delete", NULL);
		pcAlert->SetHeading("Delete \"notes.txt\"?");
		pcAlert->SetButtonStyle(1, os::Button::STYLE_DESTRUCTIVE);
		pcAlert->Go((os::Invoker*)NULL);
	});
	m_apcAlertButtons[2] = new os::Button(os::Rect(), "error", "Error", NULL);
	m_apcAlertButtons[2]->on_click([](){
		os::Alert* pcAlert = new os::Alert("Error", "The disk is full. Free some space and try again.", os::Alert::ALERT_ERROR, 0, "OK", NULL);
		pcAlert->SetHeading("Couldn't save");
		pcAlert->Go((os::Invoker*)NULL);
	});
	for (int i = 0; i < 3; i++) {
		os::LayoutNode* pcNode = pcAlertNode->AddChild(m_apcAlertButtons[i], 0.0f);
		pcNode->SetBorders(os::Rect(0, 0, 8, 0));
		// Their own height, centred in the row
		pcNode->LimitMaxSize(m_apcAlertButtons[i]->GetPreferredSize(false));
	}
	pcAlertNode->AddChild(new os::HLayoutSpacer(""));
	pcAlertFrame->SetRoot(pcAlertNode);
	pcRow->AddChild(pcAlertFrame);
	pcRow->AddChild(new os::HLayoutSpacer("", 8, 8));

	os::FrameView* pcScrollFrame = new os::FrameView(os::Rect(), "scroll_frame", "Scroll bars");
	os::HLayoutNode* pcScrollNode = new os::HLayoutNode("scroll_node");
	m_pcHScroll = new os::ScrollBar(os::Rect(0, 0, 200, 13), "hscroll", NULL, 0, 100, os::HORIZONTAL);
	m_pcHScroll->SetProportion(0.3f);
	m_pcHScroll->SetValue(30.0f);
	m_pcVScroll = new os::ScrollBar(os::Rect(0, 0, 13, 80), "vscroll", NULL, 0, 100, os::VERTICAL);
	m_pcVScroll->SetProportion(0.2f);
	m_pcVScroll->SetValue(60.0f);
	pcScrollNode->AddChild(m_pcHScroll);
	pcScrollNode->AddChild(new os::HLayoutSpacer("", 12, 12));
	os::LayoutNode* pcVNode = pcScrollNode->AddChild(m_pcVScroll, 0.0f);
	pcVNode->ExtendMinSize(os::Point(14, 72));
	pcScrollFrame->SetRoot(pcScrollNode);
	pcRow->AddChild(pcScrollFrame);
	pcRow->SetWeight(0.0f);
	// Room for the vertical scroll bar and the frames' bottom edges
	pcRow->ExtendMinSize(os::Point(0, 120));
	root->AddChild(pcRow);
	root->AddChild(new os::VLayoutSpacer("", 8, 8));

	// A tab view beside its settings, with a splitter between them
	os::TabView* pcTabs = new os::TabView(os::Rect(), "tabs", os::CF_FOLLOW_ALL);
	pcTabs->AppendTab("General", page_label("A tab view's pages. The tabs are rounded; the current one is a raised card that slides to the tab you pick."));
	pcTabs->AppendTab("Appearance", page_label("Tabs can have an icon, buttons, a menu and a close button. Closed tabs fold away; new ones open out."));
	pcTabs->AppendTab("Advanced", page_label("Use the arrow keys, Home and End to move between tabs. Right-click a tab, or click its arrow, for its menu."));
	pcTabs->GetTab(0)->SetIcon("preferences-system");
	pcTabs->GetTab(1)->SetIcon("document-open");
	pcTabs->GetTab(2)->SetIcon("document-save");
	pcTabs->GetTab(0)->SetClosable(false);	// The first one stays
	pcTabs->SetTabsClosable(true);
	pcTabs->SetNewTabButton(true);
	pcTabs->SetTabListButton(true);
	// The last tab has a menu, and a button of its own
	os::Menu* pcTabMenu = new os::Menu(os::Rect(), "tab_menu", os::ITEMS_IN_COLUMN);
	pcTabMenu->AddAction("Close other tabs", [pcTabs](os::Action&) {
		for (int i = pcTabs->GetTabCount() - 1; i >= 0; i--)
			if (i != int(pcTabs->GetSelection()) && pcTabs->GetTab(i)->IsClosable())
				pcTabs->CloseTab(i);
	});
	pcTabMenu->AddAction("Move to the end", [pcTabs](os::Action&) {
		const int i = pcTabs->GetSelection();
		const os::String cTitle = pcTabs->GetTabTitle(i);
		os::View* pcPage = pcTabs->DeleteTab(i);
		pcTabs->SetSelection(pcTabs->AppendTab(cTitle, pcPage));
	});
	pcTabMenu->SetTargetForItems(pcTabs);
	pcTabs->GetTab(2)->SetMenu(pcTabMenu);
	pcTabs->GetTab(2)->SetMenuButton(true);
	// A copy of the tab, from a button on it
	pcTabs->GetTab(1)->AddButton("edit-copy", "Copy this tab", [pcTabs]() {
		pcTabs->SetSelection(pcTabs->AppendTab("Appearance (copy)", page_label("A copy of the Appearance tab.")));
	});
	auto pnNew = std::make_shared<int>(1);
	pcTabs->on_new_tab([pcTabs, pnNew]() {
		os::String cTitle;
		cTitle.Format("New tab %d", (*pnNew)++);
		pcTabs->SetSelection(pcTabs->AppendTab(cTitle, page_label("A new tab. Close it with its close button or a middle click.")));
	});

	os::LayoutView* pcSettings = new os::LayoutView(os::Rect(), "tab_settings");
	os::VLayoutNode* pcSettingsNode = new os::VLayoutNode("tab_settings_node");
	pcSettingsNode->SetBorders(os::Rect(10, 4, 4, 4));
	os::DropdownMenu* pcSide = new os::DropdownMenu(os::Rect(), "tab_side");
	pcSide->SetReadOnly(true);
	pcSide->AppendItem("Tabs on top");
	pcSide->AppendItem("Tabs on the bottom");
	pcSide->AppendItem("Tabs on the left");
	pcSide->AppendItem("Tabs on the right");
	pcSide->SetSelection(0, false);
	pcSide->on_selection_changed([pcTabs](int n, bool bFinal) {
		static const os::alignment aeSides[] = { os::ALIGN_TOP, os::ALIGN_BOTTOM, os::ALIGN_LEFT, os::ALIGN_RIGHT };
		if (bFinal && n >= 0 && n < 4)
			pcTabs->SetTabSide(aeSides[n]);
	});
	os::CheckBox* pcClose = new os::CheckBox(os::Rect(), "tab_close", "Close buttons", NULL);
	pcClose->SetValue(true, false);
	pcClose->on_toggled([pcTabs](bool b) { pcTabs->SetTabsClosable(b); });
	os::CheckBox* pcNew = new os::CheckBox(os::Rect(), "tab_new", "New tab button", NULL);
	pcNew->SetValue(true, false);
	pcNew->on_toggled([pcTabs](bool b) { pcTabs->SetNewTabButton(b); });
	os::CheckBox* pcList = new os::CheckBox(os::Rect(), "tab_list", "List of tabs", NULL);
	pcList->SetValue(true, false);
	pcList->on_toggled([pcTabs](bool b) { pcTabs->SetTabListButton(b); });
	os::View* apcSettings[] = { pcSide, pcClose, pcNew, pcList };
	for (int i = 0; i < 4; i++) {
		os::LayoutNode* pcNode = pcSettingsNode->AddChild(apcSettings[i], 0.0f);
		pcNode->LimitMaxSize(os::Point(220, apcSettings[i]->GetPreferredSize(false).y));
		pcNode->SetHAlignment(os::ALIGN_LEFT);
		pcSettingsNode->AddChild(new os::VLayoutSpacer("", 4, 4));
	}
	pcSettingsNode->AddChild(new os::VLayoutSpacer(""));
	pcSettings->SetRoot(pcSettingsNode);

	os::Splitter* pcSplitter = new os::Splitter(os::Rect(0, 0, 600, 120), "splitter", pcTabs, pcSettings, os::HORIZONTAL);
	pcSplitter->SetSplitRatio(0.7f);
	os::LayoutNode* pcSplitNode = root->AddChild(pcSplitter, 1.0f);
	pcSplitNode->ExtendMinSize(os::Point(300, 90));

	insertNode(root);
}

void BarsLayoutView::alignmentChanged(os::alignment) {
}

void BarsLayoutView::stateChanged(uint32 nState){
	const bool bEnable = nState != os::DISABLED;
	for (int i = 0; i < 3; i++)
		m_apcAlertButtons[i]->SetEnable(bEnable);
	if (m_pcHScroll) m_pcHScroll->SetEnable(bEnable);
	if (m_pcVScroll) m_pcVScroll->SetEnable(bEnable);
}

void BarsLayoutView::styleChanged(struct Style s){
}

void BarsLayoutView::reset(os::alignment alignment,os::state state){
	alignmentChanged(alignment);
	stateChanged(state);
}
