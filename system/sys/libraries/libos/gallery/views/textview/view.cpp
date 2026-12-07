#include <stdio.h>
#include "view.h"

static const char* g_pzLorem =
	"Lorem Ipsum is simply dummy text of the printing and typesetting industry. Lorem Ipsum has been the industry's "
	"standard dummy text ever since the 1500s, when an unknown printer took a galley of type and scrambled it to make "
	"a type specimen book.\n\n"
	"It has survived not only five centuries, but also the leap into electronic typesetting, remaining essentially "
	"unchanged. It was popularised in the 1960s with the release of Letraset sheets containing Lorem Ipsum passages, "
	"and more recently with desktop publishing software like Aldus PageMaker including versions of Lorem Ipsum.\n\n"
	"Enter starts a new paragraph; Ctrl+Enter commits. Resize the window to see the text rewrap.";

static const char* g_pzCode =
	"// Word wrap off, Tab inserts a tab\n"
	"int main( int argc, char** argv )\n"
	"{\n"
	"\tos::Application* pcApp = new os::Application( \"application/x-vnd.pyro-gallery\" );\n"
	"\tpcApp->Run();\n"
	"\treturn 0;\n"
	"}\n";

TextViewsLayoutView::TextViewsLayoutView(const os::Rect& cFrame) : BaseView(cFrame){

}

/* A label above a view that takes the rest of the row's height */
static void add_labelled(os::VLayoutNode* pcParent, const char* pzLabel, os::View* pcView, float vWeight, float vMinHeight)
{
	os::StringView* pcLabel = new os::StringView(os::Rect(), "label", pzLabel);
	os::LayoutNode* pcLabelNode = pcParent->AddChild(pcLabel, 0.0f);
	pcLabelNode->LimitMaxSize(os::Point(os::COORD_MAX, pcLabel->GetPreferredSize(false).y));
	os::LayoutNode* pcNode = pcParent->AddChild(pcView, vWeight);
	pcNode->ExtendMinSize(os::Point(0, vMinHeight));
	pcNode->SetBorders(os::Rect(0, 2, 0, 8));
}

void TextViewsLayoutView::layout(){
	os::VLayoutNode* root = new os::VLayoutNode("");
	root->SetVAlignment(os::ALIGN_TOP);

	// The old TextView
	textView1 = new os::TextView( os::Rect(), "", "",os::CF_FOLLOW_LEFT | os::CF_FOLLOW_RIGHT);
	add_labelled(root, "TextView (old)", textView1, 0.0f, textView1->GetPreferredSize(false).y);

	textView2 = new os::TextView( os::Rect(), "", "",os::CF_FOLLOW_LEFT | os::CF_FOLLOW_RIGHT);
	textView2->SetMultiLine(true);
	textView2->Set("Lorem Ipsum is simply dummy text of the printing and typesetting industry. Lorem Ipsum has been the industry's standard dummy text ever since the 1500s.");
	add_labelled(root, "TextView, multi-line (old)", textView2, 0.5f, 60.0f);

	// The new multi-line TextField
	m_pcWrapped = new os::TextArea(os::Rect(), "wrapped", g_pzLorem);
	m_pcWrapped->SetPlaceholder("Write something");
	add_labelled(root, "TextArea: word wrap", m_pcWrapped, 1.0f, 120.0f);

	m_pcCode = new os::TextArea(os::Rect(), "code", g_pzCode);
	m_pcCode->SetWordWrap(false);
	m_pcCode->SetTabInserts(true);
	m_pcCode->SetFontDescription("Mono 10");
	add_labelled(root, "TextArea: no wrap, Tab inserts, monospace", m_pcCode, 1.0f, 100.0f);

	m_pcReadOnly = new os::TextArea(os::Rect(), "readonly", "Read-only.\nSelect and copy me.\nTriple-click selects a paragraph.");
	m_pcReadOnly->SetReadOnly(true);
	add_labelled(root, "TextArea: read-only", m_pcReadOnly, 0.0f, m_pcReadOnly->GetPreferredSize(false).y * 0.6f);

	m_pcStatus = new os::StringView(os::Rect(), "status", "Events show here");
	os::LayoutNode* pcStatusNode = root->AddChild(m_pcStatus, 0.0f);
	pcStatusNode->LimitMaxSize(os::Point(os::COORD_MAX, m_pcStatus->GetPreferredSize(false).y));

	os::StringView* pcStatus = m_pcStatus;
	os::TextArea* pcWrapped = m_pcWrapped;
	m_pcWrapped->on_changed([pcStatus, pcWrapped](const os::String& c) {
		char z[128];
		snprintf(z, sizeof(z), "changed: %d paragraphs, %d bytes", pcWrapped->GetLineCount(), (int)c.size());
		pcStatus->SetString(z);
	});
	m_pcWrapped->on_commit([pcStatus](const os::String& c) {
		char z[128];
		snprintf(z, sizeof(z), "commit: %d bytes", (int)c.size());
		pcStatus->SetString(z);
	});

	insertNode(root);
}

void TextViewsLayoutView::alignmentChanged(os::alignment) {
	printf("textviews: alignment changed - not implemented yet\n");
}

void TextViewsLayoutView::stateChanged(uint32 nState){
	bool bEnable = true;
	switch (nState){
		case os::DISABLED:
			bEnable = false;
			break;
		case os::ACTIVE:
			printf("TextViews: SetState -> ACTIVE not implemented\n");
			return;
		case os::HOVERED:
			printf("TextViews: SetState -> HOVERED not implemented\n");
			return;
		case os::NORMAL:
		default:
			break;
	}
	textView1->SetEnable(bEnable);
	textView2->SetEnable(bEnable);
	m_pcWrapped->SetEnable(bEnable);
	m_pcCode->SetEnable(bEnable);
	m_pcReadOnly->SetEnable(bEnable);
}

void TextViewsLayoutView::styleChanged(struct Style s){
}

void TextViewsLayoutView::reset(os::alignment alignment,os::state state){
	alignmentChanged(alignment);
	stateChanged(state);
}
