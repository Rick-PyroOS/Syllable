#include <stdio.h>
#include "view.h"
#include "../../common.h"

#include <util/message.h>
#include <gui/control.h>
#include <gui/stringview.h>
#include <gui/vectorimage.h>
#include <gui/viewstyle.h>

enum
{
	M_VI_REVEAL = 1100,	/* past the gallery's own codes (messages.h) */
	M_VI_MENU,
	M_VI_NOTHING
};

VectorIconsLayoutView::VectorIconsLayoutView(const os::Rect& cFrame) : BaseView(cFrame){
	m_pcPassword = NULL;
	m_pcMenuButton = NULL;
	m_pcMenu = NULL;
	m_pcModel = NULL;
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
		case M_VI_NOTHING:
			break;
		default:
			BaseView::HandleMessage(pcMessage);
			break;
	}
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
