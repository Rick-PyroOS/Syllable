#include <stdio.h>
#include "view.h"
#include "../../common.h"

#include <gui/stringview.h>
#include <gui/layoutview.h>

#include <gui/image.h>

enum
{
	M_ICONS_VIEW = 1100,	/* past the gallery's own codes (messages.h); "type" is the view */
	M_ICONS_SORT
};

enum { VIEW_ICONS, VIEW_LIST, VIEW_DETAILS };

// The gallery's own icons, as bitmaps for ItemData::pcIcon (kept for the
// life of the program)
static os::Bitmap* icon_bitmap(const char* pzName, int nSize)
{
	os::Image* pcImage = GetImageFromResource(pzName, os::Point(nSize, nSize));
	os::BitmapImage* pcBitmapImage = dynamic_cast<os::BitmapImage*>(pcImage);
	return pcBitmapImage != NULL ? pcBitmapImage->LockBitmap() : NULL;
}

IconsLayoutView::IconsLayoutView(const os::Rect& cFrame) : BaseView(cFrame){
	m_pcModel = new os::VectorItemModel();
	m_pcIcons = NULL;
	m_pcColours = NULL;
	m_bAscending = true;
}

IconsLayoutView::~IconsLayoutView() {
	if (m_pcIcons != NULL)
		m_pcIcons->SetModel(NULL);
	delete m_pcModel;
}

void IconsLayoutView::setView(int nView) {
	switch (nView) {
		case VIEW_ICONS:
			m_pcIcons->ClearColumns();
			m_pcIcons->SetIconSize(32);
			m_pcIcons->SetTileSize(os::Point(96, 84));
			m_pcIcons->SetGridMode(true);
			break;
		case VIEW_LIST:
			m_pcIcons->SetGridMode(false);
			m_pcIcons->ClearColumns();
			m_pcIcons->SetIconSize(20);
			break;
		case VIEW_DETAILS:
			m_pcIcons->SetGridMode(false);
			m_pcIcons->SetIconSize(16);
			if (m_pcIcons->GetColumnCount() == 0) {
				m_pcIcons->AddColumn("Name", 240);
				m_pcIcons->AddColumn("Size", 80, graphics::TEXTLAYOUT_ALIGN_RIGHT);
				m_pcIcons->AddColumn("Kind", 100);
			}
			break;
	}
	m_pcIcons->RowHeightsChanged();
}

void IconsLayoutView::layout(){
	os::VLayoutNode* root = new os::VLayoutNode("icons_root");
	root->SetVAlignment(os::ALIGN_TOP);
	// The look's spacing and borders, not hand-made ones
	root->SetSpacing(os::LayoutNode::LOOK_SPACING);

	// The icon view, and buttons for its three views
	os::HLayoutNode* pcViews = new os::HLayoutNode("icon_views", 0.0f);
	pcViews->SetSpacing(os::LayoutNode::LOOK_SPACING);
	pcViews->AddChild(new os::StringView(os::Rect(), "icon_views_title", "Icon view"), 0.0f);
	const char* const apzView[] = { "Icons", "List", "Details" };
	const int aeView[] = { VIEW_ICONS, VIEW_LIST, VIEW_DETAILS };
	for (int i = 0; i < 3; ++i) {
		os::Message* pcMsg = new os::Message(M_ICONS_VIEW);
		pcMsg->AddInt32("type", aeView[i]);
		os::Button* pcButton = new os::Button(os::Rect(), apzView[i], apzView[i], pcMsg);
		pcButton->SetTarget(this);
		pcViews->AddChild(pcButton, 0.0f);
		m_cControls.push_back(pcButton);
	}
	os::Button* pcSort = new os::Button(os::Rect(), "sort", "Sort by name", new os::Message(M_ICONS_SORT));
	pcSort->SetTarget(this);
	pcViews->AddChild(pcSort, 0.0f);
	m_cControls.push_back(pcSort);
	pcViews->AddChild(new os::HLayoutSpacer(""));
	root->AddChild(pcViews);

	const char* const apzIcon[] = { "Documents", "Pictures", "Music", "A rather long name that ends in an ellipsis.txt",
					"Projects", "Downloads", "Notes", "Settings", "Trash" };
	const char* const apzSize[] = { "4 KB", "2.1 MB", "640 KB", "12 KB", "", "8.4 MB", "1 KB", "3 KB", "" };
	const char* const apzKind[] = { "Folder", "Folder", "Folder", "Text", "Folder", "Folder", "Text", "Folder", "Folder" };
	os::Bitmap* pcFolder = icon_bitmap("icon.svg", 32);
	os::Bitmap* pcFile = icon_bitmap("align_left.svg", 32);
	for (int i = 0; i < 9; ++i) {
		os::ItemData s;
		s.cTitle = apzIcon[i];
		s.pcIcon = (i == 3 || i == 6) ? pcFile : pcFolder;
		s.cCells.push_back(apzSize[i]);
		s.cCells.push_back(apzKind[i]);
		m_pcModel->Add(s);
	}
	m_pcIcons = new os::ItemList(os::Rect(0, 0, 399, 179), "icon_view", m_pcModel, os::CF_FOLLOW_ALL);
	m_pcIcons->SetMultiSelect(true);
	m_pcIcons->SetGridStyle(os::ItemList::GRID_ICONS);
	setView(VIEW_ICONS);
	m_pcIcons->SelectFirst();
	os::LayoutNode* pcIconNode = new os::LayoutNode("icon_view_node", 1.0f, NULL, m_pcIcons);
	pcIconNode->ExtendMinSize(os::Point(400, 150));
	root->AddChild(pcIconNode);

	// Group frames, and the colour selector
	os::HLayoutNode* pcBottom = new os::HLayoutNode("icons_bottom", 0.0f);
	pcBottom->SetSpacing(os::LayoutNode::LOOK_SPACING);

	os::FrameView* pcFrame = new os::FrameView(os::Rect(), "frame_options", "Options");
	os::VLayoutNode* pcOptions = new os::VLayoutNode("frame_options_root");
	pcOptions->SetSpacing(os::LayoutNode::LOOK_SPACING);
	const char* const apzOption[] = { "Show hidden files", "Sort folders first", "Remember the view" };
	for (int i = 0; i < 3; ++i) {
		os::CheckBox* pcCheck = new os::CheckBox(os::Rect(), apzOption[i], apzOption[i], new os::Message());
		pcCheck->SetValue(i != 0, false);
		pcOptions->AddChild(pcCheck, 0.0f);
		m_cControls.push_back(pcCheck);
	}
	pcOptions->AddChild(new os::VLayoutSpacer(""));
	pcFrame->SetRoot(pcOptions);
	pcBottom->AddChild(pcFrame, 0.0f);

	os::FrameView* pcColourFrame = new os::FrameView(os::Rect(), "frame_colour", "Colour");
	os::VLayoutNode* pcColourRoot = new os::VLayoutNode("frame_colour_root");
	m_pcColours = new os::ColorSelector(os::Rect(0, 0, 299, 179), "colour_selector", new os::Message(), os::Color32_s(232, 67, 46));
	os::LayoutNode* pcColourNode = new os::LayoutNode("colour_node", 1.0f, NULL, m_pcColours);
	pcColourNode->ExtendMinSize(os::Point(300, 180));
	pcColourRoot->AddChild(pcColourNode);
	pcColourFrame->SetRoot(pcColourRoot);
	pcBottom->AddChild(pcColourFrame);
	m_cControls.push_back(m_pcColours);
	root->AddChild(pcBottom);
	pcBottom->ExtendMinSize(os::Point(0, 240));

	insertNode(root);
}

void IconsLayoutView::HandleMessage(os::Message* pcMessage) {
	switch (pcMessage->GetCode()) {
		case M_ICONS_VIEW: {
			int32 nType = 0;
			if (pcMessage->FindInt32("type", &nType) == 0 && m_pcIcons != NULL)
				setView(nType);
			break;
		}
		case M_ICONS_SORT:
			if (m_pcIcons != NULL) {
				m_pcIcons->SortBy(0, m_bAscending);
				m_bAscending = !m_bAscending;
			}
			break;
		default:
			BaseView::HandleMessage(pcMessage);
			break;
	}
}

void IconsLayoutView::alignmentChanged(os::alignment) {
}

void IconsLayoutView::stateChanged(uint32 nState){
	const bool bEnable = nState != os::DISABLED;
	for (size_t i = 0; i < m_cControls.size(); ++i)
		m_cControls[i]->SetEnable(bEnable);
	if (m_pcIcons != NULL)
		m_pcIcons->SetEnable(bEnable);
}

void IconsLayoutView::styleChanged(struct Style s){
}

void IconsLayoutView::reset(os::alignment alignment, os::state state){
	alignmentChanged(alignment);
	stateChanged(state);
}
