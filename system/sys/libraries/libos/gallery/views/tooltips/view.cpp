#include <stdio.h>
#include "view.h"
#include "../../common.h"

#include <gui/stringview.h>
#include <gui/imageview.h>
#include <gui/tooltip.h>
#include <graphics/fillstyle.h>
#include <graphics/colour.h>

using namespace graphics;

namespace
{

/* A tip's custom content: the theme's accent gradient over a caption.  It
   is made each time the tip shows and deleted when it hides, and it runs on
   the tooltip window's thread, like any content */
class SwatchTip : public os::View
{
public:
	SwatchTip() : os::View(os::Rect(0, 0, 219, 47), "swatch_tip", os::CF_FOLLOW_NONE, os::WID_WILL_DRAW | os::WID_TRANSPARENT)
	{
		os::StringView* pcCaption = new os::StringView(os::Rect(0, 20, 219, 47), "swatch_caption", "Any os::View can be a tip");
		AddChild(pcCaption);
	}

	os::Point GetPreferredSize(bool bLargest) const
	{
		return os::Point(220, 48);
	}

	void Paint(const os::Rect& cUpdateRect)
	{
		// Drawn in Paint( const Rect&, graphics::Graphics& )
	}

	void Paint(const os::Rect& cUpdateRect, graphics::Graphics& cGraphics)
	{
		const os::Rect cBar(0, 2, GetBounds().right, 15);
		os::Color32_s sFrom(232, 67, 46), sTo(249, 168, 37);
		os::get_default_gradient("accent", &sFrom, &sTo);
		FillStyleLinear cFill(os::Point(cBar.left, 0), os::Point(cBar.right + 1, 0));
		cFill.AddColourStop(0.0, Colour(sFrom.red / 255.0, sFrom.green / 255.0, sFrom.blue / 255.0));
		cFill.AddColourStop(1.0, Colour(sTo.red / 255.0, sTo.green / 255.0, sTo.blue / 255.0));
		cGraphics.SetFillStyle(cFill);
		cGraphics.FillRectangle(cBar);
	}
};

/* The image tip's picture, loaded once (an ImageView does not own its image) */
os::Image* tip_image()
{
	static os::Image* s_pcImage = NULL;
	if (s_pcImage == NULL)
		s_pcImage = GetImageFromResource("icon.svg", os::Point(48, 48));
	return s_pcImage;
}

const char* const g_apzSide[] = { "At pointer", "Above", "Below", "Left", "Right" };
const os::tooltip_placement g_aeSide[] = { os::TIP_AT_POINTER, os::TIP_ABOVE, os::TIP_BELOW, os::TIP_LEFT, os::TIP_RIGHT };

}

ToolTipsLayoutView::ToolTipsLayoutView(const os::Rect& cFrame) : BaseView(cFrame){
}

os::HLayoutNode* ToolTipsLayoutView::_AddRow(os::VLayoutNode* pcRoot, const char* pzName, const char* pzTitle) {
	os::HLayoutNode* pcRow = new os::HLayoutNode(pzName, 0.0f);
	pcRow->SetBorders(os::Rect(0, 6, 0, 6));

	os::StringView* pcTitle = new os::StringView(os::Rect(), os::String(pzName) + "_title", pzTitle);
	pcTitle->SetMinPreferredSize(14, 1);
	pcRow->AddChild(pcTitle, 0.0f);
	pcRoot->AddChild(pcRow);
	return pcRow;
}

os::Button* ToolTipsLayoutView::_AddButton(os::HLayoutNode* pcRow, const char* pzName, const char* pzLabel) {
	os::Button* pcButton = new os::Button(os::Rect(), pzName, pzLabel, new os::Message());
	pcRow->AddChild(pcButton, 0.0f);
	pcRow->AddChild(new os::HLayoutSpacer("", 8.0f, 8.0f));
	m_cButtons.push_back(pcButton);
	return pcButton;
}

void ToolTipsLayoutView::layout(){
	os::VLayoutNode* root = new os::VLayoutNode("tooltips_root");
	root->SetVAlignment(os::ALIGN_TOP);

	// A plain and an arrow tip at each placement
	const os::tooltip_style aeStyle[] = { os::TIP_STYLE_PLAIN, os::TIP_STYLE_ARROW };
	const char* const apzStyle[] = { "Plain", "Arrow" };
	for (int nStyle = 0; nStyle < 2; ++nStyle) {
		os::HLayoutNode* pcRow = _AddRow(root, nStyle == 0 ? "plain" : "arrow", apzStyle[nStyle]);
		for (int i = 0; i < 5; ++i) {
			os::String cName = os::String(apzStyle[nStyle]) + "_" + g_apzSide[i];
			os::Button* pcButton = _AddButton(pcRow, cName.c_str(), g_apzSide[i]);
			pcButton->SetToolTip(os::String(apzStyle[nStyle]) + " tip, " + g_apzSide[i], g_aeSide[i]);
			pcButton->SetToolTipStyle(aeStyle[nStyle]);
		}
		pcRow->AddChild(new os::HLayoutSpacer(""));
	}

	// Content: wrapped text, an image and a custom view
	os::HLayoutNode* pcContent = _AddRow(root, "content", "Content");
	os::Button* pcText = _AddButton(pcContent, "tip_text", "Long text");
	pcText->SetToolTip("A text tip wraps at the tip's widest, so a long sentence like this one "
					   "becomes a short paragraph instead of a strip across the screen.", os::TIP_BELOW);
	pcText->SetToolTipStyle(os::TIP_STYLE_ARROW);

	os::Button* pcImage = _AddButton(pcContent, "tip_image", "Image");
	pcImage->SetToolTip([]() -> os::View* {
		os::Image* pcPicture = tip_image();
		os::Point cSize = pcPicture != NULL ? pcPicture->GetSize() : os::Point(48, 48);
		return new os::ImageView(os::Rect(0, 0, cSize.x - 1, cSize.y - 1), "tip_picture", pcPicture,
								 os::ImageView::DEFAULT, os::CF_FOLLOW_NONE, os::WID_WILL_DRAW | os::WID_TRANSPARENT);
	}, os::TIP_RIGHT);
	pcImage->SetToolTipStyle(os::TIP_STYLE_ARROW);

	os::Button* pcCustom = _AddButton(pcContent, "tip_custom", "Custom view");
	pcCustom->SetToolTip([]() -> os::View* { return new SwatchTip(); }, os::TIP_ABOVE);
	pcCustom->SetToolTipStyle(os::TIP_STYLE_PLAIN);
	pcContent->AddChild(new os::HLayoutSpacer(""));

	// At the page's edges: a tip asked for off the window's side flips when the
	// window is at the screen's edge, and is kept on the screen
	os::HLayoutNode* pcEdges = _AddRow(root, "edges", "Edges");
	os::Button* pcLeft = _AddButton(pcEdges, "edge_left", "Left edge, tip left");
	pcLeft->SetToolTip("Asked for the left side", os::TIP_LEFT);
	pcLeft->SetToolTipStyle(os::TIP_STYLE_ARROW);
	pcEdges->AddChild(new os::HLayoutSpacer(""));
	os::Button* pcRight = _AddButton(pcEdges, "edge_right", "Right edge, tip right");
	pcRight->SetToolTip("Asked for the right side", os::TIP_RIGHT);
	pcRight->SetToolTipStyle(os::TIP_STYLE_ARROW);

	root->AddChild(new os::VLayoutSpacer(""));

	os::HLayoutNode* pcBottom = _AddRow(root, "bottom", "Bottom");
	os::Button* pcBelow = _AddButton(pcBottom, "edge_bottom", "Tip below");
	pcBelow->SetToolTip("Asked for below; flips above at the screen's bottom", os::TIP_BELOW);
	pcBelow->SetToolTipStyle(os::TIP_STYLE_ARROW);
	pcBottom->AddChild(new os::HLayoutSpacer(""));
	os::Button* pcPointer = _AddButton(pcBottom, "edge_pointer", "At pointer");
	pcPointer->SetToolTip("Follows the pointer and stays on the screen");

	insertNode(root);
}

void ToolTipsLayoutView::alignmentChanged(os::alignment) {
}

void ToolTipsLayoutView::stateChanged(uint32 nState){
	for (size_t i = 0; i < m_cButtons.size(); ++i)
		m_cButtons[i]->SetEnable(nState != os::DISABLED);
}

void ToolTipsLayoutView::styleChanged(struct Style s){
}

void ToolTipsLayoutView::reset(os::alignment alignment, os::state state){
	alignmentChanged(alignment);
	stateChanged(state);
}
