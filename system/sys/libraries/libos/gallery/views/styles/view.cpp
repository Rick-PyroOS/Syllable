#include <stdio.h>
#include "view.h"
#include "../../common.h"

#include <util/message.h>
#include <util/application.h>
#include <gui/checkbox.h>
#include <gui/textfield.h>
#include <gui/stringview.h>
#include <gui/control.h>

// The gallery's style file: a "close" class for small flat close buttons
// (red under the mouse), and a "tag" class, light and dark apart.  An
// application would ship this beside itself; the gallery writes it out
static const char g_zStyle[] =
	"{\n"
	"  \"classes\": {\n"
	"    \"gallery-close\": { \"hover_background\": \"#e8432e\", \"background_pressed\": \"#b8321f\",\n"
	"                       \"text_hover\": \"#ffffff\", \"text_pressed\": \"#ffffff\", \"radius\": \"pill\" }\n"
	"  },\n"
	"  \"modes\": {\n"
	"    \"light\": { \"classes\": { \"gallery-tag\": { \"background\": \"#dbe8fb\", \"border\": \"#9cbcec\", \"text\": \"#1d4f9a\", \"radius\": 10 } } },\n"
	"    \"dark\":  { \"classes\": { \"gallery-tag\": { \"background\": \"#1f3556\", \"border\": \"#36598c\", \"text\": \"#bcd4f7\", \"radius\": 10 } } }\n"
	"  }\n"
	"}\n";

static void load_gallery_style()
{
	static bool bLoaded = false;
	if( bLoaded )
		return;
	bLoaded = true;
	const char* pzPath = "/tmp/WidgetGallery-style.json";
	FILE* hFile = fopen( pzPath, "w" );
	if( hFile == NULL )
		return;
	fputs( g_zStyle, hFile );
	fclose( hFile );
	if( !os::Application::GetInstance()->LoadStyle( pzPath ) )
		printf( "Styles: couldn't load %s\n", pzPath );
}

StylesLayoutView::StylesLayoutView(const os::Rect& cFrame) : BaseView(cFrame){
	load_gallery_style();
}

os::HLayoutNode* StylesLayoutView::_AddRow(os::VLayoutNode* pcRoot, const char* pzName, const char* pzTitle) {
	os::HLayoutNode* pcRow = new os::HLayoutNode(pzName, 0.0f);
	pcRow->SetBorders(os::Rect(0, 4, 0, 4));

	os::StringView* pcTitle = new os::StringView(os::Rect(), os::String(pzName) + "_title", pzTitle);
	os::LayoutNode* pcTitleNode = pcRow->AddChild(pcTitle, 0.0f);
	pcTitleNode->ExtendMinSize(os::Point(130, 0));
	pcTitleNode->LimitMaxSize(os::Point(130, pcTitle->GetPreferredSize(false).y));

	pcRoot->AddChild(pcRow);
	return pcRow;
}

os::View* StylesLayoutView::_Add(os::HLayoutNode* pcRow, os::View* pcView, float vMinWidth) {
	os::Point cSize = pcView->GetPreferredSize(false);
	if( cSize.x < vMinWidth )
		cSize.x = vMinWidth;
	os::LayoutNode* pcNode = pcRow->AddChild(pcView, 0.0f);
	pcNode->ExtendMinSize(cSize);
	pcNode->LimitMaxSize(cSize);
	pcNode->SetBorders(os::Rect(0, 0, 6, 0));
	m_cControls.push_back(pcView);
	return pcView;
}

os::Button* StylesLayoutView::_AddButton(os::HLayoutNode* pcRow, const char* pzName, const char* pzLabel) {
	os::Button* pcButton = new os::Button(os::Rect(), pzName, pzLabel, new os::Message());
	_Add(pcRow, pcButton);
	return pcButton;
}

void StylesLayoutView::layout() {
	os::VLayoutNode* root = new os::VLayoutNode("");
	root->SetVAlignment(os::ALIGN_TOP);

	// Colours of a view's own: a full set, one normal colour the look
	// shades for hover and pressed, and only a text colour
	os::HLayoutNode* pcColours = _AddRow(root, "colours", "Own colours");
	os::Button* pcDanger = _AddButton(pcColours, "style_danger", "Delete");
	pcDanger->SetStyleColour(os::STYLE_BACKGROUND, os::Color32_s(200, 40, 40));
	pcDanger->SetStyleColour(os::STYLE_BACKGROUND, os::Color32_s(226, 62, 62), os::STYLE_HOVER);
	pcDanger->SetStyleColour(os::STYLE_BACKGROUND, os::Color32_s(150, 24, 24), os::STYLE_PRESSED);
	pcDanger->SetStyleColour(os::STYLE_BORDER, os::Color32_s(140, 20, 20));
	pcDanger->SetStyleColour(os::STYLE_TEXT, os::Color32_s(255, 255, 255));
	os::Button* pcGreen = _AddButton(pcColours, "style_green", "Shaded");
	pcGreen->SetStyleColour(os::STYLE_BACKGROUND, os::Color32_s(46, 160, 90));
	pcGreen->SetStyleColour(os::STYLE_TEXT, os::Color32_s(255, 255, 255));
	os::Button* pcText = _AddButton(pcColours, "style_text", "Blue text");
	pcText->SetStyleColour(os::STYLE_TEXT, os::Color32_s(30, 100, 210));
	pcText->SetStyleColour(os::STYLE_TEXT, os::Color32_s(220, 90, 20), os::STYLE_HOVER);
	os::Button* pcToggle = _AddButton(pcColours, "style_toggle", "Toggle");
	pcToggle->SetInputMode(os::Button::InputModeToggle);
	pcToggle->SetValue(true, false);
	pcToggle->SetStyleColour(os::STYLE_BACKGROUND, os::Color32_s(120, 70, 200), os::STYLE_CHECKED);
	pcToggle->SetStyleColour(os::STYLE_TEXT, os::Color32_s(255, 255, 255), os::STYLE_CHECKED);
	pcColours->AddChild(new os::HLayoutSpacer(""));

	// Corner radii: square, the theme's, larger, a pill, and a joined row
	// that rounds only its outer corners
	os::HLayoutNode* pcRadii = _AddRow(root, "radii", "Corner radii");
	_AddButton(pcRadii, "radius_0", "Square")->SetCornerRadius(0.0f);
	_AddButton(pcRadii, "radius_theme", "Theme");
	_AddButton(pcRadii, "radius_10", "Ten")->SetCornerRadius(10.0f);
	_AddButton(pcRadii, "radius_pill", "Pill")->SetCornerRadius(os::RADIUS_PILL);
	pcRadii->AddChild(new os::HLayoutSpacer(""));

	os::HLayoutNode* pcJoined = _AddRow(root, "joined", "Joined");
	static const char* const apzJoined[] = { "Day", "Week", "Month" };
	for( int i = 0; i < 3; ++i )
	{
		os::Button* pcButton = new os::Button(os::Rect(), apzJoined[i], apzJoined[i], new os::Message());
		pcButton->SetInputMode(os::Button::InputModeToggle);
		if( i == 1 )
			pcButton->SetValue(true, false);
		const float l = ( i == 0 ) ? 8.0f : 0.0f, r = ( i == 2 ) ? 8.0f : 0.0f;
		pcButton->SetCornerRadii(l, r, r, l);
		os::Point cSize = pcButton->GetPreferredSize(false);
		if( cSize.x < 72 )
			cSize.x = 72;
		os::LayoutNode* pcNode = pcJoined->AddChild(pcButton, 0.0f);
		pcNode->ExtendMinSize(cSize);
		pcNode->LimitMaxSize(cSize);
		m_cControls.push_back(pcButton);
	}
	pcJoined->AddChild(new os::HLayoutSpacer(""));

	// Classes from the gallery's style file: flat close buttons that go
	// red under the mouse, and tags with light and dark colours
	os::HLayoutNode* pcClasses = _AddRow(root, "classes", "Style classes");
	for( int i = 0; i < 3; ++i )
	{
		os::Button* pcClose = new os::Button(os::Rect(), "close", "\xc3\x97", new os::Message());
		pcClose->SetStyle(os::Button::STYLE_FLAT);
		pcClose->SetStyleClass("gallery-close");
		os::LayoutNode* pcNode = pcClasses->AddChild(pcClose, 0.0f);
		pcNode->ExtendMinSize(os::Point(24, 24));
		pcNode->LimitMaxSize(os::Point(24, 24));
		pcNode->SetBorders(os::Rect(0, 0, 4, 0));
		m_cControls.push_back(pcClose);
	}
	static const char* const apzTags[] = { "libos", "cairo", "pango" };
	for( int i = 0; i < 3; ++i )
	{
		os::Button* pcTag = new os::Button(os::Rect(), apzTags[i], apzTags[i], new os::Message());
		pcTag->SetStyleClass("gallery-tag");
		_Add(pcClasses, pcTag, 60.0f);
	}
	pcClasses->AddChild(new os::HLayoutSpacer(""));

	// Fields and check boxes
	os::HLayoutNode* pcFields = _AddRow(root, "fields", "Fields");
	os::TextField* pcSearch = new os::TextField(os::Rect(), "style_search", "");
	pcSearch->SetPlaceholder("Search (a pill)");
	pcSearch->SetCornerRadius(os::RADIUS_PILL);
	_Add(pcFields, pcSearch, 180.0f);
	os::TextField* pcTinted = new os::TextField(os::Rect(), "style_tinted", "Tinted");
	pcTinted->SetStyleColour(os::STYLE_BACKGROUND, os::Color32_s(255, 248, 220));
	pcTinted->SetStyleColour(os::STYLE_BORDER, os::Color32_s(214, 170, 60));
	pcTinted->SetStyleColour(os::STYLE_TEXT, os::Color32_s(110, 70, 0));
	pcTinted->SetStyleColour(os::STYLE_CARET, os::Color32_s(200, 40, 40));
	pcTinted->SetStyleColour(os::STYLE_FOCUS, os::Color32_s(214, 170, 60));
	pcTinted->SetStyleColour(os::STYLE_SELECTION, os::Color32_s(240, 200, 90));
	pcTinted->SetStyleColour(os::STYLE_SELECTION_TEXT, os::Color32_s(60, 40, 0));
	_Add(pcFields, pcTinted, 140.0f);
	os::CheckBox* pcCheck = new os::CheckBox(os::Rect(), "style_check", "Green when on", new os::Message());
	pcCheck->SetValue(true, false);
	pcCheck->SetStyleColour(os::STYLE_BACKGROUND, os::Color32_s(46, 160, 90), os::STYLE_CHECKED);
	_Add(pcFields, pcCheck, 0.0f);
	os::CheckBox* pcRound = new os::CheckBox(os::Rect(), "style_round", "Round", new os::Message());
	pcRound->SetCornerRadius(os::RADIUS_PILL);
	_Add(pcFields, pcRound, 0.0f);
	pcFields->AddChild(new os::HLayoutSpacer(""));

	root->AddChild(new os::VLayoutSpacer("bottom"));
	insertNode(root);
}

void StylesLayoutView::alignmentChanged(os::alignment) {
}

void StylesLayoutView::stateChanged(uint32 nState) {
	for( size_t i = 0; i < m_cControls.size(); ++i )
	{
		os::Control* pcControl = dynamic_cast<os::Control*>(m_cControls[i]);
		if( pcControl != NULL )
			pcControl->SetEnable(nState != os::DISABLED);
	}
}

void StylesLayoutView::styleChanged(struct Style s) {
}

void StylesLayoutView::reset(os::alignment alignment, os::state state) {
	stateChanged(state);
}
