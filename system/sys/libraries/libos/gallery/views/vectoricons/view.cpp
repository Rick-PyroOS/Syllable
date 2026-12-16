#include <stdio.h>
#include "view.h"
#include "../../common.h"

#include <util/message.h>
#include <gui/control.h>
#include <gui/stringview.h>
#include <gui/vectorimage.h>
#include <gui/viewstyle.h>
#include <gui/dropdownmenu.h>
#include <gui/busyindicator.h>
#include <util/looper.h>

enum
{
	M_VI_REVEAL = 1100,	/* past the gallery's own codes (messages.h) */
	M_VI_MENU,
	M_VI_NOTHING,
	M_VI_TASK		/* "task": 0 to 3, the busy/progress button clicked */
};

VectorIconsLayoutView::VectorIconsLayoutView(const os::Rect& cFrame) : BaseView(cFrame){
	m_pcPassword = NULL;
	m_pcMenuButton = NULL;
	m_pcMenu = NULL;
	m_pcModel = NULL;
	m_bTaskTimer = false;
	for( int i = 0; i < 4; ++i )
	{
		m_apcTask[i] = NULL;
		m_anTaskTicks[i] = -1;
	}
}

VectorIconsLayoutView::~VectorIconsLayoutView(){
	delete m_pcMenu;
	delete m_pcModel;
	for( size_t i = 0; i < m_cImages.size(); ++i )
		delete m_cImages[i];
}

os::HLayoutNode* VectorIconsLayoutView::_AddRow(os::VLayoutNode* pcRoot, const char* pzName, const char* pzTitle) {
	os::HLayoutNode* pcRow = new os::HLayoutNode(pzName, 0.0f);
	pcRow->SetBorders(os::Rect(0, 4, 0, 4));

	os::StringView* pcTitle = new os::StringView(os::Rect(), os::String(pzName) + "_title", pzTitle);
	os::LayoutNode* pcTitleNode = pcRow->AddChild(pcTitle, 0.0f);
	pcTitleNode->ExtendMinSize(os::Point(130, 0));
	pcTitleNode->LimitMaxSize(os::Point(130, pcTitle->GetPreferredSize(false).y));

	pcRoot->AddChild(pcRow);
	return pcRow;
}

os::View* VectorIconsLayoutView::_Add(os::HLayoutNode* pcRow, os::View* pcView, float vMinWidth) {
	os::Point cSize = pcView->GetPreferredSize(false);
	if( cSize.x < vMinWidth )
		cSize.x = vMinWidth;
	os::LayoutNode* pcNode = pcRow->AddChild(pcView, 0.0f);
	pcNode->ExtendMinSize(cSize);
	pcNode->LimitMaxSize(cSize);
	pcNode->SetBorders(os::Rect(0, 0, 6, 0));
	m_cControls.push_back(pcView);
	return pcView;
}

static os::Button* icon_button(const char* pzName, const char* pzLabel, const char* pzIcon, uint32 nCode = M_VI_NOTHING) {
	os::Button* pcButton = new os::Button(os::Rect(), pzName, pzLabel, new os::Message(nCode));
	pcButton->SetIcon(os::String(pzIcon));
	return pcButton;
}

void VectorIconsLayoutView::layout() {
	os::VLayoutNode* root = new os::VLayoutNode("");
	root->SetVAlignment(os::ALIGN_TOP);

	// Buttons: the icon is in the label's colour, white on the accent and
	// the destructive fill, faded with the label when disabled
	os::HLayoutNode* pcButtons = _AddRow(root, "buttons", "Buttons");
	_Add(pcButtons, icon_button("vi_new", "New", "document-new"));
	_Add(pcButtons, icon_button("vi_open", "Open", "document-open"));
	os::Button* pcSave = icon_button("vi_save", "Save", "document-save");
	pcSave->SetStyle(os::Button::STYLE_ACCENT);
	_Add(pcButtons, pcSave);
	os::Button* pcDelete = icon_button("vi_delete", "Delete", "edit-delete");
	pcDelete->SetStyle(os::Button::STYLE_DESTRUCTIVE);
	_Add(pcButtons, pcDelete);
	os::Button* pcOff = icon_button("vi_disabled", "Disabled", "edit-paste");
	_Add(pcButtons, pcOff);
	pcOff->SetEnable(false);
	m_cControls.pop_back();		/* always disabled */
	pcButtons->AddChild(new os::HLayoutSpacer(""));

	// A toolbar: flat icon-only buttons, a toggle, and one whose icon goes
	// red under the mouse (STYLE_ICON, gui/viewstyle.h)
	os::HLayoutNode* pcTools = _AddRow(root, "tools", "Toolbar");
	static const char* const apzTools[] = { "edit-undo", "edit-redo", "edit-cut", "edit-copy", "edit-paste", "edit-find" };
	for( int i = 0; i < 6; ++i )
	{
		os::Button* pcTool = icon_button(apzTools[i], "", apzTools[i]);
		pcTool->SetLabelShown(false);
		pcTool->SetStyle(os::Button::STYLE_FLAT);
		_Add(pcTools, pcTool);
	}
	os::Button* pcToggle = icon_button("vi_settings", "", "preferences-system");
	pcToggle->SetLabelShown(false);
	pcToggle->SetStyle(os::Button::STYLE_FLAT);
	pcToggle->SetInputMode(os::Button::InputModeToggle);
	pcToggle->SetValue(true, false);
	_Add(pcTools, pcToggle);
	os::Button* pcRed = icon_button("vi_red", "", "edit-delete");
	pcRed->SetLabelShown(false);
	pcRed->SetStyle(os::Button::STYLE_FLAT);
	pcRed->SetStyleColour(os::STYLE_ICON, os::Color32_s(220, 50, 40), os::STYLE_HOVER);
	pcRed->SetStyleColour(os::STYLE_ICON, os::Color32_s(170, 30, 20), os::STYLE_PRESSED);
	_Add(pcTools, pcRed);
	pcTools->AddChild(new os::HLayoutSpacer(""));

	// One SVG at every size; and a many-coloured one, which keeps its
	// colours (faded when disabled)
	os::HLayoutNode* pcSizes = _AddRow(root, "sizes", "Sizes and colour");
	static const float avSizes[] = { 16, 24, 32, 48 };
	for( int i = 0; i < 4; ++i )
	{
		char zName[32];
		sprintf(zName, "vi_size_%d", int(avSizes[i]));
		os::Button* pcSized = icon_button(zName, "", "document-open");
		pcSized->SetLabelShown(false);
		pcSized->SetIconSize(os::Point(avSizes[i], avSizes[i]));
		_Add(pcSizes, pcSized);
	}
	os::VectorImage* pcLogo = os::VectorImage::FromResource("icon.svg");
	if( pcLogo != NULL )
	{
		os::Button* pcColour = new os::Button(os::Rect(), "vi_colour", "Colour", new os::Message(M_VI_NOTHING));
		pcLogo->SetSize(os::Point(24, 24));
		pcColour->SetIcon(pcLogo);
		_Add(pcSizes, pcColour);
		os::VectorImage* pcLogo2 = new os::VectorImage(*pcLogo);
		os::Button* pcColourOff = new os::Button(os::Rect(), "vi_colour_off", "Disabled", new os::Message(M_VI_NOTHING));
		pcColourOff->SetIcon(pcLogo2);
		_Add(pcSizes, pcColourOff);
		pcColourOff->SetEnable(false);
		m_cControls.pop_back();
	}
	pcSizes->AddChild(new os::HLayoutSpacer(""));

	// Hover shapes in place of the frame: a red circle (a close button), a
	// pill, an SVG's outline, and none (only the icon's colour changes)
	os::HLayoutNode* pcShapes = _AddRow(root, "shapes", "Hover shapes");
	os::Button* pcClose = icon_button("vi_close", "Close", "close");
	pcClose->SetLabelShown(false);
	pcClose->SetIconSize(os::Point(16, 16));
	pcClose->SetHoverShape(os::Button::HOVER_CIRCLE);
	pcClose->SetStyleColour(os::STYLE_HOVER_BACKGROUND, os::Color32_s(232, 67, 46));
	pcClose->SetStyleColour(os::STYLE_BACKGROUND, os::Color32_s(184, 50, 31), os::STYLE_PRESSED);
	pcClose->SetStyleColour(os::STYLE_ICON, os::Color32_s(255, 255, 255), os::STYLE_HOVER);
	pcClose->SetStyleColour(os::STYLE_ICON, os::Color32_s(255, 255, 255), os::STYLE_PRESSED);
	_Add(pcShapes, pcClose, 32.0f);
	os::Button* pcCircle = icon_button("vi_circle", "Settings", "preferences-system");
	pcCircle->SetLabelShown(false);
	pcCircle->SetHoverShape(os::Button::HOVER_CIRCLE);
	_Add(pcShapes, pcCircle, 32.0f);
	os::Button* pcPill = icon_button("vi_pill", "Open recent", "document-open");
	pcPill->SetHoverShape(os::Button::HOVER_PILL);
	_Add(pcShapes, pcPill);
	static const char zStar[] =
		"<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24' viewBox='0 0 24 24'>"
		"<path d='M12 1 L15 8.5 L23 9.2 L17 14.5 L18.8 22.5 L12 18.3 L5.2 22.5 L7 14.5 L1 9.2 L9 8.5 Z' fill='#000'/></svg>";
	os::Button* pcStar = icon_button("vi_star", "Star", "edit-find");
	pcStar->SetLabelShown(false);
	pcStar->SetHoverShape(os::Button::HOVER_SVG, os::VectorImage::FromData(zStar, sizeof(zStar) - 1));
	pcStar->SetStyleColour(os::STYLE_HOVER_BACKGROUND, os::Color32_s(249, 168, 37));
	_Add(pcShapes, pcStar, 40.0f);
	os::Button* pcNone = icon_button("vi_none", "Undo", "edit-undo");
	pcNone->SetLabelShown(false);
	pcNone->SetHoverShape(os::Button::HOVER_NONE);
	pcNone->SetStyleColour(os::STYLE_ICON, os::Color32_s(30, 110, 220), os::STYLE_HOVER);
	_Add(pcShapes, pcNone, 32.0f);
	pcShapes->AddChild(new os::HLayoutSpacer(""));

	// A menu with icons, and fields with icons of their own
	os::HLayoutNode* pcFields = _AddRow(root, "fields", "Menu and fields");
	m_pcMenuButton = icon_button("vi_menu", "Edit menu", "edit-copy", M_VI_MENU);
	m_pcMenuButton->SetTarget(this);
	_Add(pcFields, m_pcMenuButton);
	m_pcPassword = new os::TextField(os::Rect(), "vi_password", "secret");
	m_pcPassword->SetPasswordMode(true);
	m_pcPassword->SetIcon(os::TextField::SIDE_TRAILING, os::String("view-reveal"));
	m_pcPassword->SetIconMessage(os::TextField::SIDE_TRAILING, new os::Message(M_VI_REVEAL));
	m_pcPassword->SetTarget(this);
	_Add(pcFields, m_pcPassword, 160.0f);
	os::TextField* pcFind = new os::TextField(os::Rect(), "vi_find", "");
	pcFind->SetPlaceholder("Find");
	pcFind->SetIcon(os::TextField::SIDE_LEADING, os::String("edit-find"));
	_Add(pcFields, pcFind, 160.0f);
	os::DropdownMenu* pcDrop = new os::DropdownMenu(os::Rect(), "vi_dropdown");
	pcDrop->SetReadOnly(true);
	static const char* const apzDrop[][2] = { { "New", "document-new" }, { "Open", "document-open" }, { "Save", "document-save" }, { "Settings", "preferences-system" } };
	for( int i = 0; i < 4; ++i )
		pcDrop->AppendItem(apzDrop[i][0], os::String(apzDrop[i][1]));
	pcDrop->SetSelection(2, false);
	_Add(pcFields, pcDrop, 150.0f);
	pcFields->AddChild(new os::HLayoutSpacer(""));

	m_pcMenu = new os::Menu(os::Rect(), "vi_edit_menu", os::ITEMS_IN_COLUMN);
	static const struct { const char* pzLabel; const char* pzIcon; const char* pzKey; } asItems[] = {
		{ "Undo", "edit-undo", "Ctrl+Z" }, { "Redo", "edit-redo", "Ctrl+Shift+Z" }, { "Cut", "edit-cut", "Ctrl+X" },
		{ "Copy", "edit-copy", "Ctrl+C" }, { "Paste", "edit-paste", "Ctrl+V" }, { "Delete", "edit-delete", "" }
	};
	for( int i = 0; i < 6; ++i )
	{
		os::MenuItem* pcItem = new os::MenuItem(asItems[i].pzLabel, new os::Message(M_VI_NOTHING), asItems[i].pzKey,
							os::VectorImage::FromTheme(asItems[i].pzIcon));
		if( i == 1 )
			pcItem->SetEnable(false);
		m_pcMenu->AddItem(pcItem);
	}

	// A list: one-colour icons in the row's text colour, white when selected
	// Busy and progress: click one to run a pretend task.  Save spins with
	// "Saving...", Upload fills under its label, the icon button fills a
	// ring round its icon, Connect spins and fails; each ends with a mark
	os::HLayoutNode* pcBusy = _AddRow(root, "busy", "Busy and progress");
	static const char* const apzTask[4][3] = {
		{ "vi_task_save", "Save", "document-save" }, { "vi_task_upload", "Upload", "document-open" },
		{ "vi_task_ring", "Download", "edit-redo" }, { "vi_task_fail", "Connect", "view-reveal" } };
	for( int i = 0; i < 4; ++i )
	{
		os::Message* pcMsg = new os::Message(M_VI_TASK);
		pcMsg->AddInt32("task", i);
		os::Button* pcTask = new os::Button(os::Rect(), apzTask[i][0], apzTask[i][1], pcMsg);
		pcTask->SetIcon(os::String(apzTask[i][2]));
		pcTask->SetTarget(this);
		m_apcTask[i] = pcTask;
		m_anTaskTicks[i] = -1;
	}
	m_apcTask[0]->SetStyle(os::Button::STYLE_ACCENT);
	m_apcTask[2]->SetLabelShown(false);
	m_apcTask[2]->SetIconSize(os::Point(20, 20));
	m_apcTask[2]->SetProgressStyle(os::Button::PROGRESS_RING);
	for( int i = 0; i < 4; ++i )
		_Add(pcBusy, m_apcTask[i], i == 2 ? 0.0f : 96.0f);
	os::BusyIndicator* pcSpin = new os::BusyIndicator(os::Rect(), "vi_spinner");
	pcSpin->Start();
	_Add(pcBusy, pcSpin);
	os::BusyIndicator* pcSpinBig = new os::BusyIndicator(os::Rect(), "vi_spinner_big");
	pcSpinBig->SetIndicatorSize(28.0f);
	pcSpinBig->Start();
	_Add(pcBusy, pcSpinBig);
	pcBusy->AddChild(new os::HLayoutSpacer(""));

	os::HLayoutNode* pcList = _AddRow(root, "list", "List");
	m_pcModel = new os::VectorItemModel();
	static const struct { const char* pzTitle; const char* pzIcon; } asRows[] = {
		{ "New document", "document-new" }, { "Open a file", "document-open" }, { "Save it", "document-save" },
		{ "Find in it", "edit-find" }, { "Settings", "preferences-system" }
	};
	for( int i = 0; i < 5; ++i )
	{
		os::ItemData s;
		s.cTitle = asRows[i].pzTitle;
		os::Image* pcImage = os::VectorImage::FromTheme(asRows[i].pzIcon);
		m_cImages.push_back(pcImage);
		s.pcImage = pcImage;
		m_pcModel->Add(s);
	}
	os::ItemList* pcItems = new os::ItemList(os::Rect(0, 0, 239, 149), "vi_list", m_pcModel);
	pcItems->SetIconSize(20.0f);
	pcItems->SelectFirst();
	os::LayoutNode* pcListNode = pcList->AddChild(pcItems, 0.0f);
	pcListNode->ExtendMinSize(os::Point(240, 150));
	pcListNode->LimitMaxSize(os::Point(240, 150));
	pcList->AddChild(new os::HLayoutSpacer(""));

	root->AddChild(new os::VLayoutSpacer("bottom"));
	insertNode(root);
}

void VectorIconsLayoutView::HandleMessage(os::Message* pcMessage) {
	switch( pcMessage->GetCode() )
	{
		case M_VI_REVEAL:
			// The eye shows the password, and hides it again
			if( m_pcPassword != NULL )
				m_pcPassword->SetPasswordMode(!m_pcPassword->IsPasswordMode());
			break;
		case M_VI_MENU:
			if( m_pcMenu != NULL && m_pcMenuButton != NULL )
				m_pcMenu->Open(m_pcMenuButton->ConvertToScreen(os::Point(0, m_pcMenuButton->GetBounds().bottom + 1)));
			break;
		case M_VI_TASK:
		{
			int32 nTask = 0;
			if( pcMessage->FindInt32("task", &nTask) != 0 || nTask < 0 || nTask > 3 || m_anTaskTicks[nTask] >= 0 )
				break;
			m_anTaskTicks[nTask] = 0;
			if( nTask == 0 )
				m_apcTask[0]->SetBusy(true, "Saving...");
			else if( nTask == 3 )
				m_apcTask[3]->SetBusy(true);
			else
				m_apcTask[nTask]->SetProgress(0.0f);
			if( !m_bTaskTimer && GetLooper() != NULL )
			{
				GetLooper()->AddTimer(this, 1, 50000, false);
				m_bTaskTimer = true;
			}
			break;
		}
		case M_VI_NOTHING:
			break;
		default:
			BaseView::HandleMessage(pcMessage);
			break;
	}
}

// The pretend tasks: 20 ticks a second, two and a half seconds each
void VectorIconsLayoutView::TimerTick(int nID) {
	if( nID != 1 )
	{
		BaseView::TimerTick(nID);
		return;
	}
	bool bAny = false;
	for( int i = 0; i < 4; ++i )
	{
		if( m_anTaskTicks[i] < 0 )
			continue;
		const int nTicks = ++m_anTaskTicks[i];
		if( i == 1 || i == 2 )
			m_apcTask[i]->SetProgress(nTicks / 50.0f);
		if( nTicks >= 50 )
		{
			m_apcTask[i]->FinishBusy(i != 3);
			m_anTaskTicks[i] = -1;
		}
		else
			bAny = true;
	}
	if( !bAny && GetLooper() != NULL )
	{
		GetLooper()->RemoveTimer(this, 1);
		m_bTaskTimer = false;
	}
}

void VectorIconsLayoutView::DetachedFromWindow() {
	if( m_bTaskTimer && GetLooper() != NULL )
		GetLooper()->RemoveTimer(this, 1);
	m_bTaskTimer = false;
	BaseView::DetachedFromWindow();
}

void VectorIconsLayoutView::alignmentChanged(os::alignment) {
}

void VectorIconsLayoutView::stateChanged(uint32 nState) {
	for( size_t i = 0; i < m_cControls.size(); ++i )
	{
		os::Control* pcControl = dynamic_cast<os::Control*>(m_cControls[i]);
		if( pcControl != NULL )
			pcControl->SetEnable(nState != os::DISABLED);
	}
}

void VectorIconsLayoutView::styleChanged(struct Style s) {
}

void VectorIconsLayoutView::reset(os::alignment alignment, os::state state) {
	stateChanged(state);
}
