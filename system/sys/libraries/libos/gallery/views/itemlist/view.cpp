#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <vector>
#include "view.h"
#include "../../common.h"

#include <gui/image.h>
#include <gui/menu.h>

static double now_ms()
{
	struct timeval tv;
	gettimeofday(&tv, NULL);
	return tv.tv_sec * 1000.0 + tv.tv_usec / 1000.0;
}

// The gallery's own icons, as bitmaps for ItemData::pcIcon (kept for the
// life of the program)
static os::Bitmap* icon_bitmap(const char* pzName)
{
	os::Image* pcImage = GetImageFromResource(pzName, os::Point(24, 24));
	os::BitmapImage* pcBitmapImage = dynamic_cast<os::BitmapImage*>(pcImage);
	return pcBitmapImage != NULL ? pcBitmapImage->LockBitmap() : NULL;
}

static const int BIG_COUNT = 100000;

ItemListLayoutView::ItemListLayoutView(const os::Rect& cFrame) : BaseView(cFrame) {
	m_pcCommands = new os::VectorItemModel();
	m_pcBig = new os::LambdaItemModel(
		[]() { return BIG_COUNT; },
		[](os::ItemIndex i, os::ItemData* p) {
			char z[64];
			if (i % 1000 == 0) {
				snprintf(z, sizeof(z), "Rows %d to %d", i + 1, i + 999);
				p->cTitle = z;
				return;
			}
			snprintf(z, sizeof(z), "Row %d", i);
			p->cTitle = z;
			snprintf(z, sizeof(z), "%d KB", (i * 37) % 9000 + 1);
			p->cAccessory = z;
		},
		[](os::ItemIndex i) { return i % 1000 == 0; });
	m_pcCommandList = NULL;
	m_pcBigList = NULL;
	m_pcEvents = NULL;
	m_pcTiming = NULL;
}

ItemListLayoutView::~ItemListLayoutView() {
	// The lists stop listening when they go; they are children, deleted
	// with the view after this
	if (m_pcCommandList != NULL)
		m_pcCommandList->SetModel(NULL);
	if (m_pcBigList != NULL)
		m_pcBigList->SetModel(NULL);
	delete m_pcCommands;
	delete m_pcBig;
}

void ItemListLayoutView::layout() {
	os::Bitmap* pcApp = icon_bitmap("icon.svg");
	os::Bitmap* pcLeft = icon_bitmap("align_left.svg");
	os::Bitmap* pcCenter = icon_bitmap("align_center.svg");
	os::Bitmap* pcRight = icon_bitmap("align_right.svg");
	os::Bitmap* pcOn = icon_bitmap("toggle_on.svg");

	struct Row { const char* pzTitle; const char* pzSubtitle; const char* pzAccessory; const char* pzShortcut; os::Bitmap* pcIcon; bool bEnabled; };
	const Row asSuggestions[] = {
		{ "Open Terminal", "Applications", "Application", "Ctrl+T", pcApp, true },
		{ "Search Files", "Find files by name or content", "Command", "Ctrl+F", pcLeft, true },
		{ "Clipboard History", "Everything you copied today", "Command", "Ctrl+Shift+V", pcCenter, true },
	};
	const Row asCommands[] = {
		{ "Toggle Dark Mode", "Appearance", "", "Ctrl+D", pcOn, true },
		{ "Lock Screen", NULL, "System", "", pcRight, true },
		{ "Restart", "Not available in this demo", "System", "", pcRight, false },
		{ "A row whose title is long enough to be cut short with an ellipsis", "So is this subtitle, which goes on and on past the edge of the list", "Long", "", pcApp, true },
	};

	std::vector<os::ItemData> cItems;
	os::ItemData sSection;
	sSection.eKind = os::ItemData::SECTION;
	sSection.cTitle = "Suggestions";
	cItems.push_back(sSection);
	for (size_t i = 0; i < sizeof(asSuggestions) / sizeof(asSuggestions[0]); i++) {
		os::ItemData s;
		s.cTitle = asSuggestions[i].pzTitle;
		if (asSuggestions[i].pzSubtitle) s.cSubtitle = asSuggestions[i].pzSubtitle;
		s.cAccessory = asSuggestions[i].pzAccessory;
		s.cShortcut = asSuggestions[i].pzShortcut;
		s.pcIcon = asSuggestions[i].pcIcon;
		s.bEnabled = asSuggestions[i].bEnabled;
		cItems.push_back(s);
	}
	sSection.cTitle = "Commands";
	cItems.push_back(sSection);
	for (size_t i = 0; i < sizeof(asCommands) / sizeof(asCommands[0]); i++) {
		os::ItemData s;
		s.cTitle = asCommands[i].pzTitle;
		if (asCommands[i].pzSubtitle) s.cSubtitle = asCommands[i].pzSubtitle;
		s.cAccessory = asCommands[i].pzAccessory;
		s.cShortcut = asCommands[i].pzShortcut;
		s.pcIcon = asCommands[i].pcIcon;
		s.bEnabled = asCommands[i].bEnabled;
		cItems.push_back(s);
	}
	m_pcCommands->Assign(cItems);

	os::VLayoutNode* root = new os::VLayoutNode("");
	root->SetVAlignment(os::ALIGN_TOP);

	m_pcEvents = new os::StringView(os::Rect(), "events", "Click, double-click, arrows, Enter, type to jump; on the right, Shift, Ctrl or drag a rectangle");
	m_pcTiming = new os::StringView(os::Rect(), "timing", "");

	m_pcCommandList = new os::ItemList(os::Rect(), "commands", m_pcCommands);
	m_pcCommandList->SelectFirst();
	m_pcCommandList->on_selection_changed([this]() {
		os::ItemIndex n = m_pcCommandList->GetSelected();
		if (n >= 0)
			m_pcEvents->SetString(os::String("selected: ") + m_pcCommands->At(n).cTitle);
	});
	m_pcCommandList->on_invoke([this](os::ItemIndex n) {
		m_pcEvents->SetString(os::String("invoked: ") + m_pcCommands->At(n).cTitle);
	});
	m_pcCommandList->on_context_menu([this](os::ItemIndex n, os::Menu& cMenu) {
		cMenu.AddItem("Run", NULL);
		cMenu.AddItem("Copy Name", NULL);
		cMenu.AddItem("Add to Favourites", NULL);
		m_pcEvents->SetString(os::String("menu for: ") + m_pcCommands->At(n).cTitle);
	});

	double vStart = now_ms();
	m_pcBigList = new os::ItemList(os::Rect(), "big", m_pcBig);
	double vMade = now_ms() - vStart;
	m_pcBigList->SetMultiSelect(true);
	m_pcBigList->Select(1);
	m_pcBigList->on_selection_changed([this]() {
		std::vector<os::ItemIndex> cSel;
		m_pcBigList->GetSelection(&cSel);
		char z[96];
		snprintf(z, sizeof(z), "big list: %d selected, current row %d", (int)cSel.size(), m_pcBigList->GetSelected());
		m_pcEvents->SetString(z);
	});
	{
		char z[128];
		snprintf(z, sizeof(z), "100,000 rows with 100 sections: list made and laid out in %.2f ms", vMade);
		m_pcTiming->SetString(z);
	}

	os::HLayoutNode* pcLists = new os::HLayoutNode("lists");
	os::LayoutNode* pcLeftNode = pcLists->AddChild(m_pcCommandList, 1.0f);
	pcLeftNode->ExtendMinSize(os::Point(320, 420));
	os::LayoutNode* pcRightNode = pcLists->AddChild(m_pcBigList, 1.0f);
	pcRightNode->ExtendMinSize(os::Point(260, 420));
	pcRightNode->SetBorders(os::Rect(10, 0, 0, 0));
	root->AddChild(pcLists);

	os::HLayoutNode* pcEventsRow = new os::HLayoutNode("events_row", 0.0f);
	pcEventsRow->SetBorders(os::Rect(0, 6, 0, 0));
	pcEventsRow->AddChild(m_pcEvents);
	root->AddChild(pcEventsRow);
	os::HLayoutNode* pcTimingRow = new os::HLayoutNode("timing_row", 0.0f);
	pcTimingRow->AddChild(m_pcTiming);
	root->AddChild(pcTimingRow);

	insertNode(root);
}

void ItemListLayoutView::alignmentChanged(os::alignment) {
}

void ItemListLayoutView::stateChanged(uint32 nState) {
	bool bEnabled = nState != os::DISABLED;
	if (m_pcCommandList != NULL)
		m_pcCommandList->SetEnable(bEnabled);
	if (m_pcBigList != NULL)
		m_pcBigList->SetEnable(bEnabled);
}

void ItemListLayoutView::styleChanged(struct Style) {
}

void ItemListLayoutView::reset(os::alignment alignment, os::state state) {
	alignmentChanged(alignment);
	stateChanged(state);
}
