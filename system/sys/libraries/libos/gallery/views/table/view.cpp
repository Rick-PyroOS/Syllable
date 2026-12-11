#include <stdio.h>
#include <vector>
#include "view.h"
#include "../../common.h"

#include <gui/image.h>

// The gallery's own icons, as 16 x 16 bitmaps for ItemData::pcIcon (kept
// for the life of the program)
static os::Bitmap* small_icon(const char* pzName)
{
	os::Image* pcImage = GetImageFromResource(pzName, os::Point(16, 16));
	os::BitmapImage* pcBitmapImage = dynamic_cast<os::BitmapImage*>(pcImage);
	return pcBitmapImage != NULL ? pcBitmapImage->LockBitmap() : NULL;
}

TableLayoutView::TableLayoutView(const os::Rect& cFrame) : BaseView(cFrame) {
	m_pcFiles = new os::VectorItemModel();
	m_pcTable = NULL;
	m_pcEvents = NULL;
}

TableLayoutView::~TableLayoutView() {
	if (m_pcTable != NULL)
		m_pcTable->SetModel(NULL);
	delete m_pcFiles;
}

void TableLayoutView::layout() {
	os::Bitmap* pcDoc = small_icon("align_left.svg");
	os::Bitmap* pcPicture = small_icon("icon.svg");

	struct File { const char* pzName; const char* pzKind; const char* pzSize; const char* pzModified; };
	const File asDocuments[] = {
		{ "Report 2026.odt", "Document", "48 KB", "2026-11-30 14:02" },
		{ "notes.txt", "Text", "3 KB", "2026-12-06 09:15" },
		{ "Budget.ods", "Spreadsheet", "112 KB", "2026-10-12 17:40" },
		{ "chapter10.md", "Markdown", "21 KB", "2026-12-01 08:00" },
		{ "chapter9.md", "Markdown", "19 KB", "2026-11-28 22:31" },
		{ "chapter2.md", "Markdown", "9 KB", "2026-09-03 11:11" },
		{ "Invoice-0042.pdf", "PDF", "1.2 MB", "2026-08-21 10:05" },
		{ "Talk slides.odp", "Presentation", "4 MB", "2026-07-14 16:20" },
	};
	const File asPictures[] = {
		{ "beach.jpg", "JPEG image", "2 MB", "2026-07-02 13:44" },
		{ "screenshot 12.png", "PNG image", "640 KB", "2026-12-06 15:01" },
		{ "screenshot 9.png", "PNG image", "580 KB", "2026-12-05 19:22" },
		{ "logo.svg", "SVG image", "6 KB", "2026-03-17 09:30" },
		{ "family.heic", "HEIC image", "3 MB", "2026-06-11 18:03" },
	};

	m_pcFiles->AddSection("Documents");
	for (size_t i = 0; i < sizeof(asDocuments) / sizeof(asDocuments[0]); i++) {
		os::ItemData s;
		s.cTitle = asDocuments[i].pzName;
		s.cCells.push_back(asDocuments[i].pzKind);
		s.cCells.push_back(asDocuments[i].pzSize);
		s.cCells.push_back(asDocuments[i].pzModified);
		s.pcIcon = pcDoc;
		m_pcFiles->Add(s);
	}
	m_pcFiles->AddSection("Pictures");
	for (size_t i = 0; i < sizeof(asPictures) / sizeof(asPictures[0]); i++) {
		os::ItemData s;
		s.cTitle = asPictures[i].pzName;
		s.cCells.push_back(asPictures[i].pzKind);
		s.cCells.push_back(asPictures[i].pzSize);
		s.cCells.push_back(asPictures[i].pzModified);
		s.pcIcon = pcPicture;
		m_pcFiles->Add(s);
	}

	os::VLayoutNode* root = new os::VLayoutNode("");
	root->SetVAlignment(os::ALIGN_TOP);

	m_pcEvents = new os::StringView(os::Rect(), "events", "Click a column title to sort; drag a title's edge to resize");

	m_pcTable = new os::ItemList(os::Rect(), "table", m_pcFiles);
	m_pcTable->SetIconSize(16);
	m_pcTable->SetMultiSelect(true);
	m_pcTable->AddColumn("Name", 260);
	m_pcTable->AddColumn("Kind", 140);
	m_pcTable->AddColumn("Size", 90, graphics::TEXTLAYOUT_ALIGN_RIGHT);
	m_pcTable->AddColumn("Modified", 150);
	m_pcTable->SortBy(0, true);
	m_pcTable->SelectFirst();
	m_pcTable->on_invoke([this](os::ItemIndex n) {
		m_pcEvents->SetString(os::String("opened: ") + m_pcFiles->At(n).cTitle);
	});
	m_pcTable->on_selection_changed([this]() {
		os::ItemIndex n = m_pcTable->GetSelected();
		if (n >= 0)
			m_pcEvents->SetString(os::String("selected: ") + m_pcFiles->At(n).cTitle);
	});
	m_pcTable->on_column_resized([this](int nColumn) {
		char z[96];
		snprintf(z, sizeof(z), "column \"%s\" is now %.0f wide", m_pcTable->GetColumnTitle(nColumn).c_str(), m_pcTable->GetColumnWidth(nColumn));
		m_pcEvents->SetString(z);
	});

	os::HLayoutNode* pcRow = new os::HLayoutNode("table_row");
	os::LayoutNode* pcTableNode = pcRow->AddChild(m_pcTable, 1.0f);
	pcTableNode->ExtendMinSize(os::Point(600, 420));
	root->AddChild(pcRow);

	os::HLayoutNode* pcEventsRow = new os::HLayoutNode("events_row", 0.0f);
	pcEventsRow->SetBorders(os::Rect(0, 6, 0, 0));
	pcEventsRow->AddChild(m_pcEvents);
	root->AddChild(pcEventsRow);

	insertNode(root);
}

void TableLayoutView::alignmentChanged(os::alignment) {
}

void TableLayoutView::stateChanged(uint32 nState) {
}

void TableLayoutView::styleChanged(struct Style) {
}

void TableLayoutView::reset(os::alignment alignment, os::state state) {
	alignmentChanged(alignment);
	stateChanged(state);
}
