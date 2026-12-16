#include <stdio.h>
#include "view.h"
#include "../../common.h"
#include <gui/checkmenu.h>

// The width the controls get
static const float CONTROL_WIDTH = 200.0f;
// A frame's border and inner spacing on both sides
static const float COLUMN_PADDING = 24.0f;

static const char* const g_apzFruit[] = { "Apples", "Oranges", "Peaches", "Strawberries", NULL };

static const char* const g_apzCountries[] = {
	"Argentina", "Australia", "Austria", "Belgium", "Brazil", "Canada", "Chile", "Denmark",
	"Egypt", "Finland", "France", "Germany", "Greece", "Iceland", "India", "Ireland",
	"Italy", "Japan", "Kenya", "Mexico", "Netherlands", "New Zealand", "Norway", "Peru",
	"Poland", "Portugal", "South Africa", "Spain", "Sweden", "Switzerland", "United Kingdom",
	"United States", NULL };

static void fill(os::DropdownMenu* pcMenu, const char* const* ppzItems){
	for (int i = 0; ppzItems[i] != NULL; i++)
		pcMenu->AppendItem(ppzItems[i]);
}

static os::StringView* label(const char* pzText, bool bSecondary){
	os::StringView* pcLabel = new os::StringView(os::Rect(), "label", pzText, os::DTF_ALIGN_LEFT);
	if (bSecondary)
		pcLabel->SetStyle(os::StringView::STYLE_SECONDARY);
	return pcLabel;
}

MenusLayoutView::MenusLayoutView(const os::Rect& cFrame) : BaseView(cFrame){
	m_pcChoice = NULL;
}

os::Bitmap* MenusLayoutView::icon(const char* pzResource){
	os::BitmapImage* pcImage = dynamic_cast<os::BitmapImage*>(GetImageFromResource(pzResource, os::Point(20, 20)));
	if (pcImage == NULL)
		return NULL;
	// Kept locked (and never freed) for the page's life
	os::Bitmap* pcBitmap = pcImage->LockBitmap();
	m_cIcons.push_back(pcBitmap);
	return pcBitmap;
}

// The countries matching cQuery (all of them for ""), as list rows
static std::vector<os::ItemData> find_countries(const os::String& cQuery){
	std::vector<os::ItemData> cRows;
	os::String cLower = os::String(cQuery).Lower();
	for (int i = 0; g_apzCountries[i] != NULL; i++){
		if (cLower.size() == 0 || os::String(g_apzCountries[i]).Lower().find(cLower.str()) != std::string::npos){
			os::ItemData sRow;
			sRow.cTitle = g_apzCountries[i];
			cRows.push_back(sRow);
		}
	}
	return cRows;
}

// A row: the state's name over the control, at the column's width; the
// note is the control's tooltip
void MenusLayoutView::addRow(os::VLayoutNode* pcParent, const char* pzLabel, const char* pzNote, os::View* pcControl){
	os::StringView* pcLabel = label(pzLabel, true);
	os::LayoutNode* pcLabelNode = pcParent->AddChild(pcLabel, 0.0f);
	pcLabelNode->LimitMaxSize(os::Point(os::COORD_MAX, pcLabel->GetPreferredSize(false).y));
	pcParent->AddChild(new os::VLayoutSpacer("", 2, 2));

	os::HLayoutNode* pcRow = new os::HLayoutNode("row");
	const os::Point cSize = pcControl->GetPreferredSize(false);
	os::LayoutNode* pcControlNode = pcRow->AddChild(pcControl, 0.0f);
	pcControlNode->LimitMaxSize(os::Point(std::max(cSize.x, CONTROL_WIDTH), cSize.y));
	pcControlNode->ExtendMinSize(os::Point(std::max(cSize.x, CONTROL_WIDTH), 0.0f));
	pcRow->AddChild(new os::HLayoutSpacer(""));
	pcParent->AddChild(pcRow);
	pcParent->AddChild(new os::VLayoutSpacer("", 6, 6));
	if (pzNote != NULL && pzNote[0] != '\0')
		pcControl->SetToolTip(pzNote);
}

os::DropdownMenu* MenusLayoutView::makeDropdown(const char* pzName){
	os::DropdownMenu* pcMenu = new os::DropdownMenu(os::Rect(), pzName);
	pcMenu->on_selection_changed([this, pcMenu](int nSelection, bool bFinal){
		if (bFinal)
			showChoice(os::String(pcMenu->GetName()) + ": " + pcMenu->GetCurrentString());
	});
	return pcMenu;
}

os::PopupMenu* MenusLayoutView::addPopup(os::VLayoutNode* pcParent, const char* pzLabel, const char* pzNote, os::PopupMenu* pcPopup){
	addRow(pcParent, pzLabel, pzNote, pcPopup);
	return pcPopup;
}

void MenusLayoutView::showChoice(const os::String& cText){
	if (m_pcChoice != NULL)
		m_pcChoice->SetString(cText);
}

static os::Menu* fruit_menu(){
	os::Menu* pcMenu = new os::Menu(os::Rect(), "", os::ITEMS_IN_COLUMN);
	for (int i = 0; g_apzFruit[i] != NULL; i++)
		pcMenu->AddAction(g_apzFruit[i], new os::Message(), "", NULL);
	return pcMenu;
}

void MenusLayoutView::layout(){
	m_cDropdowns.clear();
	m_cPopups.clear();

	os::VLayoutNode* root = new os::VLayoutNode("menus_root");
	root->SetVAlignment(os::ALIGN_TOP);

	// Three columns: dropdown states, lists and search, popup menus
	os::FrameView* pcDropFrame = new os::FrameView(os::Rect(), "dropdown_frame", "Dropdown menus");
	os::VLayoutNode* pcDrop = new os::VLayoutNode("dropdowns");
	os::FrameView* pcListFrame = new os::FrameView(os::Rect(), "list_frame", "Lists and search");
	os::VLayoutNode* pcList = new os::VLayoutNode("lists");

	os::DropdownMenu* pcMenu;

	pcMenu = makeDropdown("Pick from a list");
	fill(pcMenu, g_apzFruit);
	pcMenu->SetReadOnly(true);
	pcMenu->SetSelection(1, false);
	addRow(pcDrop, "Pick from a list", "Read only: a choice from the list", pcMenu);
	m_cDropdowns.push_back(pcMenu);

	pcMenu = makeDropdown("Nothing chosen");
	fill(pcMenu, g_apzFruit);
	pcMenu->SetReadOnly(true);
	addRow(pcDrop, "Nothing chosen", "Read only, before a choice is made", pcMenu);
	m_cDropdowns.push_back(pcMenu);

	pcMenu = makeDropdown("Editable");
	fill(pcMenu, g_apzFruit);
	pcMenu->SetCurrentString("Plums");
	pcMenu->SetEditMessage(new os::Message());
	addRow(pcDrop, "Editable", "Type anything, or pick from the list", pcMenu);
	m_cDropdowns.push_back(pcMenu);

	pcMenu = makeDropdown("Long list");
	fill(pcMenu, g_apzCountries);
	pcMenu->SetReadOnly(true);
	pcMenu->SetSelection(29, false);
	addRow(pcList, "Long list", "More than seven items: the list has a search box", pcMenu);
	m_cDropdowns.push_back(pcMenu);

	pcMenu = makeDropdown("Long, no search");
	fill(pcMenu, g_apzCountries);
	pcMenu->SetReadOnly(true);
	pcMenu->SetSearchMode(os::DropdownMenu::SEARCH_NEVER);
	pcMenu->SetSelection(0, false);
	addRow(pcList, "Long, no search", "Search turned off: the list scrolls", pcMenu);
	m_cDropdowns.push_back(pcMenu);

	pcMenu = makeDropdown("Short, with search");
	fill(pcMenu, g_apzFruit);
	pcMenu->SetReadOnly(true);
	pcMenu->SetSearchMode(os::DropdownMenu::SEARCH_ALWAYS);
	pcMenu->SetSelection(0, false);
	addRow(pcList, "Short, with search", "Search turned on for a short list", pcMenu);
	m_cDropdowns.push_back(pcMenu);

	pcMenu = makeDropdown("With icons");
	pcMenu->AppendItem("Left", icon("align_left.svg"), "Lines start at the left edge");
	pcMenu->AppendItem("Center", icon("align_center.svg"), "Lines are centred");
	pcMenu->AppendItem("Right", icon("align_right.svg"), "Lines end at the right edge");
	pcMenu->SetReadOnly(true);
	pcMenu->SetSelection(0, false);
	addRow(pcList, "With icons", "Icons and subtitles; the icon shows in the field too", pcMenu);
	m_cDropdowns.push_back(pcMenu);

	pcMenu = makeDropdown("Sections");
	{
		os::ItemData sSection;
		sSection.eKind = os::ItemData::SECTION;
		sSection.cTitle = "Fruit";
		pcMenu->AppendItem(sSection);
		fill(pcMenu, g_apzFruit);
		sSection.cTitle = "Vegetables";
		pcMenu->AppendItem(sSection);
		pcMenu->AppendItem("Carrots");
		pcMenu->AppendItem("Leeks");
	}
	pcMenu->SetReadOnly(true);
	pcMenu->SetSelection(1, false);
	addRow(pcList, "Sections", "Grouped items under headers", pcMenu);
	m_cDropdowns.push_back(pcMenu);

	pcMenu = makeDropdown("Sync provider");
	pcMenu->SetReadOnly(true);
	pcMenu->SetSearchProvider([](const os::String& cQuery, os::DropdownMenu::SearchReply fnReply){
		fnReply(find_countries(cQuery));	// Answers at once
	});
	pcMenu->SetSearchDelay(0);
	pcMenu->SetCurrentString("Choose a country");
	addRow(pcList, "Sync provider", "Your own search, answering at once", pcMenu);
	m_cDropdowns.push_back(pcMenu);

	pcMenu = makeDropdown("Async provider");
	pcMenu->SetReadOnly(true);
	pcMenu->SetSearchProvider([this](const os::String& cQuery, os::DropdownMenu::SearchReply fnReply){
		// Answers 0.6 s later, like a slow source; a newer query drops this answer
		os::String cCopy = cQuery;
		if (GetLooper() != NULL)
			GetLooper()->AddTimer(this, 600000LL, true, [fnReply, cCopy](){ fnReply(find_countries(cCopy)); });
	});
	pcMenu->SetCurrentString("Choose a country");
	addRow(pcList, "Async provider", "Debounced 150 ms; answers after 0.6 s", pcMenu);
	m_cDropdowns.push_back(pcMenu);

	pcMenu = makeDropdown("Disabled");
	fill(pcMenu, g_apzFruit);
	pcMenu->SetReadOnly(true);
	pcMenu->SetSelection(2, false);
	pcMenu->SetEnable(false);
	addRow(pcDrop, "Disabled", "Always disabled", pcMenu);

	pcMenu = makeDropdown("Disabled, editable");
	fill(pcMenu, g_apzFruit);
	pcMenu->SetCurrentString("Plums");
	pcMenu->SetEnable(false);
	addRow(pcDrop, "Disabled, editable", "Always disabled", pcMenu);

	pcDrop->AddChild(new os::VLayoutSpacer(""));
	pcDropFrame->SetRoot(pcDrop);
	pcList->AddChild(new os::VLayoutSpacer(""));
	pcListFrame->SetRoot(pcList);

	// Popup menus
	os::FrameView* pcPopFrame = new os::FrameView(os::Rect(), "popup_frame", "Popup menus");
	os::VLayoutNode* pcPop = new os::VLayoutNode("popups");

	m_cPopups.push_back(addPopup(pcPop, "With an icon", "Icon, label and arrow",
		new os::PopupMenu(os::Rect(), "", "Produce", fruit_menu(), GetImageFromResource("toggle_on.svg"))));
	m_cPopups.push_back(addPopup(pcPop, "Label only", "No icon",
		new os::PopupMenu(os::Rect(), "", "Produce", fruit_menu())));
	os::PopupMenu* pcNoArrow = new os::PopupMenu(os::Rect(), "", "Produce", fruit_menu(), GetImageFromResource("toggle_on.svg"));
	pcNoArrow->SetDrawArrow(false);
	m_cPopups.push_back(addPopup(pcPop, "No arrow", "SetDrawArrow( false )", pcNoArrow));
	os::Menu* pcViewMenu = new os::Menu(os::Rect(), "", os::ITEMS_IN_COLUMN);
	pcViewMenu->AddItem(new os::CheckMenu("Show grid", new os::Message(), true));
	pcViewMenu->AddItem(new os::CheckMenu("Show rulers", new os::Message(), false));
	pcViewMenu->AddItem(new os::CheckMenu("Snap to grid", new os::Message(), true));
	m_cPopups.push_back(addPopup(pcPop, "Check items", "CheckMenu items in the menu",
		new os::PopupMenu(os::Rect(), "", "View", pcViewMenu)));
	os::PopupMenu* pcDisabled = new os::PopupMenu(os::Rect(), "", "Produce", fruit_menu(), GetImageFromResource("toggle_on.svg"));
	pcDisabled->SetEnabled(false, true);
	addPopup(pcPop, "Disabled", "Always disabled", pcDisabled);

	pcPop->AddChild(new os::VLayoutSpacer(""));
	pcPopFrame->SetRoot(pcPop);

	// Each column at least as wide as its controls and the frame's padding
	os::HLayoutNode* pcColumns = new os::HLayoutNode("columns");
	os::View* apcColumns[] = { pcDropFrame, pcListFrame, pcPopFrame };
	for (int i = 0; i < 3; i++){
		if (i > 0)
			pcColumns->AddChild(new os::HLayoutSpacer("", 8, 8));
		pcColumns->AddChild(apcColumns[i])->ExtendMinSize(os::Point(CONTROL_WIDTH + COLUMN_PADDING, 0.0f));
	}
	root->AddChild(pcColumns);
	root->AddChild(new os::VLayoutSpacer("", 8, 8));

	// What was last picked
	os::HLayoutNode* pcChoiceRow = new os::HLayoutNode("choice_row");
	pcChoiceRow->AddChild(label("Last choice:", true), 0.0f);
	pcChoiceRow->AddChild(new os::HLayoutSpacer("", 6, 6));
	m_pcChoice = label("(none yet)", false);
	m_pcChoice->SetMinPreferredSize(30);
	pcChoiceRow->AddChild(m_pcChoice, 0.0f);
	pcChoiceRow->AddChild(new os::HLayoutSpacer(""));
	root->AddChild(pcChoiceRow);

	root->AddChild(new os::VLayoutSpacer(""));
	insertNode(root);
}

void MenusLayoutView::alignmentChanged(os::alignment) {
}

void MenusLayoutView::stateChanged(uint32 nState){
	bool bEnable = true;
	switch (nState){
		case os::DISABLED:
			bEnable = false;
			break;
		case os::ACTIVE:
		case os::HOVERED:
			printf("Menus: SetState -> ACTIVE/HOVERED not implemented yet\n");
			break;
		case os::NORMAL:
		default:
			break;
	}
	for (size_t i = 0; i < m_cDropdowns.size(); i++)
		m_cDropdowns[i]->SetEnable(bEnable);
	for (size_t i = 0; i < m_cPopups.size(); i++)
		m_cPopups[i]->SetEnabled(bEnable, true);
}

void MenusLayoutView::styleChanged(struct Style s){

}

void MenusLayoutView::reset(os::alignment alignment,os::state state){
	alignmentChanged(alignment);
	stateChanged(state);
}
