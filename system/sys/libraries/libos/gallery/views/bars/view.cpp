#include <stdio.h>
#include "view.h"

#include <gui/requesters.h>
#include <gui/stringview.h>
#include <gui/window.h>
#include <gui/menu.h>
#include <gui/action.h>
#include <gui/actionlist.h>
#include <gui/textfield.h>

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
	pcWindow->BuildToolBar(pcWindow->GetActionList().FilterTo("Edit", "Format", NULL));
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
	os::LayoutNode* pcBarsWindowNode = pcBarsNode->AddChild(pcBarsWindow, 0.0f);
	pcBarsWindowNode->LimitMaxSize(pcBarsWindow->GetPreferredSize(false));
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

	// A tab view beside a note, with a splitter between them
	os::TabView* pcTabs = new os::TabView(os::Rect(), "tabs", os::CF_FOLLOW_ALL);
	pcTabs->AppendTab("General", page_label("A tab view's pages. The tabs are rounded; the current one is a raised card."));
	pcTabs->AppendTab("Appearance", page_label("Each tab's header is a layout view: an icon or a close button can go in it."));
	pcTabs->AppendTab("Advanced", page_label("Use the arrow keys, Home and End to move between tabs."));
	os::StringView* pcNote = page_label("Drag the bar between the tab view and this note.");
	os::Splitter* pcSplitter = new os::Splitter(os::Rect(0, 0, 600, 120), "splitter", pcTabs, pcNote, os::HORIZONTAL);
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
