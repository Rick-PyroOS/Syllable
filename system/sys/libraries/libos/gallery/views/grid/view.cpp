#include <stdio.h>
#include <sys/time.h>
#include "view.h"
#include "../../common.h"

#include <gui/image.h>

static const int TILE_COUNT = 10000;
static const int SECTION_EVERY = 100;	// a section header, then 99 tiles

// The gallery's icons at 48 x 48 (kept for the life of the program)
static os::Bitmap* g_apcIcons[5];

static os::Bitmap* big_icon(const char* pzName)
{
	os::Image* pcImage = GetImageFromResource(pzName, os::Point(48, 48));
	os::BitmapImage* pcBitmapImage = dynamic_cast<os::BitmapImage*>(pcImage);
	return pcBitmapImage != NULL ? pcBitmapImage->LockBitmap() : NULL;
}

GridLayoutView::GridLayoutView(const os::Rect& cFrame) : BaseView(cFrame) {
	m_pcTiles = new os::LambdaItemModel(
		[]() { return TILE_COUNT; },
		[](os::ItemIndex i, os::ItemData* p) {
			char z[64];
			if (i % SECTION_EVERY == 0) {
				snprintf(z, sizeof(z), "Group %d", i / SECTION_EVERY + 1);
				p->cTitle = z;
				return;
			}
			snprintf(z, sizeof(z), "Tile %d", i);
			p->cTitle = z;
			if (i % 3 == 0) {
				snprintf(z, sizeof(z), "%d KB", (i * 37) % 900 + 1);
				p->cSubtitle = z;
			}
			p->pcIcon = g_apcIcons[i % 5];
			p->bEnabled = (i % 47) != 0;
		},
		[](os::ItemIndex i) { return i % SECTION_EVERY == 0; });
	m_pcGrid = NULL;
	m_pcEvents = NULL;
}

GridLayoutView::~GridLayoutView() {
	if (m_pcGrid != NULL)
		m_pcGrid->SetModel(NULL);
	delete m_pcTiles;
}

void GridLayoutView::layout() {
	g_apcIcons[0] = big_icon("icon.svg");
	g_apcIcons[1] = big_icon("align_left.svg");
	g_apcIcons[2] = big_icon("align_center.svg");
	g_apcIcons[3] = big_icon("align_right.svg");
	g_apcIcons[4] = big_icon("toggle_on.svg");

	os::VLayoutNode* root = new os::VLayoutNode("");
	root->SetVAlignment(os::ALIGN_TOP);

	m_pcEvents = new os::StringView(os::Rect(), "events", "Arrow keys move in 2D; Shift and Ctrl select several; resize the window to rewrap");

	struct timeval t0, t1;
	gettimeofday(&t0, NULL);
	m_pcGrid = new os::ItemList(os::Rect(), "grid", m_pcTiles);
	m_pcGrid->SetGridMode(true);
	m_pcGrid->SetTileSize(os::Point(112, 104));
	m_pcGrid->SetIconSize(48);
	m_pcGrid->SetMultiSelect(true);
	gettimeofday(&t1, NULL);
	m_pcGrid->SelectFirst();
	m_pcGrid->on_selection_changed([this]() {
		std::vector<os::ItemIndex> cSel;
		m_pcGrid->GetSelection(&cSel);
		char z[128];
		snprintf(z, sizeof(z), "Tile %d, %d selected, %d to a row", m_pcGrid->GetSelected(), (int)cSel.size(), m_pcGrid->GetGridColumns());
		m_pcEvents->SetString(z);
	});
	m_pcGrid->on_invoke([this](os::ItemIndex n) {
		char z[64];
		snprintf(z, sizeof(z), "opened Tile %d", n);
		m_pcEvents->SetString(z);
	});
	{
		char z[128];
		snprintf(z, sizeof(z), "10,000 tiles in 100 groups: made in %.2f ms",
			 (t1.tv_sec - t0.tv_sec) * 1000.0 + (t1.tv_usec - t0.tv_usec) / 1000.0);
		m_pcEvents->SetString(z);
	}

	os::HLayoutNode* pcRow = new os::HLayoutNode("grid_row");
	os::LayoutNode* pcGridNode = pcRow->AddChild(m_pcGrid, 1.0f);
	pcGridNode->ExtendMinSize(os::Point(600, 440));
	root->AddChild(pcRow);

	os::HLayoutNode* pcEventsRow = new os::HLayoutNode("events_row", 0.0f);
	pcEventsRow->SetBorders(os::Rect(0, 6, 0, 0));
	pcEventsRow->AddChild(m_pcEvents);
	root->AddChild(pcEventsRow);

	insertNode(root);
}

void GridLayoutView::alignmentChanged(os::alignment) {
}

void GridLayoutView::stateChanged(uint32 nState) {
}

void GridLayoutView::styleChanged(struct Style) {
}

void GridLayoutView::reset(os::alignment alignment, os::state state) {
	alignmentChanged(alignment);
	stateChanged(state);
}
