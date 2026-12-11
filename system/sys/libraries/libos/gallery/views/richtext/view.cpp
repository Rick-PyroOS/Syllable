#include <stdio.h>
#include <pango/pango.h>
#include "view.h"

using graphics::TextStyle;
using graphics::ParagraphStyle;

enum {
	M_RT_G_BOLD = 0x52470001, M_RT_G_ITALIC, M_RT_G_UNDERLINE, M_RT_G_STRIKE, M_RT_G_CODE,
	M_RT_G_RED, M_RT_G_HIGHLIGHT, M_RT_G_CLEAR,
	M_RT_G_BODY, M_RT_G_H1, M_RT_G_H2, M_RT_G_H3, M_RT_G_BULLETS, M_RT_G_NUMBERS, M_RT_G_QUOTE,
	M_RT_G_INDENT, M_RT_G_OUTDENT, M_RT_G_LEFT, M_RT_G_CENTRE, M_RT_G_RIGHT
};

static const char* g_pzSample =
	"# Rich text\n\n"
	"A **RichTextControl** keeps *formatting* beside the text: **bold**, *italic*, <u>underline</u>, "
	"~~strikethrough~~, `inline code` and [links](https://pyro.example/docs).\n\n"
	"## Paragraphs\n\n"
	"- Bulleted lists\n"
	"  - nest with Tab\n"
	"- and Shift+Tab\n"
	"1. Numbered lists\n"
	"2. count themselves\n\n"
	"> A quote, with a bar on the left.\n\n"
	"Type **# ** or **- ** or **1. ** at the start of a line for a heading or a list. "
	"Ctrl+B, Ctrl+I and Ctrl+U format the selection, or what you type next.";

RichTextLayoutView::RichTextLayoutView(const os::Rect& cFrame) : BaseView(cFrame) {
	m_pcEditor = NULL;
	m_pcMarkdown = NULL;
	m_pcStatus = NULL;
}

void RichTextLayoutView::layout() {
	os::VLayoutNode* root = new os::VLayoutNode("");
	root->SetVAlignment(os::ALIGN_TOP);

	struct { const char* pzLabel; int nCode; bool bGap; } asButtons[] = {
		{ "B", M_RT_G_BOLD, false }, { "I", M_RT_G_ITALIC, false }, { "U", M_RT_G_UNDERLINE, false },
		{ "S", M_RT_G_STRIKE, false }, { "Code", M_RT_G_CODE, false }, { "Red", M_RT_G_RED, false },
		{ "Highlight", M_RT_G_HIGHLIGHT, false }, { "Clear", M_RT_G_CLEAR, true },
		{ "Body", M_RT_G_BODY, false }, { "H1", M_RT_G_H1, false }, { "H2", M_RT_G_H2, false }, { "H3", M_RT_G_H3, true },
		{ "Bullets", M_RT_G_BULLETS, false }, { "Numbers", M_RT_G_NUMBERS, false }, { "Quote", M_RT_G_QUOTE, false },
		{ "Indent", M_RT_G_INDENT, false }, { "Outdent", M_RT_G_OUTDENT, true },
		{ "Left", M_RT_G_LEFT, false }, { "Centre", M_RT_G_CENTRE, false }, { "Right", M_RT_G_RIGHT, false },
	};
	// Two rows: in one, the window's default width squeezed the buttons
	// over each other.  The second row starts at "Bullets".
	os::HLayoutNode* pcBar = new os::HLayoutNode("bar", 0.0f);
	for (size_t i = 0; i < sizeof(asButtons) / sizeof(asButtons[0]); ++i) {
		if (asButtons[i].nCode == M_RT_G_BULLETS) {
			pcBar->AddChild(new os::HLayoutSpacer(""));
			root->AddChild(pcBar);
			pcBar = new os::HLayoutNode("bar2", 0.0f);
			pcBar->SetBorders(os::Rect(0, 2, 0, 0));
		}
		os::Button* pcButton = new os::Button(os::Rect(), asButtons[i].pzLabel, asButtons[i].pzLabel, new os::Message(asButtons[i].nCode));
		m_cButtons.push_back(pcButton);
		pcBar->AddChild(pcButton, 0.0f);
		if (asButtons[i].bGap && asButtons[i].nCode != M_RT_G_H3)
			pcBar->AddChild(new os::HLayoutSpacer("", 8.0f, 8.0f));
	}
	pcBar->AddChild(new os::HLayoutSpacer(""));
	root->AddChild(pcBar);

	m_pcEditor = new os::RichTextControl(os::Rect(), "editor");
	m_pcEditor->SetMarkdown(g_pzSample);
	os::LayoutNode* pcEditorNode = root->AddChild(m_pcEditor, 2.0f);
	pcEditorNode->ExtendMinSize(os::Point(560, 260));
	pcEditorNode->SetBorders(os::Rect(0, 6, 0, 4));

	m_pcStatus = new os::StringView(os::Rect(), "status", "");
	os::LayoutNode* pcStatusNode = root->AddChild(m_pcStatus, 0.0f);
	pcStatusNode->LimitMaxSize(os::Point(os::COORD_MAX, m_pcStatus->GetPreferredSize(false).y));

	os::StringView* pcLabel = new os::StringView(os::Rect(), "md_label", "As Markdown (GetMarkdown()):");
	os::LayoutNode* pcLabelNode = root->AddChild(pcLabel, 0.0f);
	pcLabelNode->LimitMaxSize(os::Point(os::COORD_MAX, pcLabel->GetPreferredSize(false).y));
	m_pcMarkdown = new os::TextArea(os::Rect(), "markdown", m_pcEditor->GetMarkdown());
	m_pcMarkdown->SetReadOnly(true);
	m_pcMarkdown->SetFontDescription("Mono 9");
	os::LayoutNode* pcMdNode = root->AddChild(m_pcMarkdown, 1.0f);
	pcMdNode->ExtendMinSize(os::Point(560, 120));
	pcMdNode->SetBorders(os::Rect(0, 2, 0, 0));

	os::TextArea* pcMarkdown = m_pcMarkdown;
	os::RichTextControl* pcEditor = m_pcEditor;
	m_pcEditor->on_changed([pcMarkdown, pcEditor](const os::String&) {
		pcMarkdown->SetText(pcEditor->GetMarkdown());
	});
	m_pcEditor->on_style_changed([this]() { showStyle(); });
	showStyle();

	insertNode(root);
}

void RichTextLayoutView::showStyle() {
	TextStyle s = m_pcEditor->GetCurrentStyle();
	ParagraphStyle p = m_pcEditor->GetCurrentParagraphStyle();
	std::string c = "At the caret:";
	if (s.Has(TextStyle::BOLD)) c += " bold";
	if (s.Has(TextStyle::ITALIC)) c += " italic";
	if (s.Has(TextStyle::UNDERLINE)) c += " underline";
	if (s.Has(TextStyle::STRIKETHROUGH)) c += " strikethrough";
	if (s.Has(TextStyle::MONOSPACE)) c += " code";
	if (s.bForeground) c += " coloured";
	if (s.bBackground) c += " highlighted";
	if (!s.cLink.empty()) c += " link(" + s.cLink + ")";
	if (s.nFlags == 0 && !s.bForeground && !s.bBackground && s.cLink.empty()) c += " plain";
	char z[96];
	snprintf(z, sizeof(z), "; paragraph: %s%s%s, indent %d",
		 p.nHeading ? "heading" : "body",
		 p.nList == ParagraphStyle::LIST_BULLET ? ", bullet" : p.nList == ParagraphStyle::LIST_NUMBER ? ", numbered" : "",
		 p.bQuote ? ", quote" : "", p.nIndent);
	if (p.nHeading) {
		char zh[16];
		snprintf(zh, sizeof(zh), " %d", p.nHeading);
		std::string t = z;
		t.insert(t.find("heading") + 7, zh);
		c += t;
	} else
		c += z;
	m_pcStatus->SetString(c.c_str());
}

void RichTextLayoutView::AllAttached() {
	BaseView::AllAttached();
	for (size_t i = 0; i < m_cButtons.size(); ++i)
		m_cButtons[i]->SetTarget(this);
}

void RichTextLayoutView::HandleMessage(os::Message* pcMessage) {
	if (m_pcEditor == NULL) {
		BaseView::HandleMessage(pcMessage);
		return;
	}
	switch (pcMessage->GetCode()) {
		case M_RT_G_BOLD: m_pcEditor->ToggleBold(); break;
		case M_RT_G_ITALIC: m_pcEditor->ToggleItalic(); break;
		case M_RT_G_UNDERLINE: m_pcEditor->ToggleUnderline(); break;
		case M_RT_G_STRIKE: m_pcEditor->ToggleStrikethrough(); break;
		case M_RT_G_CODE: m_pcEditor->ToggleCode(); break;
		case M_RT_G_RED: {
			graphics::Colour c(graphics::Colour::COL_TEXT);
			c.m_nRed = 0.8; c.m_nGreen = 0.1; c.m_nBlue = 0.1; c.m_nAlpha = 1.0;
			m_pcEditor->SetTextColour(c);
			break;
		}
		case M_RT_G_HIGHLIGHT: {
			graphics::Colour c(graphics::Colour::COL_TEXT);
			c.m_nRed = 1.0; c.m_nGreen = 0.92; c.m_nBlue = 0.3; c.m_nAlpha = 1.0;
			m_pcEditor->SetHighlight(c);
			break;
		}
		case M_RT_G_CLEAR: m_pcEditor->ClearFormatting(); break;
		case M_RT_G_BODY: m_pcEditor->SetHeading(0); m_pcEditor->SetList(ParagraphStyle::LIST_NONE); m_pcEditor->SetQuote(false); break;
		case M_RT_G_H1: m_pcEditor->SetHeading(1); break;
		case M_RT_G_H2: m_pcEditor->SetHeading(2); break;
		case M_RT_G_H3: m_pcEditor->SetHeading(3); break;
		case M_RT_G_BULLETS: m_pcEditor->ToggleList(ParagraphStyle::LIST_BULLET); break;
		case M_RT_G_NUMBERS: m_pcEditor->ToggleList(ParagraphStyle::LIST_NUMBER); break;
		case M_RT_G_QUOTE: m_pcEditor->SetQuote(!m_pcEditor->GetCurrentParagraphStyle().bQuote); break;
		case M_RT_G_INDENT: m_pcEditor->Indent(); break;
		case M_RT_G_OUTDENT: m_pcEditor->Outdent(); break;
		case M_RT_G_LEFT: m_pcEditor->SetParagraphAlignment(PANGO_ALIGN_LEFT); break;
		case M_RT_G_CENTRE: m_pcEditor->SetParagraphAlignment(PANGO_ALIGN_CENTER); break;
		case M_RT_G_RIGHT: m_pcEditor->SetParagraphAlignment(PANGO_ALIGN_RIGHT); break;
		default:
			BaseView::HandleMessage(pcMessage);
			return;
	}
	m_pcEditor->MakeFocus(true);
}

void RichTextLayoutView::alignmentChanged(os::alignment) {
}

void RichTextLayoutView::stateChanged(uint32 nState) {
	if (m_pcEditor != NULL)
		m_pcEditor->SetEnable(nState != os::DISABLED);
}

void RichTextLayoutView::styleChanged(struct Style) {
}

void RichTextLayoutView::reset(os::alignment alignment, os::state state) {
	alignmentChanged(alignment);
	stateChanged(state);
}
