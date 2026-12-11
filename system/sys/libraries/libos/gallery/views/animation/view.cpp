#include <stdio.h>
#include "view.h"

#include <graphics/graphics.h>
#include <graphics/controllook.h>
#include <graphics/fillstyle.h>
#include <graphics/colour.h>
#include <util/appserverconfig.h>

using namespace graphics;

/* The cards move about on it: a plain view, no layout, so a card stays
   where an animation puts it */
class AnimationStage : public os::View {
public:
	AnimationStage()
		: os::View(os::Rect(0, 0, 10, 10), "stage", os::CF_FOLLOW_ALL, os::WID_WILL_DRAW | os::WID_FULL_UPDATE_ON_RESIZE) {}
	os::Point GetPreferredSize(bool bLargest) const {
		return bLargest ? os::Point(os::COORD_MAX, 240.0f) : os::Point(560.0f, 240.0f);
	}
	void Paint(const os::Rect&) {
	}
	void Paint(const os::Rect&, graphics::Graphics& cGraphics) {
		Colour cBack(Colour::COL_TEXT_BACKGROUND);
		FillStyleSolid cFill(cBack);
		cGraphics.SetFillStyle(cFill);
		cGraphics.FillRectangle(GetBounds());
		Colour cLine(Colour::COL_SHADOW);
		PenStyle cPen(cLine, 1.0);
		cGraphics.SetPen(cPen);
		os::Rect r = GetBounds();
		cGraphics.DrawRectangle(os::Rect(r.left + 0.5f, r.top + 0.5f, r.right - 0.5f, r.bottom - 0.5f));
	}
};

/* A card that can fade (os::Fadable): drawn, then the stage's colour over
   it as it fades; its background is its colour, for highlight() */
class AnimationCard : public os::View, public os::Fadable {
public:
	AnimationCard(const os::Rect& cFrame, const char* pzLabel, double vTint)
		: os::View(cFrame, pzLabel, os::CF_FOLLOW_NONE, os::WID_WILL_DRAW | os::WID_FULL_UPDATE_ON_RESIZE),
		  m_cLabel(pzLabel), m_vOpacity(1.0f) {
		Colour cNormal(Colour::COL_TEXT_BACKGROUND);
		Colour cAccent(Colour::COL_SELECTION);
		SetBgColor(int(255 * (cNormal.m_nRed + (cAccent.m_nRed - cNormal.m_nRed) * vTint)),
			   int(255 * (cNormal.m_nGreen + (cAccent.m_nGreen - cNormal.m_nGreen) * vTint)),
			   int(255 * (cNormal.m_nBlue + (cAccent.m_nBlue - cNormal.m_nBlue) * vTint)));
	}
	void SetOpacity(float v) {
		if (v == m_vOpacity)
			return;
		m_vOpacity = v;
		Invalidate();
	}
	float GetOpacity() const {
		return m_vOpacity;
	}
	os::Point GetPreferredSize(bool) const {
		return os::Point(160.0f, 90.0f);
	}
	void Paint(const os::Rect&) {
	}
	void Paint(const os::Rect&, graphics::Graphics& cGraphics) {
		const os::Rect r = GetBounds();
		Colour cBack(Colour::COL_TEXT_BACKGROUND);
		FillStyleSolid cStage(cBack);
		cGraphics.SetFillStyle(cStage);
		cGraphics.FillRectangle(r);
		cGraphics.SetOperator(OPERATOR_OVER);
		const os::Color32_s s = GetBgColor();
		Colour cCard(s.red / 255.0, s.green / 255.0, s.blue / 255.0);
		FillStyleSolid cFill(cCard);
		cGraphics.SetFillStyle(cFill);
		cGraphics.FillRoundRectangle(os::Rect(r.left + 1, r.top + 1, r.right - 1, r.bottom - 1), 8);
		const double vLum = 0.3 * cCard.m_nRed + 0.59 * cCard.m_nGreen + 0.11 * cCard.m_nBlue;
		ControlLook::Get()->DrawLabel(cGraphics, this, r, m_cLabel, vLum < 0.55 ? ControlLook::STATE_ON_ACCENT : 0);
		if (m_vOpacity < 1.0f) {
			// Fading: the stage shows through
			Colour cOver(cBack.m_nRed, cBack.m_nGreen, cBack.m_nBlue, 1.0 - m_vOpacity);
			FillStyleSolid cVeil(cOver);
			cGraphics.SetFillStyle(cVeil);
			cGraphics.FillRectangle(r);
		}
	}
private:
	os::String m_cLabel;
	float m_vOpacity;
};

namespace {
	const os::Rect CARD_HOME(30, 40, 189, 129);
	const float ROW_TOP = 170.0f;
}

AnimationLayoutView::AnimationLayoutView(const os::Rect& cFrame)
	: BaseView(cFrame), m_pcStage(NULL), m_pcCard(NULL), m_pcOther(NULL), m_pcCount(NULL), m_pcStatus(NULL), m_pcMotion(NULL) {
}

os::Button* AnimationLayoutView::_Button(const char* pzLabel, std::function<void()> fnClick) {
	os::Button* pcButton = new os::Button(os::Rect(), pzLabel, pzLabel, NULL);
	os::String cLabel(pzLabel);
	pcButton->on_click([this, fnClick, cLabel]() {
		fnClick();
		m_pcStatus->SetString(os::String("os::animate: ") + cLabel);
	});
	return pcButton;
}

/* Every card back where it started, still */
void AnimationLayoutView::_Home() {
	m_pcCard->SetFrame(CARD_HOME);
	m_pcCard->SetOpacity(1.0f);
	m_pcCard->Show(true);
	m_pcOther->SetFrame(CARD_HOME + os::Point(220, 0));
	m_pcOther->SetOpacity(1.0f);
	m_pcOther->Show(true);
	for (size_t i = 0; i < m_cRow.size(); i++) {
		m_cRow[i]->SetFrame(os::Rect(250 + i * 56, ROW_TOP, 250 + i * 56 + 47, ROW_TOP + 39));
		m_cRow[i]->SetOpacity(1.0f);
		m_cRow[i]->Show(true);
	}
}

void AnimationLayoutView::layout() {
	os::VLayoutNode* root = new os::VLayoutNode("animation_root");

	// The motion setting: all applications (the appserver keeps it), and
	// this one at once
	os::HLayoutNode* pcTop = new os::HLayoutNode("motion_row");
	pcTop->AddChild(new os::StringView(os::Rect(), "motion_label", "Motion:"), 0.0f);
	pcTop->AddChild(new os::HLayoutSpacer("", 6.0f, 6.0f));
	m_pcMotion = new os::DropdownMenu(os::Rect(), "motion");
	m_pcMotion->SetReadOnly(true);
	m_pcMotion->AppendItem("Full");
	m_pcMotion->AppendItem("Reduced: short fades only");
	m_pcMotion->AppendItem("Off: no animation");
	m_pcMotion->SetMinPreferredSize(22);
	m_pcMotion->SetSelection(int(os::get_motion()), false);
	m_pcMotion->on_selection_changed([this](int nSelection, bool bFinal) {
		if (!bFinal || nSelection < 0)
			return;
		os::set_motion(os::motion(nSelection));
		try {
			// Kept by the appserver: from then on this application follows
			// the setting there, as every other one does
			os::AppserverConfig cConfig;
			cConfig.SetMotion(nSelection);
			if (cConfig.Commit() == 0)
				os::set_motion_from_settings();
		} catch (...) {
		}
		m_pcStatus->SetString(nSelection == 0 ? "Everything moves" : nSelection == 1 ? "Only fades, short ones; the rest jumps" : "Nothing moves: every animation is its end at once");
	});
	pcTop->AddChild(m_pcMotion, 0.0f);
	pcTop->AddChild(new os::HLayoutSpacer(""));
	pcTop->SetWeight(0.0f);
	root->AddChild(pcTop);
	root->AddChild(new os::VLayoutSpacer("", 6.0f, 6.0f));

	// The stage and its cards
	m_pcStage = new AnimationStage();
	m_pcCard = new AnimationCard(CARD_HOME, "os::animate", 0.85);
	m_pcOther = new AnimationCard(CARD_HOME + os::Point(220, 0), "Other", 0.25);
	m_pcStage->AddChild(m_pcCard);
	m_pcStage->AddChild(m_pcOther);
	for (int i = 0; i < 5; i++) {
		char z[8];
		sprintf(z, "%d", i + 1);
		AnimationCard* pcSmall = new AnimationCard(os::Rect(250 + i * 56, ROW_TOP, 250 + i * 56 + 47, ROW_TOP + 39), z, 0.3 + 0.12 * i);
		m_pcStage->AddChild(pcSmall);
		m_cRow.push_back(pcSmall);
	}
	m_pcCount = new os::StringView(os::Rect(420, 70, 539, 89), "count", "0");
	m_pcStage->AddChild(m_pcCount);
	root->AddChild(m_pcStage, 1.0f);
	root->AddChild(new os::VLayoutSpacer("", 8.0f, 8.0f));

	// One button per preset, in rows
	AnimationCard* c = m_pcCard;
	std::vector<std::vector<os::Button*> > cRows(4);
	cRows[0].push_back(_Button("Fade in", [c]() { os::animate(c).fade_in(); }));
	cRows[0].push_back(_Button("Fade out", [c]() { os::animate(c).fade_out(); }));
	cRows[0].push_back(_Button("Fade to 50%", [c]() { os::animate(c).fade_to(0.5f); }));
	cRows[0].push_back(_Button("Crossfade", [this]() {
		AnimationCard* pcShown = m_pcCard->IsVisible() ? m_pcCard : m_pcOther;
		AnimationCard* pcHidden = pcShown == m_pcCard ? m_pcOther : m_pcCard;
		pcHidden->SetFrame(pcShown->GetFrame());
		os::crossfade(pcShown, pcHidden);
	}));
	cRows[0].push_back(_Button("Highlight", [c]() { os::animate(c).highlight(Colour(1.0, 0.8, 0.2)); }));
	cRows[1].push_back(_Button("Slide in", [c]() { os::animate(c).slide_in(os::from::top, 40).fade_in(); }));
	cRows[1].push_back(_Button("Slide out", [c]() { os::animate(c).slide_out(os::to::right, 60).fade_out(); }));
	cRows[1].push_back(_Button("Move to", [c]() {
		const bool bHome = c->GetFrame().left == CARD_HOME.left;
		os::animate(c).move_to(bHome ? os::Point(CARD_HOME.left + 60, CARD_HOME.top + 20) : CARD_HOME.LeftTop());
	}));
	cRows[1].push_back(_Button("Resize to", [c]() {
		const bool bHome = c->GetFrame().Width() == CARD_HOME.Width();
		os::animate(c).resize_to(bHome ? os::Rect(CARD_HOME.left, CARD_HOME.top - 20, CARD_HOME.right + 60, CARD_HOME.bottom + 10) : CARD_HOME);
	}));
	cRows[1].push_back(_Button("Collapse", [c]() { os::animate(c).collapse(); }));
	cRows[1].push_back(_Button("Expand", [c]() { os::animate(c).expand(); }));
	cRows[2].push_back(_Button("Pulse", [c]() { os::animate(c).pulse(); }));
	cRows[2].push_back(_Button("Shake", [c]() { os::animate(c).shake(); }));
	cRows[2].push_back(_Button("Bounce", [c]() { os::animate(c).bounce(); }));
	cRows[2].push_back(_Button("Pop", [c]() { os::animate(c).pop(); }));
	cRows[2].push_back(_Button("Count to", [this]() {
		static double s_vTarget = 0.0;
		s_vTarget = s_vTarget < 500.0 ? 1024.0 : 0.0;
		os::StringView* pcLabel = m_pcCount;
		os::animate(m_pcCount).count_to(s_vTarget, [pcLabel](double v) {
			char z[32];
			sprintf(z, "%.0f", v);
			pcLabel->SetString(z);
		});
	}));
	cRows[3].push_back(_Button("Stagger", [this]() {
		std::vector<os::View*> cViews(m_cRow.begin(), m_cRow.end());
		os::stagger(cViews, 60, [](os::Animation& a) { a.slide_in(os::from::bottom, 30).fade_in(); });
	}));
	cRows[3].push_back(_Button("Sequence", [c]() {
		os::sequence({ os::animate(c).move_by(os::Point(80, 0)), os::animate(c).bounce(), os::animate(c).move_to(CARD_HOME.LeftTop()) });
	}));
	cRows[3].push_back(_Button("Yoyo x3", [c]() {
		os::animate(c).move_by(os::Point(120, 0)).over(400).ease(os::ease::in_out_cubic).repeat(4).yoyo();
	}));
	cRows[3].push_back(_Button("Elastic", [c]() {
		const bool bHome = c->GetFrame().left == CARD_HOME.left;
		os::animate(c).move_to(bHome ? os::Point(CARD_HOME.left + 120, CARD_HOME.top) : CARD_HOME.LeftTop()).over(900).ease(os::ease::out_elastic);
	}));
	cRows[3].push_back(_Button("Reset", [this]() { _Home(); }));

	for (size_t i = 0; i < cRows.size(); i++) {
		char z[16];
		sprintf(z, "row_%d", int(i));
		os::HLayoutNode* pcRow = new os::HLayoutNode(z);
		for (size_t j = 0; j < cRows[i].size(); j++) {
			pcRow->AddChild(cRows[i][j], 0.0f);
			pcRow->AddChild(new os::HLayoutSpacer("", 6.0f, 6.0f));
		}
		pcRow->AddChild(new os::HLayoutSpacer(""));
		pcRow->SetWeight(0.0f);
		root->AddChild(pcRow);
		root->AddChild(new os::VLayoutSpacer("", 4.0f, 4.0f));
	}

	m_pcStatus = new os::StringView(os::Rect(), "status", "Click a preset: each takes its length and curve from the control look");
	root->AddChild(m_pcStatus, 0.0f);

	insertNode(root);
}

void AnimationLayoutView::alignmentChanged(os::alignment) {
}

void AnimationLayoutView::stateChanged(uint32 nState) {
}

void AnimationLayoutView::styleChanged(struct Style s) {
}

void AnimationLayoutView::reset(os::alignment alignment, os::state state) {
	alignmentChanged(alignment);
	stateChanged(state);
}
