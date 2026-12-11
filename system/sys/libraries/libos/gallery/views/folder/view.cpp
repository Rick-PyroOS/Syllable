#include <stdio.h>
#include "view.h"
#include "../../common.h"

enum { M_FOLDER_UP = 0x464f0001, M_FOLDER_ICONS, M_FOLDER_LIST, M_FOLDER_DETAILS, M_FOLDER_HIDDEN };

FolderLayoutView::FolderLayoutView(const os::Rect& cFrame) : BaseView(cFrame) {
	m_pcFolder = NULL;
	m_pcPath = NULL;
	m_pcUp = m_pcIcons = m_pcList = m_pcDetails = NULL;
	m_pcHidden = NULL;
}

void FolderLayoutView::layout() {
	os::VLayoutNode* root = new os::VLayoutNode("");
	root->SetVAlignment(os::ALIGN_TOP);

	m_pcUp = new os::Button(os::Rect(), "up", "Up", new os::Message(M_FOLDER_UP));
	m_pcIcons = new os::Button(os::Rect(), "icons", "Icons", new os::Message(M_FOLDER_ICONS));
	m_pcList = new os::Button(os::Rect(), "list", "List", new os::Message(M_FOLDER_LIST));
	m_pcDetails = new os::Button(os::Rect(), "details", "Details", new os::Message(M_FOLDER_DETAILS));
	m_pcHidden = new os::CheckBox(os::Rect(), "hidden", "Show hidden files", new os::Message(M_FOLDER_HIDDEN));
	m_pcPath = new os::StringView(os::Rect(), "path", "");

	os::HLayoutNode* pcBar = new os::HLayoutNode("bar", 0.0f);
	pcBar->AddChild(m_pcUp, 0.0f);
	pcBar->AddChild(new os::HLayoutSpacer("", 8.0f, 8.0f));
	pcBar->AddChild(m_pcIcons, 0.0f);
	pcBar->AddChild(m_pcList, 0.0f);
	pcBar->AddChild(m_pcDetails, 0.0f);
	pcBar->AddChild(new os::HLayoutSpacer("", 8.0f, 8.0f));
	pcBar->AddChild(m_pcHidden, 0.0f);
	pcBar->AddChild(new os::HLayoutSpacer("", 8.0f, 8.0f));
	pcBar->AddChild(m_pcPath, 1.0f);
	root->AddChild(pcBar);

	// With the file operations (right-click) and drag and drop
	m_pcFolder = new os::FolderView(os::Rect(), "folder", "/system", os::CF_FOLLOW_ALL);
	m_pcFolder->SetFileOperations(true);
	m_pcFolder->SetAutoLaunch(false);
	m_pcPath->SetString(m_pcFolder->GetPath());
	m_pcFolder->on_path_changed([this](const os::String& cPath) { m_pcPath->SetString(cPath); });
	m_pcFolder->on_file_invoked([this](const os::String& cPath) { m_pcPath->SetString(os::String("open: ") + cPath); });

	os::HLayoutNode* pcRow = new os::HLayoutNode("folder_row");
	pcRow->SetBorders(os::Rect(0, 6, 0, 0));
	os::LayoutNode* pcNode = pcRow->AddChild(m_pcFolder, 1.0f);
	pcNode->ExtendMinSize(os::Point(600, 420));
	root->AddChild(pcRow);

	insertNode(root);
}

void FolderLayoutView::AllAttached() {
	BaseView::AllAttached();
	if (m_pcUp == NULL)
		return;
	m_pcUp->SetTarget(this);
	m_pcIcons->SetTarget(this);
	m_pcList->SetTarget(this);
	m_pcDetails->SetTarget(this);
	m_pcHidden->SetTarget(this);
}

void FolderLayoutView::HandleMessage(os::Message* pcMessage) {
	switch (pcMessage->GetCode()) {
		case M_FOLDER_UP:
			m_pcFolder->GoUp();
			break;
		case M_FOLDER_ICONS:
			m_pcFolder->SetViewMode(os::FolderView::VIEW_ICONS);
			break;
		case M_FOLDER_LIST:
			m_pcFolder->SetViewMode(os::FolderView::VIEW_LIST);
			break;
		case M_FOLDER_DETAILS:
			m_pcFolder->SetViewMode(os::FolderView::VIEW_DETAILS);
			break;
		case M_FOLDER_HIDDEN:
			m_pcFolder->SetShowHidden(m_pcHidden->GetValue().AsBool());
			break;
		default:
			BaseView::HandleMessage(pcMessage);
			break;
	}
}

void FolderLayoutView::alignmentChanged(os::alignment) {
}

void FolderLayoutView::stateChanged(uint32 nState) {
}

void FolderLayoutView::styleChanged(struct Style) {
}

void FolderLayoutView::reset(os::alignment alignment, os::state state) {
	alignmentChanged(alignment);
	stateChanged(state);
}
