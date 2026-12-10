#include <stdio.h>
#include "view.h"

#include <graphics/graphics.h>
#include <graphics/controllook.h>
#include <graphics/fillstyle.h>
#include <graphics/colour.h>

using namespace graphics;

namespace {

/* A pane with its name in the middle, tinted so the views show apart */
class PaneView : public os::View {
public:
	PaneView(const char* pzName, double vTint)
		: os::View(os::Rect(0, 0, 10, 10), pzName, os::CF_FOLLOW_ALL, os::WID_WILL_DRAW | os::WID_FULL_UPDATE_ON_RESIZE),
		  m_cLabel(pzName), m_vTint(vTint) {}
	os::Point GetPreferredSize(bool bLargest) const {
		return bLargest ? os::Point(os::COORD_MAX, os::COORD_MAX) : os::Point(40.0f, 30.0f);
	}
	void Paint(const os::Rect& cUpdateRect) {
		// Drawn in Paint( const Rect&, graphics::Graphics& )
	}
	void Paint(const os::Rect& cUpdateRect, graphics::Graphics& cGraphics) {
		Colour cNormal(Colour::COL_TEXT_BACKGROUND);
		Colour cAccent(Colour::COL_SELECTION);
		Colour cFill(cNormal.m_nRed + (cAccent.m_nRed - cNormal.m_nRed) * m_vTint,
			     cNormal.m_nGreen + (cAccent.m_nGreen - cNormal.m_nGreen) * m_vTint,
			     cNormal.m_nBlue + (cAccent.m_nBlue - cNormal.m_nBlue) * m_vTint);
		FillStyleSolid cStyle(cFill);
		cGraphics.SetFillStyle(cStyle);
		cGraphics.FillRectangle(GetBounds());
		ControlLook::Get()->DrawLabel(cGraphics, this, GetBounds(), m_cLabel, 0);
	}
private:
	os::String m_cLabel;
	double m_vTint;
};

}

SplittersLayoutView::SplittersLayoutView(const os::Rect& cFrame) : BaseView(cFrame), m_pcStatus(NULL) {
}

os::StringView* SplittersLayoutView::_Title(const char* pzName, const char* pzText) {
	os::StringView* pcTitle = new os::StringView(os::Rect(), pzName, pzText);
	return pcTitle;
}

/* Each user's move shows in the status line */
void SplittersLayoutView::_Watch(os::Splitter* pcSplitter, const char* pzName) {
	os::String cName(pzName);
	pcSplitter->on_moved([this, pcSplitter, cName](float vRatio) {
		char z[120];
		if (pcSplitter->GetCollapsed() != 0)
			sprintf(z, "%s: view %d collapsed", cName.c_str(), pcSplitter->GetCollapsed());
		else
			sprintf(z, "%s: ratio %.2f, first view %.0f px", cName.c_str(), vRatio, pcSplitter->GetSplitPosition());
		m_pcStatus->SetString(z);
	});
}

void SplittersLayoutView::layout(){
	os::VLayoutNode* root = new os::VLayoutNode("splitters_root");

	// Side by side: a sidebar at least 80 wide, the content at least 120;
	// a double-click collapses the sidebar
	root->AddChild(_Title("side_title", "Side by side: the sidebar collapses on a double-click"), 0.0f);
	os::Splitter* pcSide = new os::Splitter(os::Rect(0, 0, 400, 100), "side", new PaneView("Sidebar", 0.15), new PaneView("Content", 0.04), os::HORIZONTAL);
	pcSide->SetSplitLimits(80, 120);
	pcSide->SetSplitRatio(0.25f);
	_Watch(pcSide, "Side by side");
	root->AddChild(pcSide, 1.0f);
	root->AddChild(new os::VLayoutSpacer("", 8.0f, 8.0f));

	// Stacked: the bottom view collapses
	root->AddChild(_Title("stacked_title", "Stacked: the bottom view collapses on a double-click"), 0.0f);
	os::Splitter* pcStacked = new os::Splitter(os::Rect(0, 0, 400, 100), "stacked", new PaneView("Editor", 0.04), new PaneView("Console", 0.15), os::VERTICAL);
	pcStacked->SetCollapsible(2);
	pcStacked->SetSplitRatio(0.65f);
	_Watch(pcStacked, "Stacked");
	root->AddChild(pcStacked, 1.0f);
	root->AddChild(new os::VLayoutSpacer("", 8.0f, 8.0f));

	// One in another: folders, then messages above a preview
	root->AddChild(_Title("nested_title", "Nested: click a bar, then the arrow keys (Ctrl for 1 px), Home, End, Return"), 0.0f);
	os::Splitter* pcInner = new os::Splitter(os::Rect(0, 0, 200, 100), "inner", new PaneView("Messages", 0.08), new PaneView("Preview", 0.02), os::VERTICAL);
	pcInner->SetCollapsible(2);
	os::Splitter* pcOuter = new os::Splitter(os::Rect(0, 0, 400, 100), "outer", new PaneView("Folders", 0.15), pcInner, os::HORIZONTAL);
	pcOuter->SetSplitRatio(0.2f);
	_Watch(pcOuter, "Nested, outer");
	_Watch(pcInner, "Nested, inner");
	root->AddChild(pcOuter, 1.5f);
	root->AddChild(new os::VLayoutSpacer("", 8.0f, 8.0f));

	m_pcStatus = new os::StringView(os::Rect(), "status", "Drag a bar");
	root->AddChild(m_pcStatus, 0.0f);

	insertNode(root);
}

void SplittersLayoutView::alignmentChanged(os::alignment) {
}

void SplittersLayoutView::stateChanged(uint32 nState){
}

void SplittersLayoutView::styleChanged(struct Style s){
}

void SplittersLayoutView::reset(os::alignment alignment,os::state state){
	alignmentChanged(alignment);
	stateChanged(state);
}
