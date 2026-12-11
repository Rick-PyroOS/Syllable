#include <stdio.h>
#include "view.h"

ListsAndTreesLayoutView::ListsAndTreesLayoutView(const os::Rect& cFrame) : BaseView(cFrame) {
	m_pcTable = new os::VectorItemModel();
	m_pcTree = new os::TreeItemModel();
	m_pcTableList = NULL;
	m_pcTreeList = NULL;
	m_pcDirectory = NULL;
	m_pcEvents = NULL;
}

ListsAndTreesLayoutView::~ListsAndTreesLayoutView() {
	if (m_pcTableList != NULL)
		m_pcTableList->SetModel(NULL);
	if (m_pcTreeList != NULL)
		m_pcTreeList->SetModel(NULL);
	delete m_pcTable;
	delete m_pcTree;
}

void ListsAndTreesLayoutView::layout() {
	struct Row { const char* pzName; const char* pzKind; const char* pzSize; int nCheck; };
	const Row asRows[] = {
		{ "file10.txt", "Text", "10 KB", -1 },
		{ "File2.txt", "Text", "200 KB", -1 },
		{ "file9.txt", "Text", "9 KB", -1 },
		{ "Backup on close", "Option", "", 1 },
		{ "Wrap long lines", "Option", "", 0 },
		{ "notes.md", "Markdown", "1.5 KB", -1 },
		{ "picture.png", "Image", "820 KB", -1 },
	};
	for (size_t i = 0; i < sizeof(asRows) / sizeof(asRows[0]); i++) {
		os::ItemData s;
		s.cTitle = asRows[i].pzName;
		s.cCells.push_back(asRows[i].pzKind);
		s.cCells.push_back(asRows[i].pzSize);
		if (asRows[i].nCheck >= 0)
			s.eCheck = asRows[i].nCheck ? os::ItemData::CHECK_ON : os::ItemData::CHECK_OFF;
		m_pcTable->Add(s);
	}

	typedef os::TreeItemModel::Node Node;
	auto fnCheck = [](const char* pzTitle, bool bOn) {
		os::ItemData s;
		s.cTitle = pzTitle;
		s.eCheck = bOn ? os::ItemData::CHECK_ON : os::ItemData::CHECK_OFF;
		return s;
	};
	Node* pcCore = m_pcTree->AddNode(NULL, fnCheck("Core system", true));
	m_pcTree->AddNode(pcCore, fnCheck("Kernel", true));
	m_pcTree->AddNode(pcCore, fnCheck("appserver", true));
	m_pcTree->AddNode(pcCore, fnCheck("Drivers", false));
	Node* pcApps = m_pcTree->AddNode(NULL, fnCheck("Applications", false));
	m_pcTree->AddNode(pcApps, fnCheck("Terminal", true));
	m_pcTree->AddNode(pcApps, fnCheck("AEdit", false));
	m_pcTree->AddNode(pcApps, fnCheck("Whisper", false));
	Node* pcDocs = m_pcTree->AddNode(NULL, "Documentation");
	m_pcTree->AddNode(pcDocs, "Manual");
	m_pcTree->AddNode(pcDocs, "API reference");
	m_pcTree->ExpandAll();

	os::VLayoutNode* root = new os::VLayoutNode("");
	root->SetVAlignment(os::ALIGN_TOP);

	m_pcEvents = new os::StringView(os::Rect(), "events", "Click a title to sort; drag a column edge; Shift, Ctrl or a rectangle select several");

	m_pcTableList = new os::ItemList(os::Rect(), "table", m_pcTable);
	m_pcTableList->SetMultiSelect(true);
	m_pcTableList->AddColumn("Name", 200);
	m_pcTableList->AddColumn("Kind", 110);
	m_pcTableList->AddColumn("Size", 90, graphics::TEXTLAYOUT_ALIGN_RIGHT);
	m_pcTableList->on_check([this](os::ItemIndex n, bool b) {
		m_pcEvents->SetString(os::String(b ? "ticked: " : "cleared: ") + m_pcTable->At(n).cTitle);
	});
	m_pcTableList->on_selection_changed([this]() {
		std::vector<os::ItemIndex> cSel;
		m_pcTableList->GetSelection(&cSel);
		char z[64];
		snprintf(z, sizeof(z), "table: %d selected", (int)cSel.size());
		m_pcEvents->SetString(z);
	});

	m_pcTreeList = new os::ItemList(os::Rect(), "tree", m_pcTree);
	m_pcTreeList->AddColumn("Component", 220);
	m_pcTreeList->on_check([this](os::ItemIndex n, bool b) {
		m_pcEvents->SetString(os::String(b ? "ticked: " : "cleared: ") + m_pcTree->GetData(m_pcTree->GetNode(n)).cTitle);
	});

	m_pcDirectory = new os::DirectoryView(os::Rect(), "/system");
	m_pcDirectory->on_path_changed([this](const os::String& cPath) {
		m_pcEvents->SetString(os::String("DirectoryView: ") + cPath);
	});

	os::HLayoutNode* pcTop = new os::HLayoutNode("top");
	os::LayoutNode* pcTableNode = pcTop->AddChild(m_pcTableList, 1.0f);
	pcTableNode->ExtendMinSize(os::Point(420, 200));
	root->AddChild(pcTop);

	os::HLayoutNode* pcBottom = new os::HLayoutNode("bottom");
	pcBottom->SetBorders(os::Rect(0, 10, 0, 0));
	os::LayoutNode* pcTreeNode = pcBottom->AddChild(m_pcTreeList, 1.0f);
	pcTreeNode->ExtendMinSize(os::Point(240, 240));
	os::LayoutNode* pcDirNode = pcBottom->AddChild(m_pcDirectory, 1.5f);
	pcDirNode->ExtendMinSize(os::Point(360, 240));
	pcDirNode->SetBorders(os::Rect(10, 0, 0, 0));
	root->AddChild(pcBottom);

	os::HLayoutNode* pcEventsRow = new os::HLayoutNode("events_row", 0.0f);
	pcEventsRow->SetBorders(os::Rect(0, 6, 0, 0));
	pcEventsRow->AddChild(m_pcEvents);
	root->AddChild(pcEventsRow);

	insertNode(root);
}

void ListsAndTreesLayoutView::alignmentChanged(os::alignment) {
}

void ListsAndTreesLayoutView::stateChanged(uint32 nState) {
	bool bEnabled = nState != os::DISABLED;
	if (m_pcTableList != NULL)
		m_pcTableList->SetEnable(bEnabled);
	if (m_pcTreeList != NULL)
		m_pcTreeList->SetEnable(bEnabled);
	if (m_pcDirectory != NULL)
		m_pcDirectory->SetEnable(bEnabled);
}

void ListsAndTreesLayoutView::styleChanged(struct Style s) {
}

void ListsAndTreesLayoutView::reset(os::alignment alignment, os::state state) {
	alignmentChanged(alignment);
	stateChanged(state);
}
