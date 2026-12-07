#include <stdio.h>
#include "view.h"

enum {
	M_CE_G_SAMPLE = 0x43470001,	// + the sample's index
	M_CE_G_COMMENT = 0x43470101, M_CE_G_INDENT, M_CE_G_OUTDENT
};

static const struct { const char* pzLabel; const char* pzLanguage; const char* pzText; } g_asSamples[] = {
	{ "C++", "cpp",
	  "/*  A window with a code editor in it\n"
	  " *  (Pyro's CodeEditor, highlighted line by line)\n"
	  " */\n"
	  "#include <gui/window.h>\n"
	  "#include <gui/codeeditor.h>\n"
	  "\n"
	  "using namespace os;\n"
	  "\n"
	  "class EditorWindow : public Window\n"
	  "{\n"
	  "public:\n"
	  "\tEditorWindow( const Rect& cFrame ) : Window( cFrame, \"editor\", \"Code\" )\n"
	  "\t{\n"
	  "\t\tCodeEditor* pcEditor = new CodeEditor( GetBounds(), \"code\" );\n"
	  "\t\tpcEditor->SetLanguageFromFileName( \"main.cpp\" );\n"
	  "\t\tpcEditor->SetTabWidth( 4 );\t// columns\n"
	  "\t\tuint32 nLines = 0x2a;\n"
	  "\t\tif( nLines > 40 && pcEditor != nullptr )\n"
	  "\t\t\tpcEditor->GoToLine( nLines );\n"
	  "\t\tAddChild( pcEditor );\n"
	  "\t}\n"
	  "};\n" },
	{ "Python", "python",
	  "\"\"\"Count the words in a file.\n"
	  "\n"
	  "Usage: words.py FILE\n"
	  "\"\"\"\n"
	  "import sys\n"
	  "from collections import Counter\n"
	  "\n"
	  "@staticmethod\n"
	  "def count(path: str, top: int = 10) -> list:\n"
	  "    with open(path) as f:\n"
	  "        words = f.read().split()  # on any white space\n"
	  "    return Counter(words).most_common(top)\n"
	  "\n"
	  "if __name__ == '__main__':\n"
	  "    for word, n in count(sys.argv[1]):\n"
	  "        print(f\"{word}: {n}\")\n" },
	{ "Shell", "sh",
	  "#!/bin/sh\n"
	  "# Build every port that changed since the last run\n"
	  "set -e\n"
	  "STAMP=\"${HOME}/.last-build\"\n"
	  "for dir in ports/*/; do\n"
	  "\tif [ \"$dir\" -nt \"$STAMP\" ]; then\n"
	  "\t\techo \"building $dir\"\n"
	  "\t\t( cd \"$dir\" && make -j4 ) || exit 1\n"
	  "\tfi\n"
	  "done\n"
	  "touch \"$STAMP\"\n" },
	{ "Make", "make",
	  "# libos's tests\n"
	  "CXX ?= g++\n"
	  "CXXFLAGS := -O2 -Wall -I../include\n"
	  "OBJS = textengine.o texthighlight.o\n"
	  "\n"
	  "ifeq ($(DEBUG),1)\n"
	  "CXXFLAGS += -g -fsanitize=address\n"
	  "endif\n"
	  "\n"
	  "tests: $(OBJS) tests.o\n"
	  "\t$(CXX) $(CXXFLAGS) -o $@ $^\n"
	  "\n"
	  ".PHONY: clean\n"
	  "clean:\n"
	  "\trm -f *.o tests\n" },
	{ "JSON", "json",
	  "{\n"
	  "\t\"name\": \"Pyro Assistant\",\n"
	  "\t\"version\": 1.2,\n"
	  "\t\"theme\": { \"dark\": true, \"accent\": \"#ff7b54\" },\n"
	  "\t\"plugins\": [\"calculator\", \"files\", null]\n"
	  "}\n" },
	{ "HTML", "html",
	  "<!DOCTYPE html>\n"
	  "<!-- the gallery's page, as HTML -->\n"
	  "<html lang=\"en\">\n"
	  "<head>\n"
	  "\t<meta charset=\"utf-8\">\n"
	  "\t<title>Pyro &amp; friends</title>\n"
	  "</head>\n"
	  "<body class=\"dark\">\n"
	  "\t<p id=\"intro\">Hello, <b>world</b>.</p>\n"
	  "\t<img src=\"pyro.png\" alt=\"logo\" />\n"
	  "</body>\n"
	  "</html>\n" },
	{ "Rust", "rust",
	  "use std::collections::HashMap;\n"
	  "\n"
	  "/// Counts each word, longest first\n"
	  "#[derive(Debug)]\n"
	  "struct Tally<'a> {\n"
	  "    counts: HashMap<&'a str, u32>,\n"
	  "}\n"
	  "\n"
	  "fn main() {\n"
	  "    let text = \"the quick brown fox jumps over the lazy dog\";\n"
	  "    let mut t = Tally { counts: HashMap::new() };\n"
	  "    for w in text.split(' ') {\n"
	  "        *t.counts.entry(w).or_insert(0) += 1;\n"
	  "    }\n"
	  "    println!(\"{:?} {}\", t, 3.5e2);\n"
	  "}\n" },
	{ "diff", "diff",
	  "diff --git a/textfield.cpp b/textfield.cpp\n"
	  "--- a/textfield.cpp\n"
	  "+++ b/textfield.cpp\n"
	  "@@ -312,6 +312,9 @@ void TextField::_GetGeometry()\n"
	  " \tRect r = psGeo->cContent;\n"
	  "-\tfloat vGlyphTop = r.top;\n"
	  "+\t// The icons sit on the first line\n"
	  "+\tfloat vGlyphTop = floor( r.top + 2.0f );\n"
	  " \tif( m->bMultiLine )\n" },
};
static const int g_nSamples = sizeof(g_asSamples) / sizeof(g_asSamples[0]);

CodeLayoutView::CodeLayoutView(const os::Rect& cFrame) : BaseView(cFrame) {
	m_pcEditor = NULL;
	m_pcStatus = NULL;
}

void CodeLayoutView::layout() {
	os::VLayoutNode* root = new os::VLayoutNode("");
	root->SetVAlignment(os::ALIGN_TOP);

	os::HLayoutNode* pcBar = new os::HLayoutNode("bar", 0.0f);
	for (int i = 0; i < g_nSamples; ++i) {
		os::Button* pcButton = new os::Button(os::Rect(), g_asSamples[i].pzLabel, g_asSamples[i].pzLabel, new os::Message(M_CE_G_SAMPLE + i));
		m_cButtons.push_back(pcButton);
		pcBar->AddChild(pcButton, 0.0f);
	}
	pcBar->AddChild(new os::HLayoutSpacer("", 12.0f, 12.0f));
	struct { const char* pzLabel; int nCode; } asTools[] = {
		{ "Comment", M_CE_G_COMMENT }, { "Indent", M_CE_G_INDENT }, { "Outdent", M_CE_G_OUTDENT }
	};
	for (size_t i = 0; i < sizeof(asTools) / sizeof(asTools[0]); ++i) {
		os::Button* pcButton = new os::Button(os::Rect(), asTools[i].pzLabel, asTools[i].pzLabel, new os::Message(asTools[i].nCode));
		m_cButtons.push_back(pcButton);
		pcBar->AddChild(pcButton, 0.0f);
	}
	pcBar->AddChild(new os::HLayoutSpacer(""));
	root->AddChild(pcBar);

	m_pcEditor = new os::CodeEditor(os::Rect(), "editor");
	os::LayoutNode* pcEditorNode = root->AddChild(m_pcEditor, 1.0f);
	pcEditorNode->ExtendMinSize(os::Point(560, 360));
	pcEditorNode->SetBorders(os::Rect(0, 6, 0, 4));

	m_pcStatus = new os::StringView(os::Rect(), "status", "");
	os::LayoutNode* pcStatusNode = root->AddChild(m_pcStatus, 0.0f);
	pcStatusNode->LimitMaxSize(os::Point(os::COORD_MAX, m_pcStatus->GetPreferredSize(false).y));

	m_pcEditor->on_selection_changed([this]() { showCaret(); });
	m_pcEditor->on_changed([this](const os::String&) { showCaret(); });
	load(0);

	insertNode(root);
}

void CodeLayoutView::load(int nSample) {
	m_pcEditor->SetLanguage(g_asSamples[nSample].pzLanguage);
	m_pcEditor->SetText(g_asSamples[nSample].pzText);
	showCaret();
}

void CodeLayoutView::showCaret() {
	char z[128];
	os::String cLanguage = m_pcEditor->GetLanguage();
	snprintf(z, sizeof(z), "Line %d, column %d  \xc2\xb7  %s  \xc2\xb7  tabs of %d  \xc2\xb7  %d lines",
		 m_pcEditor->GetCurrentLine(), m_pcEditor->GetCurrentColumn(),
		 cLanguage.empty() ? "plain text" : cLanguage.c_str(), m_pcEditor->GetTabWidth(), m_pcEditor->GetLineCount());
	m_pcStatus->SetString(z);
}

void CodeLayoutView::AllAttached() {
	BaseView::AllAttached();
	for (size_t i = 0; i < m_cButtons.size(); ++i)
		m_cButtons[i]->SetTarget(this);
}

void CodeLayoutView::HandleMessage(os::Message* pcMessage) {
	if (m_pcEditor == NULL) {
		BaseView::HandleMessage(pcMessage);
		return;
	}
	int nCode = pcMessage->GetCode();
	if (nCode >= M_CE_G_SAMPLE && nCode < M_CE_G_SAMPLE + g_nSamples)
		load(nCode - M_CE_G_SAMPLE);
	else if (nCode == M_CE_G_COMMENT)
		m_pcEditor->ToggleComment();
	else if (nCode == M_CE_G_INDENT)
		m_pcEditor->IndentLines();
	else if (nCode == M_CE_G_OUTDENT)
		m_pcEditor->OutdentLines();
	else {
		BaseView::HandleMessage(pcMessage);
		return;
	}
	m_pcEditor->MakeFocus(true);
}

void CodeLayoutView::alignmentChanged(os::alignment) {
}

void CodeLayoutView::stateChanged(uint32 nState) {
	if (m_pcEditor != NULL)
		m_pcEditor->SetEnable(nState != os::DISABLED);
}

void CodeLayoutView::styleChanged(struct Style) {
}

void CodeLayoutView::reset(os::alignment alignment, os::state state) {
	alignmentChanged(alignment);
	stateChanged(state);
}
