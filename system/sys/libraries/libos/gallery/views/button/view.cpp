#include <stdio.h>
#include "view.h"
#include "../../common.h"

#include <util/message.h>
#include <gui/separator.h>
#include <gui/stringview.h>
#include <gui/window.h>
#include <graphics/controllook.h>
#include <graphics/fillstyle.h>
#include <graphics/colour.h>

using namespace graphics;

enum
{
	M_RADIO_BUTTON = 1000	/* past the gallery's own codes (messages.h) */
};

///////////////////////////////////////////////////////////////////////////////
// ButtonStatesView
///////////////////////////////////////////////////////////////////////////////

struct ButtonStateSample
{
	const char* pzName;
	uint32 nState;
};

static const ButtonStateSample g_asButtonStates[] =
{
	{ "Normal",		ControlLook::STATE_NORMAL },
	{ "Hover",		ControlLook::STATE_HOVER },
	{ "Pressed",	ControlLook::STATE_HOVER | ControlLook::STATE_ACTIVE },
	{ "Focused",	ControlLook::STATE_FOCUSED },
	{ "Default",	ControlLook::STATE_DEFAULT },
	{ "On",			ControlLook::STATE_CHECKED },
	{ "On, hover",	ControlLook::STATE_CHECKED | ControlLook::STATE_HOVER },
	{ "Disabled",	ControlLook::STATE_DISABLED },
	{ "Disabled on", ControlLook::STATE_DISABLED | ControlLook::STATE_CHECKED },
	{ "Inactive window", ControlLook::STATE_INACTIVE_WINDOW },
};

static const int g_nButtonStates = sizeof( g_asButtonStates ) / sizeof( g_asButtonStates[0] );
static const int g_nColumns = 4;
static const float g_vCellWidth = 112.0f;
static const float g_vCellHeight = 26.0f;
static const float g_vGap = 6.0f;

ButtonStatesView::ButtonStatesView(const os::Rect& cFrame)
	: os::View(cFrame, "button_states", os::CF_FOLLOW_LEFT | os::CF_FOLLOW_TOP, os::WID_WILL_DRAW | os::WID_FULL_UPDATE_ON_RESIZE) {
}

os::Point ButtonStatesView::GetPreferredSize(bool bLargest) const {
	const int nRows = ( g_nButtonStates + g_nColumns - 1 ) / g_nColumns;
	return os::Point( g_nColumns * g_vCellWidth + ( g_nColumns - 1 ) * g_vGap,
					  nRows * g_vCellHeight + ( nRows - 1 ) * g_vGap );
}

void ButtonStatesView::Paint(const os::Rect& cUpdateRect) {
	// Drawn in Paint( const Rect&, graphics::Graphics& ), by the control look
}

void ButtonStatesView::Paint(const os::Rect& cUpdateRect, graphics::Graphics& cGraphics) {
	ControlLook* pcLook = ControlLook::Get();

	pcLook->DrawBackground( cGraphics, this, GetBounds(), ControlLook::STATE_NORMAL );

	const os::Rect cPadding = pcLook->GetButtonPadding( this );

	for( int i = 0; i < g_nButtonStates; ++i )
	{
		const float x = ( i % g_nColumns ) * ( g_vCellWidth + g_vGap );
		const float y = ( i / g_nColumns ) * ( g_vCellHeight + g_vGap );
		const os::Rect cCell( x, y, x + g_vCellWidth - 1, y + g_vCellHeight - 1 );
		const uint32 nState = g_asButtonStates[i].nState;

		// What Button::Paint() does, with a fixed state
		pcLook->DrawButton( cGraphics, this, cCell, nState );

		os::Rect cLabel = cCell;
		cLabel.Resize( cPadding.left, cPadding.top, -cPadding.right, -cPadding.bottom );
		pcLook->DrawLabel( cGraphics, this, cLabel, g_asButtonStates[i].pzName, nState,
						   TEXTLAYOUT_ALIGN_CENTER, TEXTLAYOUT_ALIGN_MIDDLE );

		if( nState & ControlLook::STATE_FOCUSED )
			pcLook->DrawFocusRing( cGraphics, this, cCell, nState );
	}
}

///////////////////////////////////////////////////////////////////////////////
// GradientPanel
///////////////////////////////////////////////////////////////////////////////

GradientPanel::GradientPanel(const os::Rect& cFrame)
	: os::View(cFrame, "gradient_panel", os::CF_FOLLOW_LEFT | os::CF_FOLLOW_TOP, os::WID_WILL_DRAW | os::WID_FULL_UPDATE_ON_RESIZE) {
	AddChild(new os::Button(os::Rect(10, 6, 99, 31), "on_gradient_1", "Button", new os::Message()));
	os::Button* pcToggle = new os::Button(os::Rect(110, 6, 199, 31), "on_gradient_2", "Toggle on", new os::Message());
	pcToggle->SetInputMode(os::Button::InputModeToggle);
	pcToggle->SetValue(true, false);
	AddChild(pcToggle);
	os::Button* pcDisabled = new os::Button(os::Rect(210, 6, 299, 31), "on_gradient_3", "Disabled", new os::Message());
	pcDisabled->SetEnable(false);
	AddChild(pcDisabled);
}

os::Point GradientPanel::GetPreferredSize(bool bLargest) const {
	return os::Point(310, 38);
}

void GradientPanel::Paint(const os::Rect& cUpdateRect) {
	// Drawn in Paint( const Rect&, graphics::Graphics& )
}

void GradientPanel::Paint(const os::Rect& cUpdateRect, graphics::Graphics& cGraphics) {
	const os::Rect cBounds = GetBounds();
	// The theme's accent (the flame), else red to amber
	os::Color32_s sFrom( 232, 67, 46 ), sTo( 249, 168, 37 );
	os::get_default_gradient("accent", &sFrom, &sTo);
	FillStyleLinear cFill(os::Point(cBounds.left, 0), os::Point(cBounds.right + 1, 0));
	cFill.AddColourStop(0.0, Colour(sFrom.red / 255.0, sFrom.green / 255.0, sFrom.blue / 255.0));
	cFill.AddColourStop(1.0, Colour(sTo.red / 255.0, sTo.green / 255.0, sTo.blue / 255.0));
	cGraphics.SetFillStyle(cFill);
	cGraphics.FillRectangle(cBounds);
}

///////////////////////////////////////////////////////////////////////////////
// ButtonLayoutView
///////////////////////////////////////////////////////////////////////////////

ButtonLayoutView::ButtonLayoutView(const os::Rect& cFrame) : BaseView(cFrame){
	m_pcDefault = NULL;
	button_2 = NULL;
}

os::HLayoutNode* ButtonLayoutView::_AddRow(os::VLayoutNode* pcRoot, const char* pzName, const char* pzTitle) {
	os::HLayoutNode* pcRow = new os::HLayoutNode(pzName, 0.0f);
	pcRow->SetBorders(os::Rect(0, 3, 0, 3));

	os::StringView* pcTitle = new os::StringView(os::Rect(), os::String(pzName) + "_title", pzTitle);
	os::LayoutNode* pcTitleNode = pcRow->AddChild(pcTitle, 0.0f);
	pcTitleNode->ExtendMinSize(os::Point(110, 0));
	pcTitleNode->LimitMaxSize(os::Point(110, pcTitle->GetPreferredSize(false).y));

	pcRoot->AddChild(pcRow);
	return pcRow;
}

os::Button* ButtonLayoutView::_AddButton(os::HLayoutNode* pcRow, const char* pzName, const char* pzLabel,
										 os::Button::InputMode eMode, bool bOn, bool bAlwaysDisabled, uint32 nCode) {
	os::Button* pcButton = new os::Button(os::Rect(), pzName, pzLabel, new os::Message(nCode));
	pcButton->SetInputMode(eMode);
	if( bOn )
		pcButton->SetValue(true, false);
	if( bAlwaysDisabled )
		pcButton->SetEnable(false);
	else
		m_cButtons.push_back(pcButton);

	// Buttons ask for all the room there is (GetPreferredSize( true )):
	// keep them at their natural size, but at least 80 wide
	os::Point cSize = pcButton->GetPreferredSize(false);
	if( cSize.x < 80 )
		cSize.x = 80;
	os::LayoutNode* pcNode = pcRow->AddChild(pcButton, 0.0f);
	pcNode->ExtendMinSize(cSize);
	pcNode->LimitMaxSize(cSize);
	pcNode->SetBorders(os::Rect(0, 0, 6, 0));
	return pcButton;
}

void ButtonLayoutView::layout() {
	os::VLayoutNode* root = new os::VLayoutNode("");
	root->SetVAlignment(os::ALIGN_TOP);

	// Push buttons: an ordinary one, the window's default button (Enter),
	// and one that's always disabled
	os::HLayoutNode* pcPush = _AddRow(root, "push", "Push buttons");
	m_pcDefault = _AddButton(pcPush, "button_default", "Default", os::Button::InputModeNormal, false, false);
	_AddButton(pcPush, "button_1", "Button", os::Button::InputModeNormal, false, false);
	_AddButton(pcPush, "button_disabled", "Disabled", os::Button::InputModeNormal, false, true);
	pcPush->AddChild(new os::HLayoutSpacer(""));

	// Toggle buttons: click to switch on and off
	os::HLayoutNode* pcToggle = _AddRow(root, "toggle", "Toggle buttons");
	_AddButton(pcToggle, "toggle_off", "Off", os::Button::InputModeToggle, false, false);
	_AddButton(pcToggle, "toggle_on", "On", os::Button::InputModeToggle, true, false);
	_AddButton(pcToggle, "toggle_disabled_off", "Disabled off", os::Button::InputModeToggle, false, true);
	_AddButton(pcToggle, "toggle_disabled_on", "Disabled on", os::Button::InputModeToggle, true, true);
	pcToggle->AddChild(new os::HLayoutSpacer(""));

	// Radio buttons: a group of buttons, one on at a time
	os::HLayoutNode* pcRadio = _AddRow(root, "radio", "Radio buttons");
	m_cRadios.push_back(_AddButton(pcRadio, "radio_left", "Left", os::Button::InputModeRadio, true, false, M_RADIO_BUTTON));
	m_cRadios.push_back(_AddButton(pcRadio, "radio_centre", "Centre", os::Button::InputModeRadio, false, false, M_RADIO_BUTTON));
	m_cRadios.push_back(_AddButton(pcRadio, "radio_right", "Right", os::Button::InputModeRadio, false, false, M_RADIO_BUTTON));
	pcRadio->AddChild(new os::HLayoutSpacer(""));
	for( size_t i = 0; i < m_cRadios.size(); ++i )
		m_cRadios[i]->SetTarget(this);

	// Frames: the same button with each frame; then toggles, on, and an
	// accent button in each frame
	static const struct { const char* pzName; const char* pzLabel; os::Button::FrameStyle eFrame; } asFrames[] = {
		{ "frame_rounded", "Rounded", os::Button::FRAME_ROUNDED },
		{ "frame_recessed", "Recessed", os::Button::FRAME_RECESSED },
		{ "frame_flat", "Flat", os::Button::FRAME_FLAT },
		{ "frame_none", "None", os::Button::FRAME_NONE },
	};
	os::HLayoutNode* pcFrames = _AddRow(root, "frames", "Frames");
	for (int i = 0; i < 4; i++)
		_AddButton(pcFrames, asFrames[i].pzName, asFrames[i].pzLabel, os::Button::InputModeNormal, false, false)->SetFrameStyle(asFrames[i].eFrame);
	pcFrames->AddChild(new os::HLayoutSpacer(""));

	os::HLayoutNode* pcFrameToggles = _AddRow(root, "frame_toggles", "Frames, toggled on");
	for (int i = 0; i < 4; i++)
		_AddButton(pcFrameToggles, asFrames[i].pzName, asFrames[i].pzLabel, os::Button::InputModeToggle, true, false)->SetFrameStyle(asFrames[i].eFrame);
	pcFrameToggles->AddChild(new os::HLayoutSpacer(""));

	os::HLayoutNode* pcFrameAccent = _AddRow(root, "frame_accent", "Frames, accent");
	for (int i = 0; i < 4; i++){
		os::Button* pcButton = _AddButton(pcFrameAccent, asFrames[i].pzName, asFrames[i].pzLabel, os::Button::InputModeNormal, false, false);
		pcButton->SetStyle(os::Button::STYLE_ACCENT);
		pcButton->SetFrameStyle(asFrames[i].eFrame);
	}
	pcFrameAccent->AddChild(new os::HLayoutSpacer(""));

	// The old ImageButton: an image and a label
	os::HLayoutNode* pcImage = _AddRow(root, "image", "Image button");
	button_2 = new os::ImageButton(os::Rect(),"image_button_1","Image Button",new os::Message(),GetImageFromResource("icon.svg"),os::ImageButton::IB_TEXT_LEFT,true,true);
	os::Point cImageSize = button_2->GetPreferredSize(false);
	os::LayoutNode* pcImageNode = pcImage->AddChild(button_2, 0.0f);
	pcImageNode->ExtendMinSize(cImageSize);
	pcImageNode->LimitMaxSize(cImageSize);
	pcImage->AddChild(new os::HLayoutSpacer(""));

	// Buttons draw only themselves: on a gradient, their corners show it
	os::HLayoutNode* pcOnGradient = _AddRow(root, "on_gradient", "On a gradient");
	GradientPanel* pcPanel = new GradientPanel(os::Rect());
	os::LayoutNode* pcPanelNode = pcOnGradient->AddChild(pcPanel, 0.0f);
	pcPanelNode->ExtendMinSize(pcPanel->GetPreferredSize(false));
	pcPanelNode->LimitMaxSize(pcPanel->GetPreferredSize(false));
	pcOnGradient->AddChild(new os::HLayoutSpacer(""));

	root->AddChild( new os::Separator( os::Rect(), "separator", os::HORIZONTAL ), 0.0f );

	// Every state, as the control look draws it
	os::HLayoutNode* pcStates = _AddRow(root, "states", "All states");
	os::VLayoutNode* pcStatesCol = new os::VLayoutNode("states_col", 0.0f);
	ButtonStatesView* pcStatesView = new ButtonStatesView(os::Rect());
	os::Point cStatesSize = pcStatesView->GetPreferredSize(false);
	os::LayoutNode* pcStatesNode = pcStatesCol->AddChild(pcStatesView);
	pcStatesNode->ExtendMinSize(cStatesSize);
	pcStatesNode->LimitMaxSize(cStatesSize);
	pcStates->AddChild(pcStatesCol);
	pcStates->AddChild(new os::HLayoutSpacer(""));

	// The rows keep their own height (weight 0); this takes the rest.  A
	// layout node needs some weight among its children, or SpaceOut()
	// divides by zero
	root->AddChild(new os::VLayoutSpacer("bottom"));

	insertNode(root);

	if( GetWindow() != NULL )
		GetWindow()->SetDefaultButton(m_pcDefault);
}

void ButtonLayoutView::HandleMessage(os::Message* pcMessage) {
	switch( pcMessage->GetCode() )
	{
		case M_RADIO_BUTTON:
		{
			// Button's radio mode doesn't switch the others off: do it here
			// "source" is the os::Invoker that sent it
			void* pSource = NULL;
			pcMessage->FindPointer("source", &pSource);
			for( size_t i = 0; i < m_cRadios.size(); ++i )
			{
				if( static_cast<os::Invoker*>(m_cRadios[i]) != pSource && m_cRadios[i]->GetValue().AsBool() )
					m_cRadios[i]->SetValue(false, false);
			}
			break;
		}
		default:
			BaseView::HandleMessage(pcMessage);
			break;
	}
}

void ButtonLayoutView::alignmentChanged(os::alignment alignment) {

	//FIXME: Fix alignment in os::Button, images will be part of the button too so no need for two classes
	//button_1->SetTextAlignment();

	printf("alignmentChanged: %d x %d\n", alignment,os::ImageButton::IB_TEXT_TOP);

	//FIXME: This is sad, they should be identical without the need to use a specific enum
	switch(alignment){
		case os::ALIGN_LEFT: {
			button_2->SetTextPosition(os::ImageButton::IB_TEXT_LEFT);
			break;
		}
		case os::ALIGN_RIGHT: {
			button_2->SetTextPosition(os::ImageButton::IB_TEXT_RIGHT);
			break;
		}
		case os::ALIGN_TOP: {
			button_2->SetTextPosition(os::ImageButton::IB_TEXT_TOP);
			break;
		}
		case os::ALIGN_BOTTOM: {
			button_2->SetTextPosition(os::ImageButton::IB_TEXT_BOTTOM);
			break;
		}

		case os::ALIGN_CENTER:
		default:
			if (alignment & os::ALIGN_CENTER){
				printf("Button: alignmentChanged -> Center not implemented\n");
			}
			button_2->SetTextPosition(os::ImageButton::IB_TEXT_LEFT);
	}
}

void ButtonLayoutView::stateChanged(uint32 nState){
	switch (nState){
		case os::DISABLED:{
			button_2->SetEnable(false);
			for( size_t i = 0; i < m_cButtons.size(); ++i )
				m_cButtons[i]->SetEnable(false);
			break;
		}
		case os::ACTIVE:{
			printf("Button: SetState -> ACTIVE not implemented\n");
			break;
		}
		case os::HOVERED:{
			printf("Button: SetState -> HOVERED not implemented\n");
			break;
		}

		case os::NORMAL:
		default:{
			button_2->SetEnable(true);
			for( size_t i = 0; i < m_cButtons.size(); ++i )
				m_cButtons[i]->SetEnable(true);
		}
	}
}


void ButtonLayoutView::styleChanged(struct Style s){

}

void ButtonLayoutView::reset(os::alignment alignment,os::state state){
	alignmentChanged(alignment);
	stateChanged(state);
}
