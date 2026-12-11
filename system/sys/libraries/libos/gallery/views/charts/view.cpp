#include "view.h"

#include <gui/layoutview.h>
#include <gui/window.h>
#include <graphics/controllook.h>
#include <graphics/graphics.h>
#include <graphics/fillstyle.h>
#include <graphics/penstyle.h>
#include <atheos/sysinfo.h>
#include <atheos/time.h>

#include <math.h>
#include <stdio.h>
#include <algorithm>

using namespace os;

// ---------------------------------------------------------------------------
// The profile the mock shows: a recorded run of 12 s in three phases
// ---------------------------------------------------------------------------

static const double RUN_SECONDS = 12.0;
static const int SAMPLES = 600;		// One every 20 ms
static const double PHASE_END[3] = { 3.0, 8.0, 12.0 };	// Starting up, animating, scrolling

struct CallSite {
	int nDepth;
	const char* pzSymbol;
	double avSelf[3];	// Milliseconds of its own per second, in each phase
};

static const CallSite g_asCalls[] = {
	{ 0, "main", { 1, 0, 0 } },
	{ 1, "os::Application::Run()", { 2, 1, 1 } },
	{ 2, "os::Looper::_Loop()", { 6, 8, 7 } },
	{ 3, "os::Window::DispatchMessage()", { 9, 12, 10 } },
	{ 4, "os::View::_Paint()", { 6, 14, 11 } },
	{ 5, "os::ChartView::Paint()", { 4, 48, 22 } },
	{ 6, "graphics::Graphics::DrawShape()", { 3, 96, 41 } },
	{ 6, "graphics::TextLayout::Layout()", { 22, 31, 18 } },
	{ 5, "os::GaugeView::Paint()", { 3, 37, 6 } },
	{ 5, "os::ItemList::Paint()", { 12, 9, 88 } },
	{ 6, "os::ItemDelegate::DrawItem()", { 9, 7, 71 } },
	{ 4, "os::LayoutView::Layout()", { 118, 4, 9 } },
	{ 5, "os::LayoutNode::GetPreferredSize()", { 64, 2, 3 } },
	{ 4, "os::View::_DeliverMouseMove()", { 2, 6, 24 } },
	{ 3, "os::Animator::Tick()", { 0, 41, 3 } },
	{ 4, "os::Animation::Evaluate()", { 0, 22, 1 } },
	{ 1, "graphics::FontCache::Load()", { 140, 2, 1 } },
	{ 2, "FT_Load_Glyph", { 96, 1, 1 } },
};
static const int CALLS = sizeof(g_asCalls) / sizeof(g_asCalls[0]);

// Seconds of the range [vStart, vEnd] in each phase
static void phase_overlap(double vStart, double vEnd, double avSeconds[3]) {
	double vFrom = 0.0;
	for (int p = 0; p < 3; p++) {
		avSeconds[p] = std::max(0.0, std::min(vEnd, PHASE_END[p]) - std::max(vStart, vFrom));
		vFrom = PHASE_END[p];
	}
}

static double noise(unsigned& nSeed) {
	nSeed = nSeed * 1103515245u + 12345u;
	return double((nSeed >> 16) & 0x7fff) / 32767.0;
}

// ---------------------------------------------------------------------------
// The call tree's weight cell: the time, and a bar for its share
// ---------------------------------------------------------------------------

class CallTreeDelegate : public os::ItemDelegate {
public:
	void DrawItem(graphics::Graphics& g, os::ItemList* pcList, const os::Rect& cRect, os::ItemIndex nIndex,
		      const os::ItemData& sItem, uint32 nState) {
		if (sItem.eKind != os::ItemData::ROW || sItem.cCells.empty() || sItem.pUserData == NULL) {
			os::ItemDelegate::DrawItem(g, pcList, cRect, nIndex, sItem, nState);
			return;
		}
		// Everything but the weight as usual
		os::ItemData sOthers = sItem;
		const os::String cWeight = sOthers.cCells[0];
		sOthers.cCells[0] = "";
		os::ItemDelegate::DrawItem(g, pcList, cRect, nIndex, sOthers, nState);

		os::Rect cCell = pcList->GetCellRect(nIndex, 1);
		cCell.top = cRect.top + 5.0f;
		cCell.bottom = cRect.bottom - 5.0f;
		cCell.left += 8.0f;
		cCell.right = std::min(cCell.right, cRect.right) - 8.0f;
		if (cCell.Width() < 20.0f)
			return;
		const double vShare = *(const double*)sItem.pUserData;
		const bool bSelected = (nState & graphics::ControlLook::STATE_SELECTED) != 0;
		graphics::Colour cBar = bSelected ? graphics::Colour(graphics::Colour::COL_SELECTION_TEXT) : graphics::Colour(graphics::Colour::COL_SELECTION);
		graphics::Colour cText = bSelected ? graphics::Colour(graphics::Colour::COL_SELECTION_TEXT) : graphics::Colour(graphics::Colour::COL_TEXT);

		// The bar: the left part of the cell, the time right of it, both
		// blended over the row
		graphics::eOperator eOld = g.GetOperator();
		g.SetOperator(graphics::OPERATOR_OVER);
		const float vBarWidth = floor((cCell.Width() + 1.0f) * 0.55f);
		os::Rect cTrack(cCell.left, cCell.top, cCell.left + vBarWidth - 1.0f, cCell.bottom);
		graphics::FillStyleSolid cTrackFill(graphics::Colour(cBar.m_nRed, cBar.m_nGreen, cBar.m_nBlue, 0.14));
		g.SetFillStyle(cTrackFill);
		g.FillRoundRectangle(cTrack, 3);
		if (vShare > 0.0) {
			os::Rect cFill = cTrack;
			cFill.right = cTrack.left + std::max(3.0f, float(vShare / 100.0 * (cTrack.Width() + 1.0f))) - 1.0f;
			graphics::FillStyleSolid cBarFill(graphics::Colour(cBar.m_nRed, cBar.m_nGreen, cBar.m_nBlue, 0.75));
			g.SetFillStyle(cBarFill);
			g.FillRoundRectangle(cFill, 3);
		}
		graphics::PenStyle cPen(cText);
		g.SetPen(cPen);
		char z[32];
		snprintf(z, sizeof(z), "%.1f%%", vShare);
		g.DrawText(os::Rect(cTrack.left + 6.0f, cRect.top, cTrack.right, cRect.bottom), z, graphics::TEXTLAYOUT_ALIGN_LEFT, false,
			   graphics::TEXTLAYOUT_ALIGN_MIDDLE);
		g.DrawText(os::Rect(cTrack.right + 6.0f, cRect.top, cCell.right, cRect.bottom), cWeight, graphics::TEXTLAYOUT_ALIGN_RIGHT, false,
			   graphics::TEXTLAYOUT_ALIGN_MIDDLE);
		g.SetOperator(eOld);
	}
};

// ---------------------------------------------------------------------------

ChartsLayoutView::ChartsLayoutView(const os::Rect& cFrame)
	: BaseView(cFrame), m_pcCPU(NULL), m_pcCPUGauge(NULL), m_pcTemperature(NULL), m_pcMemory(NULL), m_pcDisk(NULL), m_pcNetwork(NULL),
	  m_nTimer(-1), m_nLastTime(0), m_nLastActive(0), m_vAverage(0.0), m_vTemperature(52.0), m_vDisk(30.0), m_vNetwork(12.0),
	  m_nSeed(7), m_pcTimeline(NULL), m_pcRange(NULL), m_pcCalls(NULL), m_pcTree(NULL), m_pcDelegate(NULL) {
}

ChartsLayoutView::~ChartsLayoutView() {
	if (m_pcCalls != NULL)
		m_pcCalls->SetModel(NULL);
	delete m_pcTree;
	delete m_pcDelegate;
}

void ChartsLayoutView::DetachedFromWindow() {
	if (m_nTimer >= 0 && GetLooper() != NULL)
		GetLooper()->RemoveTimer(m_nTimer);
	m_nTimer = -1;
	BaseView::DetachedFromWindow();
}

void ChartsLayoutView::layout() {
	os::VLayoutNode* root = new os::VLayoutNode("charts_root");
	os::TabView* pcTabs = new os::TabView(os::Rect(), "charts_tabs");
	pcTabs->AppendTab("Monitor", _Monitor());
	pcTabs->AppendTab("Profiler", _Profiler());
	os::LayoutNode* pcNode = root->AddChild(pcTabs, 1.0f);
	pcNode->ExtendMinSize(os::Point(820, 470));
	insertNode(root);

	// A sample a second
	_Tick();
	if (GetLooper() != NULL)
		m_nTimer = GetLooper()->AddTimer(this, 1000000, false, [this]() { _Tick(); });
}

// --- Monitor -----------------------------------------------------------------

// A dial its size and no bigger: the room left goes to the sparklines
static void dial(os::HLayoutNode* pcRow, os::View* pcView, float vSize) {
	os::LayoutNode* pcNode = pcRow->AddChild(pcView, 0.0f);
	pcNode->ExtendMinSize(os::Point(vSize, vSize));
	pcNode->LimitMaxSize(os::Point(vSize, vSize));
	pcNode->SetBorders(os::Rect(2, 0, 2, 0));
}

os::View* ChartsLayoutView::_Monitor() {
	os::LayoutView* pcView = new os::LayoutView(os::Rect(), "monitor");
	os::VLayoutNode* pcRoot = new os::VLayoutNode("monitor_root");
	pcRoot->SetBorders(os::Rect(8, 8, 8, 8));

	// The CPU over the last minute: the kernel's busy time, and its average
	m_pcCPU = new os::ChartView(os::Rect(), "cpu_chart");
	m_pcCPU->SetTitle("CPU");
	m_pcCPU->SetCapacity(60);
	m_pcCPU->SetSampleInterval(1.0);
	m_pcCPU->SetRange(0, 100);
	m_pcCPU->SetUnits("%");
	m_pcCPU->SetFooter(true);
	m_pcCPU->AddSeries("Busy", true);
	m_pcCPU->AddSeries("Average (10 s)", false);
	os::LayoutNode* pcChart = pcRoot->AddChild(m_pcCPU, 1.0f);
	pcChart->ExtendMinSize(os::Point(400, 190));

	// Dials: two with needles, three rings
	os::HLayoutNode* pcDials = new os::HLayoutNode("dials", 0.0f);
	pcDials->SetBorders(os::Rect(0, 8, 0, 0));
	pcDials->ExtendMinSize(os::Point(0, 140));

	m_pcCPUGauge = new os::GaugeView(os::Rect(), "cpu_gauge");
	m_pcCPUGauge->SetRange(0, 100);
	m_pcCPUGauge->SetTicks(20, 3);
	m_pcCPUGauge->AddBand(70, 90, graphics::ControlLook::Get()->GetLevelColour(m_pcCPUGauge, 1));
	m_pcCPUGauge->AddBand(90, 100, graphics::ControlLook::Get()->GetLevelColour(m_pcCPUGauge, 2));
	m_pcCPUGauge->SetUnits("%");
	m_pcCPUGauge->SetCaption("CPU");
	dial(pcDials, m_pcCPUGauge, 136);

	m_pcTemperature = new os::GaugeView(os::Rect(), "temperature");
	m_pcTemperature->SetRange(20, 100);
	m_pcTemperature->SetTicks(10, 1);
	m_pcTemperature->SetAngles(-120, 120);
	m_pcTemperature->AddBand(20, 45, graphics::Colour(0.26, 0.55, 0.92));
	m_pcTemperature->AddBand(45, 75, graphics::ControlLook::Get()->GetLevelColour(m_pcTemperature, 0));
	m_pcTemperature->AddBand(75, 90, graphics::ControlLook::Get()->GetLevelColour(m_pcTemperature, 1));
	m_pcTemperature->AddBand(90, 100, graphics::ControlLook::Get()->GetLevelColour(m_pcTemperature, 2));
	m_pcTemperature->SetUnits(" °C");
	m_pcTemperature->SetCaption("Temperature (demo)");
	dial(pcDials, m_pcTemperature, 136);

	m_pcMemory = new os::RingGauge(os::Rect(), "memory");
	m_pcMemory->SetUnits("%");
	m_pcMemory->SetCaption("Memory");
	m_pcMemory->SetThresholds(70, 90);
	dial(pcDials, m_pcMemory, 106);

	m_pcDisk = new os::RingGauge(os::Rect(), "disk");
	m_pcDisk->SetAngles(-135, 270);
	m_pcDisk->SetUnits(" MB/s");
	m_pcDisk->SetCaption("Disk (demo)");
	m_pcDisk->SetNeedle(true);
	m_pcDisk->SetColour(graphics::ControlLook::Get()->GetChartColour(m_pcDisk, 3));
	m_pcDisk->SetRange(0, 120);
	dial(pcDials, m_pcDisk, 106);

	m_pcNetwork = new os::RingGauge(os::Rect(), "network");
	m_pcNetwork->SetThickness(7);
	m_pcNetwork->SetUnits(" Mb/s");
	m_pcNetwork->SetCaption("Network (demo)");
	m_pcNetwork->SetColour(graphics::ControlLook::Get()->GetChartColour(m_pcNetwork, 4));
	m_pcNetwork->SetDecimals(1);
	m_pcNetwork->SetRange(0, 40);
	dial(pcDials, m_pcNetwork, 106);

	// Sparklines: the same numbers, small
	os::VLayoutNode* pcSparks = new os::VLayoutNode("sparks");
	const char* apzNames[] = { "CPU", "Memory", "Disk", "Network" };
	for (int i = 0; i < 4; i++) {
		os::HLayoutNode* pcRow = new os::HLayoutNode("spark_row", 0.0f);
		pcRow->SetBorders(os::Rect(0, 4, 0, 4));
		os::StringView* pcName = new os::StringView(os::Rect(), "spark_name", apzNames[i]);
		pcRow->AddChild(pcName, 0.0f)->ExtendMinSize(os::Point(58, 0));
		os::ChartView* pcSpark = new os::ChartView(os::Rect(), "spark");
		pcSpark->SetSparkline(true);
		pcSpark->SetCapacity(60);
		pcSpark->AddSeries(apzNames[i], graphics::ControlLook::Get()->GetChartColour(pcSpark, i == 0 ? 0 : i + 1), true);
		pcRow->AddChild(pcSpark, 1.0f)->ExtendMinSize(os::Point(64, 24));
		os::StringView* pcValue = new os::StringView(os::Rect(), "spark_value", "");
		pcValue->SetAlignment(os::ALIGN_RIGHT);
		pcRow->AddChild(pcValue, 0.0f)->ExtendMinSize(os::Point(66, 0));
		pcSparks->AddChild(pcRow);
		m_cSparks.push_back(pcSpark);
		m_cSparkValues.push_back(pcValue);
	}
	pcSparks->SetWeight(1.0f);
	pcSparks->SetBorders(os::Rect(10, 0, 0, 0));
	pcDials->AddChild(pcSparks);
	pcRoot->AddChild(pcDials);

	pcView->SetRoot(pcRoot);
	return pcView;
}

void ChartsLayoutView::_Tick() {
	if (m_pcCPU == NULL)
		return;
	// The kernel's busy time since the last sample, and its memory
	double vBusy = 0.0, vMemory = 0.0;
	system_info sInfo;
	if (get_system_info(&sInfo) == 0) {
		bigtime_t nActive = 0;
		for (int i = 0; i < sInfo.nCPUCount; i++)
			nActive += sInfo.asCPUInfo[i].nActiveTime;
		const bigtime_t nNow = get_system_time();
		if (m_nLastTime != 0 && nNow > m_nLastTime)
			vBusy = std::max(0.0, std::min(100.0, 100.0 * double(nActive - m_nLastActive) / double(nNow - m_nLastTime) / std::max(1, sInfo.nCPUCount)));
		m_nLastTime = nNow;
		m_nLastActive = nActive;
		if (sInfo.nMaxPages > 0)
			vMemory = 100.0 * double(sInfo.nMaxPages - sInfo.nFreePages) / double(sInfo.nMaxPages);
	}
	m_vAverage += (vBusy - m_vAverage) * 0.1;	// About ten seconds
	// The made-up ones wander
	m_vTemperature = std::max(35.0, std::min(95.0, m_vTemperature + (noise(m_nSeed) - 0.5) * 4.0 + (vBusy - 30.0) * 0.02));
	m_vDisk = std::max(0.0, std::min(120.0, m_vDisk + (noise(m_nSeed) - 0.5) * 30.0));
	m_vNetwork = std::max(0.0, std::min(40.0, m_vNetwork * 0.8 + noise(m_nSeed) * 9.0));

	m_pcCPU->AddSamples({ vBusy, m_vAverage });
	m_pcCPUGauge->SetValue(vBusy);
	m_pcTemperature->SetValue(m_vTemperature);
	m_pcMemory->SetValue(vMemory);
	m_pcDisk->SetValue(m_vDisk);
	m_pcNetwork->SetValue(m_vNetwork);
	const double avValues[] = { vBusy, vMemory, m_vDisk, m_vNetwork };
	const char* apzFormats[] = { "%.0f%%", "%.0f%%", "%.0f MB/s", "%.1f Mb/s" };
	for (int i = 0; i < 4; i++) {
		m_cSparks[i]->AddSample(0, avValues[i]);
		char z[32];
		snprintf(z, sizeof(z), apzFormats[i], avValues[i]);
		m_cSparkValues[i]->SetString(z);
	}
}

// --- Profiler ----------------------------------------------------------------

os::View* ChartsLayoutView::_Profiler() {
	os::LayoutView* pcView = new os::LayoutView(os::Rect(), "profiler");
	os::VLayoutNode* pcRoot = new os::VLayoutNode("profiler_root");
	pcRoot->SetBorders(os::Rect(8, 8, 8, 8));

	// The threads of a recorded run, a sample every 20 ms
	m_pcTimeline = new os::TimelineView(os::Rect(), "timeline");
	m_pcTimeline->SetDuration(RUN_SECONDS);
	m_pcTimeline->SetTrackHeight(30);
	unsigned nSeed = 42;
	const char* apzTracks[] = { "Main thread", "Animator", "Font cache", "appserver", "Disk I/O" };
	std::vector<std::vector<double> > cData(5, std::vector<double>(SAMPLES, 0.0));
	for (int i = 0; i < SAMPLES; i++) {
		const double t = RUN_SECONDS * i / SAMPLES;
		const int nPhase = t < PHASE_END[0] ? 0 : t < PHASE_END[1] ? 1 : 2;
		const double r = noise(nSeed);
		cData[0][i] = (nPhase == 0 ? 0.75 : nPhase == 1 ? 0.6 : 0.35) + r * 0.3 + (nPhase == 2 && (i / 15) % 3 == 0 ? 0.35 : 0.0);
		cData[1][i] = nPhase == 1 ? 0.5 + 0.4 * fabs(sin(i * 0.6)) : (nPhase == 2 && r > 0.85 ? 0.3 : 0.0);
		cData[2][i] = nPhase == 0 ? std::max(0.0, 0.9 - t * 0.25 + r * 0.2) : (r > 0.97 ? 0.4 : 0.0);
		cData[3][i] = cData[0][i] * 0.5 + noise(nSeed) * 0.2;
		cData[4][i] = (nPhase == 0 && r > 0.55) || r > 0.96 ? 0.3 + noise(nSeed) * 0.7 : 0.0;
	}
	for (int k = 0; k < 5; k++) {
		const int nTrack = m_pcTimeline->AddTrack(apzTracks[k]);
		m_pcTimeline->SetTrackData(nTrack, cData[k]);
		m_pcTimeline->SetTrackMax(nTrack, 1.2);
	}
	m_pcTimeline->on_range_selected([this](double vStart, double vEnd) { _Weigh(vStart, vEnd); });
	pcRoot->AddChild(m_pcTimeline, 0.0f)->ExtendMinSize(os::Point(600, 24 + 30 * 5 + 2));

	m_pcRange = new os::StringView(os::Rect(), "range", "");
	os::HLayoutNode* pcRangeRow = new os::HLayoutNode("range_row", 0.0f);
	pcRangeRow->SetBorders(os::Rect(0, 6, 0, 6));
	pcRangeRow->AddChild(m_pcRange);
	pcRoot->AddChild(pcRangeRow);

	// The call tree of the selection
	m_pcTree = new os::TreeItemModel();
	m_cPercent.resize(CALLS, 0.0);
	std::vector<os::TreeItemModel::Node*> cParents;
	for (int i = 0; i < CALLS; i++) {
		cParents.resize(g_asCalls[i].nDepth);
		os::ItemData sItem;
		sItem.cTitle = g_asCalls[i].pzSymbol;
		sItem.cCells.push_back("");
		sItem.cCells.push_back("");
		sItem.pUserData = &m_cPercent[i];
		const bool bParent = i + 1 < CALLS && g_asCalls[i + 1].nDepth > g_asCalls[i].nDepth;
		os::TreeItemModel::Node* pcNode = m_pcTree->AddNode(cParents.empty() ? NULL : cParents.back(), sItem, bParent);
		m_cNodes.push_back(pcNode);
		cParents.push_back(pcNode);
	}
	m_pcTree->ExpandAll();
	m_pcDelegate = new CallTreeDelegate;
	m_pcCalls = new os::ItemList(os::Rect(), "calls", m_pcTree);
	m_pcCalls->SetDelegate(m_pcDelegate);
	m_pcCalls->AddColumn("Symbol", 400, graphics::TEXTLAYOUT_ALIGN_LEFT);
	m_pcCalls->AddColumn("Weight", 250, graphics::TEXTLAYOUT_ALIGN_RIGHT);
	m_pcCalls->AddColumn("Self", 90, graphics::TEXTLAYOUT_ALIGN_RIGHT);
	pcRoot->AddChild(m_pcCalls, 1.0f)->ExtendMinSize(os::Point(600, 150));
	_Weigh(0.0, RUN_SECONDS);

	pcView->SetRoot(pcRoot);
	return pcView;
}

/* The call tree's times for the range: each site's self time in each
   phase the range covers, and every caller's weight its own plus its
   callees' */
void ChartsLayoutView::_Weigh(double vStart, double vEnd) {
	double avSeconds[3];
	phase_overlap(vStart, vEnd, avSeconds);
	std::vector<double> cSelf(CALLS), cWeight(CALLS);
	for (int i = 0; i < CALLS; i++) {
		cSelf[i] = 0.0;
		for (int p = 0; p < 3; p++)
			cSelf[i] += g_asCalls[i].avSelf[p] * avSeconds[p];
	}
	for (int i = CALLS - 1; i >= 0; i--) {
		cWeight[i] = cSelf[i];
		for (int j = i + 1; j < CALLS && g_asCalls[j].nDepth > g_asCalls[i].nDepth; j++)
			if (g_asCalls[j].nDepth == g_asCalls[i].nDepth + 1)
				cWeight[i] += cWeight[j];
	}
	const double vTotal = std::max(1e-9, cWeight[0]);
	m_pcTree->BeginUpdate();
	for (int i = 0; i < CALLS; i++) {
		os::ItemData sItem = m_pcTree->GetData(m_cNodes[i]);
		char z[32];
		snprintf(z, sizeof(z), "%.0f ms", cWeight[i]);
		sItem.cCells[0] = z;
		snprintf(z, sizeof(z), "%.0f ms", cSelf[i]);
		sItem.cCells[1] = z;
		m_cPercent[i] = 100.0 * cWeight[i] / vTotal;
		m_pcTree->SetData(m_cNodes[i], sItem);
	}
	m_pcTree->EndUpdate();

	char z[160];
	if (vEnd - vStart >= RUN_SECONDS - 1e-9)
		snprintf(z, sizeof(z), "The whole run: %s.  Drag over the tracks to weigh a part of it; the wheel zooms, Shift+wheel or a drag on the ruler pans",
			 os::TimelineView::FormatTime(RUN_SECONDS, 1.0).c_str());
	else
		snprintf(z, sizeof(z), "Selected %s to %s (%s): the call tree below is that part of the run",
			 os::TimelineView::FormatTime(vStart, 0.1).c_str(), os::TimelineView::FormatTime(vEnd, 0.1).c_str(),
			 os::TimelineView::FormatTime(vEnd - vStart, 0.1).c_str());
	m_pcRange->SetString(z);
}

void ChartsLayoutView::alignmentChanged(os::alignment) {
}

void ChartsLayoutView::stateChanged(uint32 nState) {
}

void ChartsLayoutView::styleChanged(struct Style s) {
}

void ChartsLayoutView::reset(os::alignment alignment, os::state state) {
	alignmentChanged(alignment);
	stateChanged(state);
}
