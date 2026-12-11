#include <stdio.h>
#include <sys/stat.h>
#include <dirent.h>
#include <string>
#include <vector>
#include <algorithm>
#include "view.h"
#include "../../common.h"

#include <gui/image.h>

static os::Bitmap* small_icon(const char* pzName)
{
	os::Image* pcImage = GetImageFromResource(pzName, os::Point(16, 16));
	os::BitmapImage* pcBitmapImage = dynamic_cast<os::BitmapImage*>(pcImage);
	return pcBitmapImage != NULL ? pcBitmapImage->LockBitmap() : NULL;
}

static os::Bitmap* g_pcFolderIcon = NULL;
static os::Bitmap* g_pcFileIcon = NULL;

// The full path of a node in the file tree (its title is the leaf name;
// the path is kept in pUserData as a heap std::string)
static std::string node_path(os::TreeItemModel& cModel, os::TreeItemModel::Node* pcNode)
{
	const os::ItemData& sItem = cModel.GetData(pcNode);
	return sItem.pUserData != NULL ? *static_cast<std::string*>(sItem.pUserData) : std::string("/");
}

// Add a folder's entries under pcParent: folders first, each with a lazy
// expander
static void add_folder(os::TreeItemModel& cModel, os::TreeItemModel::Node* pcParent, const std::string& cPath)
{
	DIR* pDir = opendir(cPath.c_str());
	if (pDir == NULL)
		return;
	struct Entry { std::string cName; bool bDir; off_t nSize; };
	std::vector<Entry> cEntries;
	while (struct dirent* psEnt = readdir(pDir)) {
		if (psEnt->d_name[0] == '.')
			continue;
		std::string cFull = (cPath == "/" ? "" : cPath) + "/" + psEnt->d_name;
		struct stat sStat;
		if (stat(cFull.c_str(), &sStat) < 0)
			continue;
		cEntries.push_back(Entry{ psEnt->d_name, S_ISDIR(sStat.st_mode), sStat.st_size });
	}
	closedir(pDir);
	std::sort(cEntries.begin(), cEntries.end(), [](const Entry& a, const Entry& b) {
		if (a.bDir != b.bDir)
			return a.bDir;
		return a.cName < b.cName;
	});
	for (size_t i = 0; i < cEntries.size(); i++) {
		os::ItemData s;
		s.cTitle = cEntries[i].cName.c_str();
		s.pcIcon = cEntries[i].bDir ? g_pcFolderIcon : g_pcFileIcon;
		char z[32] = "";
		if (!cEntries[i].bDir)
			snprintf(z, sizeof(z), "%.1f KB", cEntries[i].nSize / 1024.0);
		s.cCells.push_back(z);
		s.pUserData = new std::string((cPath == "/" ? "" : cPath) + "/" + cEntries[i].cName);
		cModel.AddNode(pcParent, s, cEntries[i].bDir);
	}
}

static void free_paths(os::TreeItemModel& cModel, os::TreeItemModel::Node* pcNode)
{
	for (int i = 0; i < cModel.GetChildCount(pcNode); i++) {
		os::TreeItemModel::Node* pcChild = cModel.GetChild(pcNode, i);
		free_paths(cModel, pcChild);
		delete static_cast<std::string*>(cModel.GetData(pcChild).pUserData);
	}
}

TreeLayoutView::TreeLayoutView(const os::Rect& cFrame) : BaseView(cFrame) {
	m_pcProject = new os::TreeItemModel();
	m_pcFiles = new os::TreeItemModel();
	m_pcProjectList = NULL;
	m_pcFileList = NULL;
	m_pcEvents = NULL;
}

TreeLayoutView::~TreeLayoutView() {
	if (m_pcProjectList != NULL)
		m_pcProjectList->SetModel(NULL);
	if (m_pcFileList != NULL)
		m_pcFileList->SetModel(NULL);
	free_paths(*m_pcFiles, NULL);
	delete m_pcProject;
	delete m_pcFiles;
}

void TreeLayoutView::layout() {
	g_pcFolderIcon = small_icon("icon.svg");
	g_pcFileIcon = small_icon("align_left.svg");

	// A project, built up front
	typedef os::TreeItemModel::Node Node;
	Node* pcSrc = m_pcProject->AddNode(NULL, "src", g_pcFolderIcon);
	Node* pcGui = m_pcProject->AddNode(pcSrc, "gui", g_pcFolderIcon);
	m_pcProject->AddNode(pcGui, "itemlist.cpp", g_pcFileIcon);
	m_pcProject->AddNode(pcGui, "itemmodel.cpp", g_pcFileIcon);
	m_pcProject->AddNode(pcGui, "textfield.cpp", g_pcFileIcon);
	Node* pcGraphics = m_pcProject->AddNode(pcSrc, "graphics", g_pcFolderIcon);
	m_pcProject->AddNode(pcGraphics, "controllook.cpp", g_pcFileIcon);
	m_pcProject->AddNode(pcGraphics, "textengine.cpp", g_pcFileIcon);
	m_pcProject->AddNode(pcSrc, "main.cpp", g_pcFileIcon);
	Node* pcDocs = m_pcProject->AddNode(NULL, "docs", g_pcFolderIcon);
	m_pcProject->AddNode(pcDocs, "adding-view-callbacks.md", g_pcFileIcon);
	m_pcProject->AddNode(pcDocs, "list-widget-design.md", g_pcFileIcon);
	m_pcProject->AddNode(NULL, "CMakeLists.txt", g_pcFileIcon);
	m_pcProject->AddNode(NULL, "README.md", g_pcFileIcon);
	m_pcProject->SetExpanded(pcSrc, true);
	m_pcProject->SetExpanded(pcGui, true);

	// /system, a folder at a time
	m_pcFiles->SetPopulateFunction([](os::TreeItemModel& cModel, os::TreeItemModel::Node* pcNode) {
		add_folder(cModel, pcNode, node_path(cModel, pcNode));
	});
	add_folder(*m_pcFiles, NULL, "/system");

	os::VLayoutNode* root = new os::VLayoutNode("");
	root->SetVAlignment(os::ALIGN_TOP);

	m_pcEvents = new os::StringView(os::Rect(), "events", "Right/Left open and close; click a triangle; click a title on the right to sort each level");

	m_pcProjectList = new os::ItemList(os::Rect(), "project", m_pcProject);
	m_pcProjectList->SetIconSize(16);
	m_pcProjectList->SelectFirst();
	m_pcProjectList->on_expanded([this](os::ItemIndex n, bool bOpen) {
		m_pcEvents->SetString(os::String(bOpen ? "opened: " : "closed: ") + m_pcProject->GetData(m_pcProject->GetNode(n)).cTitle);
	});
	m_pcProjectList->on_invoke([this](os::ItemIndex n) {
		m_pcEvents->SetString(os::String("invoked: ") + m_pcProject->GetData(m_pcProject->GetNode(n)).cTitle);
	});

	m_pcFileList = new os::ItemList(os::Rect(), "files", m_pcFiles);
	m_pcFileList->SetIconSize(16);
	m_pcFileList->SetMultiSelect(true);
	m_pcFileList->AddColumn("Name", 300, graphics::TEXTLAYOUT_ALIGN_LEFT);
	m_pcFileList->AddColumn("Size", 90, graphics::TEXTLAYOUT_ALIGN_RIGHT);
	m_pcFileList->SelectFirst();
	m_pcFileList->on_expanded([this](os::ItemIndex n, bool bOpen) {
		char z[256];
		snprintf(z, sizeof(z), "%s %s: %d rows shown", bOpen ? "opened" : "closed",
			 node_path(*m_pcFiles, m_pcFiles->GetNode(n)).c_str(), m_pcFiles->GetCount());
		m_pcEvents->SetString(z);
	});

	os::HLayoutNode* pcLists = new os::HLayoutNode("lists");
	os::LayoutNode* pcLeft = pcLists->AddChild(m_pcProjectList, 1.0f);
	pcLeft->ExtendMinSize(os::Point(260, 420));
	os::LayoutNode* pcRight = pcLists->AddChild(m_pcFileList, 1.5f);
	pcRight->ExtendMinSize(os::Point(360, 420));
	pcRight->SetBorders(os::Rect(10, 0, 0, 0));
	root->AddChild(pcLists);

	os::HLayoutNode* pcEventsRow = new os::HLayoutNode("events_row", 0.0f);
	pcEventsRow->SetBorders(os::Rect(0, 6, 0, 0));
	pcEventsRow->AddChild(m_pcEvents);
	root->AddChild(pcEventsRow);

	insertNode(root);
}

void TreeLayoutView::alignmentChanged(os::alignment) {
}

void TreeLayoutView::stateChanged(uint32 nState) {
	bool bEnabled = nState != os::DISABLED;
	if (m_pcProjectList != NULL)
		m_pcProjectList->SetEnable(bEnabled);
	if (m_pcFileList != NULL)
		m_pcFileList->SetEnable(bEnabled);
}

void TreeLayoutView::styleChanged(struct Style) {
}

void TreeLayoutView::reset(os::alignment alignment, os::state state) {
	alignmentChanged(alignment);
	stateChanged(state);
}
