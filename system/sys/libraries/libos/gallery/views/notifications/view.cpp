#include <stdio.h>
#include "view.h"
#include "../../common.h"

#include <gui/window.h>
#include <util/looper.h>
#include <graphics/svgimage.h>

#include <memory>
#include <string.h>

namespace
{

/* The OSD's icons: 24 x 24 outlines, drawn in the text colour */
const char* const SVG_VOLUME =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#000' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>"
	"<path d='M11 5 6 9H3v6h3l5 4z'/><path d='M15.5 8.5a5 5 0 0 1 0 7'/><path d='M18.5 5.5a9.5 9.5 0 0 1 0 13'/></svg>";
const char* const SVG_MUTE =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#000' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>"
	"<path d='M11 5 6 9H3v6h3l5 4z'/><path d='M16 9l6 6'/><path d='M22 9l-6 6'/></svg>";
const char* const SVG_BRIGHTNESS =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#000' stroke-width='1.8' stroke-linecap='round'>"
	"<circle cx='12' cy='12' r='4'/><path d='M12 2v2M12 20v2M2 12h2M20 12h2M4.9 4.9l1.4 1.4M17.7 17.7l1.4 1.4M4.9 19.1l1.4-1.4M17.7 6.3l1.4-1.4'/></svg>";
const char* const SVG_CAPS =
	"<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='#000' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round'>"
	"<path d='M12 3 3 12h5v5h8v-5h5z'/><path d='M8 21h8'/></svg>";

std::shared_ptr<graphics::SVGImage> svg(const char* pzData)
{
	graphics::SVGImage* pcImage = graphics::SVGImage::FromData(pzData, strlen(pzData));
	if (pcImage == NULL)
		return std::shared_ptr<graphics::SVGImage>();
	return std::shared_ptr<graphics::SVGImage>(pcImage, [](graphics::SVGImage* p) { p->Release(); });
}

const char* const g_apzKind[] = { "Info", "Success", "Warning", "Error" };
const char* const g_apzTitle[] = { "Update available", "Backup finished", "Disk almost full", "Couldn't connect" };
const char* const g_apzBody[] = {
	"Pyro 0.9 is ready to install. It brings the new controls, toasts and a faster file manager.",
	"Your home folder was copied to the backup volume.",
	"Only 1.2 GB is left on /boot. Empty the trash or move some files to make room.",
	"The server at mirror.pyro-os.org did not answer. Check the network and try again in a moment; this body is long, so it stops after three lines with an ellipsis instead of growing."
};

const char* const g_apzCorner[] = { "Top right", "Top left", "Bottom right", "Bottom left" };

const char* reason_name(os::ToastStack::DismissReason e)
{
	switch (e) {
		case os::ToastStack::TIMEOUT: return "timed out";
		case os::ToastStack::USER: return "closed by the user";
		default: return "dismissed by the program";
	}
}

}

NotificationsLayoutView::NotificationsLayoutView(const os::Rect& cFrame) : BaseView(cFrame){
	m_pcStatus = NULL;
	m_nProgressToast = 0;
	m_vProgress = 0.0f;
	m_nProgressTimer = -1;
	m_vVolume = 0.5f;
	m_vBrightness = 0.7f;
	m_bMuted = false;
	m_bCapsLock = false;
	m_nCount = 0;
}

NotificationsLayoutView::~NotificationsLayoutView(){
	for (size_t i = 0; i < m_cHandlers.size(); ++i)
		os::ToastStack::Get()->remove_handler(m_cHandlers[i]);
	if (m_nProgressTimer >= 0 && GetLooper() != NULL)
		GetLooper()->RemoveTimer(m_nProgressTimer);
}

os::HLayoutNode* NotificationsLayoutView::_AddRow(os::VLayoutNode* pcRoot, const char* pzName, const char* pzTitle) {
	os::HLayoutNode* pcRow = new os::HLayoutNode(pzName, 0.0f);
	pcRow->SetBorders(os::Rect(0, 6, 0, 6));
	os::StringView* pcTitle = new os::StringView(os::Rect(), os::String(pzName) + "_title", pzTitle);
	pcTitle->SetMinPreferredSize(14, 1);
	pcRow->AddChild(pcTitle, 0.0f);
	pcRoot->AddChild(pcRow);
	return pcRow;
}

os::Button* NotificationsLayoutView::_AddButton(os::HLayoutNode* pcRow, const char* pzName, const char* pzLabel) {
	os::Button* pcButton = new os::Button(os::Rect(), pzName, pzLabel, new os::Message());
	pcRow->AddChild(pcButton, 0.0f);
	pcRow->AddChild(new os::HLayoutSpacer("", 8.0f, 8.0f));
	m_cButtons.push_back(pcButton);
	return pcButton;
}

/* The stack's handlers run on its own thread: lock the window to write */
void NotificationsLayoutView::_Status(const os::String& cText) {
	os::Window* pcWindow = GetWindow();
	if (pcWindow == NULL || m_pcStatus == NULL)
		return;
	if (pcWindow->Lock() != 0)
		return;
	m_pcStatus->SetString(cText);
	pcWindow->Unlock();
}

void NotificationsLayoutView::layout(){
	os::ToastStack* pcStack = os::ToastStack::Get();
	os::VLayoutNode* root = new os::VLayoutNode("notifications_root");
	root->SetVAlignment(os::ALIGN_TOP);

	// One of each kind
	os::HLayoutNode* pcKinds = _AddRow(root, "kinds", "Toasts");
	for (int i = 0; i < 4; ++i) {
		os::Button* pcButton = _AddButton(pcKinds, g_apzKind[i], g_apzKind[i]);
		pcButton->on_click([this, i]() {
			os::ToastInfo s;
			s.eKind = os::ToastInfo::Kind(i);
			s.cTitle = g_apzTitle[i];
			s.cBody = g_apzBody[i];
			s.cTimestamp = "now";
			os::ToastStack::Get()->Show(s);
		});
	}
	pcKinds->AddChild(new os::HLayoutSpacer(""));

	// Buttons, progress, one that stays, six at once
	os::HLayoutNode* pcMore = _AddRow(root, "more", "");
	os::Button* pcActions = _AddButton(pcMore, "actions", "With actions");
	pcActions->on_click([]() {
		os::ToastInfo s;
		s.cTitle = "Meeting in 5 minutes";
		s.cBody = "Design review, room 2";
		s.cTimestamp = "12:55";
		s.cActions = { "Join", "Snooze" };
		s.nTimeout = 10000;
		os::ToastStack::Get()->Show(s);
	});
	os::Button* pcProgress = _AddButton(pcMore, "progress", "Progress");
	pcProgress->on_click([this]() { _Progress(); });
	os::Button* pcSticky = _AddButton(pcMore, "sticky", "Sticky");
	pcSticky->on_click([]() {
		os::ToastInfo s;
		s.eKind = os::ToastInfo::WARNING;
		s.cTitle = "Battery low";
		s.cBody = "This one stays until you close it or drag it away.";
		s.nTimeout = 0;
		os::ToastStack::Get()->Show(s);
	});
	os::Button* pcSix = _AddButton(pcMore, "six", "Six at once");
	pcSix->on_click([this]() {
		for (int i = 0; i < 6; ++i) {
			os::ToastInfo s;
			s.eKind = os::ToastInfo::Kind(i % 4);
			char z[64];
			sprintf(z, "Toast %d", ++m_nCount);
			s.cTitle = z;
			s.cBody = i < 4 ? "Four are shown at once; the rest wait their turn." : "Queued until one of the others goes.";
			os::ToastStack::Get()->Show(s);
		}
	});
	os::Button* pcAll = _AddButton(pcMore, "dismiss_all", "Dismiss all");
	pcAll->on_click([]() { os::ToastStack::Get()->DismissAll(); });
	pcMore->AddChild(new os::HLayoutSpacer(""));

	// The corner they stack in
	os::HLayoutNode* pcCorner = _AddRow(root, "corner", "Corner");
	for (int i = 0; i < 4; ++i) {
		os::Button* pcButton = _AddButton(pcCorner, g_apzCorner[i], g_apzCorner[i]);
		pcButton->on_click([i]() { os::ToastStack::Get()->SetCorner(os::ToastStack::Corner(i)); });
	}
	pcCorner->AddChild(new os::HLayoutSpacer(""));

	// The on-screen display
	os::HLayoutNode* pcOSD = _AddRow(root, "osd", "OSD");
	os::Button* pcUp = _AddButton(pcOSD, "volume_up", "Volume up");
	pcUp->on_click([this]() { _Volume(0.1f); });
	os::Button* pcDown = _AddButton(pcOSD, "volume_down", "Volume down");
	pcDown->on_click([this]() { _Volume(-0.1f); });
	os::Button* pcBright = _AddButton(pcOSD, "brightness", "Brightness");
	pcBright->on_click([this]() {
		m_vBrightness += 0.125f;
		if (m_vBrightness > 1.01f)
			m_vBrightness = 0.0f;
		os::OSDInfo s;
		s.cKind = "brightness";
		s.pcSVG = svg(SVG_BRIGHTNESS);
		s.cTitle = "Brightness";
		s.vLevel = m_vBrightness;
		s.nSegments = 8;
		os::OSD::Get()->Show(s);
	});
	os::Button* pcMute = _AddButton(pcOSD, "mute", "Mute");
	pcMute->on_click([this]() {
		m_bMuted = !m_bMuted;
		os::OSDInfo s;
		s.cKind = "volume";
		s.pcSVG = svg(m_bMuted ? SVG_MUTE : SVG_VOLUME);
		s.cTitle = m_bMuted ? "Muted" : "Volume";
		s.vLevel = m_bMuted ? 0.0f : m_vVolume;
		os::OSD::Get()->Show(s);
	});
	os::Button* pcCaps = _AddButton(pcOSD, "caps", "Caps Lock");
	pcCaps->on_click([this]() {
		m_bCapsLock = !m_bCapsLock;
		os::OSDInfo s;
		s.cKind = "capslock";
		s.pcSVG = svg(SVG_CAPS);
		s.cText = m_bCapsLock ? "Caps Lock on" : "Caps Lock off";
		os::OSD::Get()->Show(s);
	});
	pcOSD->AddChild(new os::HLayoutSpacer(""));

	// What the handlers said
	os::HLayoutNode* pcEvents = _AddRow(root, "events", "Events");
	m_pcStatus = new os::StringView(os::Rect(), "status", "Click a toast, a button on one, or close it");
	pcEvents->AddChild(m_pcStatus, 1.0f);
	root->AddChild(new os::VLayoutSpacer(""));

	m_cHandlers.push_back(pcStack->on_action([this](int nId, int nAction) {
		char z[80];
		sprintf(z, "Toast %d: button %d", nId, nAction);
		_Status(z);
	}));
	m_cHandlers.push_back(pcStack->on_clicked([this](int nId) {
		char z[80];
		sprintf(z, "Toast %d: clicked", nId);
		_Status(z);
	}));
	m_cHandlers.push_back(pcStack->on_dismissed([this](int nId, os::ToastStack::DismissReason e) {
		char z[80];
		sprintf(z, "Toast %d: %s", nId, reason_name(e));
		_Status(z);
	}));

	insertNode(root);
}

/* A download: the bar fills on a timer, then the toast turns to success */
void NotificationsLayoutView::_Progress() {
	if (m_nProgressTimer >= 0)
		return;
	os::ToastInfo s;
	s.cTitle = "Downloading pyro-0.9.iso";
	s.cBody = "0 of 640 MB";
	s.vProgress = 0.0f;
	s.nTimeout = 0;
	s.cActions = { "Cancel" };
	m_vProgress = 0.0f;
	m_nProgressToast = os::ToastStack::Get()->Show(s);
	m_nProgressTimer = GetLooper()->AddTimer(this, 250000LL, false, [this]() {
		os::ToastStack* pcStack = os::ToastStack::Get();
		m_vProgress += 0.05f;
		if (!pcStack->IsShown(m_nProgressToast) || m_vProgress >= 1.0f) {
			GetLooper()->RemoveTimer(m_nProgressTimer);
			m_nProgressTimer = -1;
			if (pcStack->IsShown(m_nProgressToast)) {
				os::ToastInfo d;
				d.eKind = os::ToastInfo::SUCCESS;
				d.cTitle = "Download finished";
				d.cBody = "pyro-0.9.iso is in your Downloads folder.";
				d.cActions = { "Open" };
				pcStack->Update(m_nProgressToast, d);
			}
			return;
		}
		os::ToastInfo u;
		u.cTitle = "Downloading pyro-0.9.iso";
		char z[64];
		sprintf(z, "%d of 640 MB", int(m_vProgress * 640));
		u.cBody = z;
		u.vProgress = m_vProgress;
		u.nTimeout = 0;
		u.cActions = { "Cancel" };
		pcStack->Update(m_nProgressToast, u);
	});
}

void NotificationsLayoutView::_Volume(float vDelta) {
	m_bMuted = false;
	m_vVolume = std::max(0.0f, std::min(1.0f, m_vVolume + vDelta));
	os::OSDInfo s;
	s.cKind = "volume";
	s.pcSVG = svg(SVG_VOLUME);
	s.cTitle = "Volume";
	s.vLevel = m_vVolume;
	s.nSegments = 0;
	os::OSD::Get()->Show(s);
}

void NotificationsLayoutView::alignmentChanged(os::alignment) {
}

void NotificationsLayoutView::stateChanged(uint32 nState){
	for (size_t i = 0; i < m_cButtons.size(); ++i)
		m_cButtons[i]->SetEnable(nState != os::DISABLED);
}

void NotificationsLayoutView::styleChanged(struct Style s){
}

void NotificationsLayoutView::reset(os::alignment alignment, os::state state){
	alignmentChanged(alignment);
	stateChanged(state);
}
