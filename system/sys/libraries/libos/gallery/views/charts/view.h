#ifndef __CHARTS__VIEW_H
#define __CHARTS__VIEW_H

#include "../baseview.h"
#include "../../defines.h"

#include <gui/chartview.h>
#include <gui/gaugeview.h>
#include <gui/timelineview.h>
#include <gui/itemlist.h>
#include <gui/itemmodel.h>
#include <gui/stringview.h>
#include <gui/tabview.h>

#include <vector>

class CallTreeDelegate;

/* Charts and gauges: a live system monitor (CPU and memory from the kernel,
   the rest made up) and a profiler mock: a timeline of threads over a
   recorded run and the call tree of the range selected in it */
class ChartsLayoutView : public BaseView{
public:
	ChartsLayoutView(const os::Rect&);
	~ChartsLayoutView();
private:
	void layout();
	void alignmentChanged(os::alignment);
	void stateChanged(uint32 nState);
	void styleChanged(struct Style s);
	void reset(os::alignment alignment, os::state state);
	void DetachedFromWindow();

	os::View* _Monitor();
	os::View* _Profiler();
	void _Tick();
	void _Weigh(double vStart, double vEnd);
private:
	// Monitor
	os::ChartView* m_pcCPU;
	os::GaugeView* m_pcCPUGauge;
	os::GaugeView* m_pcTemperature;
	os::RingGauge* m_pcMemory;
	os::RingGauge* m_pcDisk;
	os::RingGauge* m_pcNetwork;
	std::vector<os::ChartView*> m_cSparks;
	std::vector<os::StringView*> m_cSparkValues;
	int32 m_nTimer;
	bigtime_t m_nLastTime;
	bigtime_t m_nLastActive;
	double m_vAverage;
	double m_vTemperature;
	double m_vDisk;
	double m_vNetwork;
	unsigned m_nSeed;

	// Profiler
	os::TimelineView* m_pcTimeline;
	os::StringView* m_pcRange;
	os::ItemList* m_pcCalls;
	os::TreeItemModel* m_pcTree;
	CallTreeDelegate* m_pcDelegate;
	std::vector<os::TreeItemModel::Node*> m_cNodes;
	std::vector<double> m_cPercent;
};

#endif
