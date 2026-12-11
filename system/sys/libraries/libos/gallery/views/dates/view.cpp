#include <stdio.h>
#include "view.h"

#include <gui/stringview.h>
#include <algorithm>

// The time column: labels, and the whole frame
static const float TIME_LABEL_WIDTH = 110.0f;
static const float TIME_COLUMN_WIDTH = 270.0f;
// The calendar: seven day columns and its padding
static const float CALENDAR_MIN_WIDTH = 280.0f;
// The day's schedule beside it
static const float DAY_MIN_WIDTH = 260.0f;

DatesLayoutView::DatesLayoutView(const os::Rect& cFrame) : BaseView(cFrame){
	timeLabel = NULL;
	dayView = NULL;
}

// A day's worth of meetings, some overlapping, on cDay (today) and one the day after
void DatesLayoutView::addSampleEvents(const os::DateTime& cDay){
	struct Sample { int nStartH, nStartM, nEndH, nEndM; const char* pzTitle; double r, g, b; };
	static const Sample asSamples[] = {
		{ 9, 0, 9, 15, "Stand-up", 0.26, 0.52, 0.96 },
		{ 10, 0, 11, 30, "Design review", 0.60, 0.40, 0.85 },
		{ 10, 30, 12, 0, "Pairing: DayView", 0.20, 0.66, 0.42 },
		{ 11, 0, 11, 45, "Interview", 0.95, 0.55, 0.20 },
		{ 12, 0, 13, 0, "Lunch", 0.55, 0.55, 0.60 },
		{ 14, 0, 15, 30, "Menu refactor", 0.26, 0.52, 0.96 },
		{ 15, 0, 16, 0, "Build review", 0.90, 0.30, 0.30 },
		{ 17, 30, 18, 0, "Write-up", 0.20, 0.66, 0.42 },
	};
	for (size_t i = 0; i < sizeof(asSamples) / sizeof(asSamples[0]); i++) {
		const Sample& s = asSamples[i];
		os::DateTime cStart(cDay.GetYear(), cDay.GetMonth(), cDay.GetDay());
		cStart.SetTime(s.nStartH, s.nStartM, 0, 0);
		os::DateTime cEnd(cDay.GetYear(), cDay.GetMonth(), cDay.GetDay());
		cEnd.SetTime(s.nEndH, s.nEndM, 0, 0);
		dayView->AddEvent(cStart, cEnd, s.pzTitle, graphics::Colour(s.r, s.g, s.b));
	}
	dayView->AddAllDayEvent(cDay, "Release freeze", graphics::Colour(0.95, 0.55, 0.20));

	os::DateTime cTomorrow = cDay + 1.0;
	os::DateTime cStart(cTomorrow.GetYear(), cTomorrow.GetMonth(), cTomorrow.GetDay());
	cStart.SetTime(9, 30, 0, 0);
	os::DateTime cEnd(cTomorrow.GetYear(), cTomorrow.GetMonth(), cTomorrow.GetDay());
	cEnd.SetTime(11, 0, 0, 0);
	dayView->AddEvent(cStart, cEnd, "Planning", graphics::Colour(0.60, 0.40, 0.85));
}

// A row: the label, then the field at its own size
os::TimeField* DatesLayoutView::addTime(os::VLayoutNode* pcParent, const char* pzLabel, os::TimeField* pcField){
	os::HLayoutNode* pcRow = new os::HLayoutNode("time_row");
	os::StringView* pcLabel = new os::StringView(os::Rect(), "label", pzLabel, os::DTF_ALIGN_LEFT);
	os::LayoutNode* pcLabelNode = pcRow->AddChild(pcLabel, 0.0f);
	pcLabelNode->ExtendMinSize(os::Point(TIME_LABEL_WIDTH, 0.0f));
	pcLabelNode->LimitMaxSize(os::Point(TIME_LABEL_WIDTH, pcLabel->GetPreferredSize(false).y));
	const os::Point cFieldSize = pcField->GetPreferredSize(false);
	os::LayoutNode* pcFieldNode = pcRow->AddChild(pcField, 0.0f);
	pcFieldNode->LimitMaxSize(cFieldSize);
	pcRow->AddChild(new os::HLayoutSpacer(""));
	// The row at the field's height, so the rows stay together at the top
	pcRow->LimitMaxSize(os::Point(os::COORD_MAX, std::max(cFieldSize.y, pcLabel->GetPreferredSize(false).y)));
	pcParent->AddChild(pcRow);
	pcParent->AddChild(new os::VLayoutSpacer("", 6, 6));

	pcField->on_time_changed([this, pzLabel](int nHour, int nMinute, int nSecond){
		if (timeLabel != NULL)
			timeLabel->SetString(os::String().Format("%s: %02d:%02d:%02d", pzLabel, nHour, nMinute, nSecond));
	});
	return pcField;
}

void DatesLayoutView::layout(){
	os::VLayoutNode* root = new os::VLayoutNode("");
	root->SetVAlignment(os::ALIGN_TOP);
	root->SetVAlignment(os::ALIGN_TOP);

	dateView = new os::DateView(os::DateTime::Now(),new os::Messenger(this));
	calendarView = new os::CalendarView(os::Rect(),"",new os::Messenger(this));

	splitter = new os::Splitter( os::Rect(), "splitter", dateView,calendarView,os::VERTICAL );
	// The month heading at its own height; the calendar gets the rest
	splitter->SetSplitRatio( 0.0 );

	// On the left the calendar, at full height; on the right the chosen
	// day's schedule, the time fields under it
	os::HLayoutNode* pcRow = new os::HLayoutNode("dates_row");
	os::LayoutNode* pcCalendarNode = pcRow->AddChild(splitter);
	pcCalendarNode->ExtendMinSize(os::Point(CALENDAR_MIN_WIDTH, 0.0f));
	pcRow->AddChild(new os::HLayoutSpacer("", 8, 8));
	os::VLayoutNode* pcRight = new os::VLayoutNode("dates_right");
	pcRow->AddChild(pcRight);

	// The chosen day's schedule: picking a day in the calendar shows it
	os::DateTime cToday = os::DateTime::Now();
	dayView = new os::DayView(os::Rect(), "day_view", cToday);
	addSampleEvents(cToday);
	dayView->ScrollToTime(8, 30);
	calendarView->on_date_invoked([this](const os::DateTime& cDate){
		dayView->SetDate(cDate);
	});
	dayView->on_slot_clicked([this](const os::DateTime& cTime){
		if (timeLabel != NULL)
			timeLabel->SetString(os::String().Format("Free at %02d:%02d", cTime.GetHour(), cTime.GetMin()));
	});
	dayView->on_event_clicked([this](int nId){
		os::String cTitle;
		os::DateTime cStart, cEnd;
		if (timeLabel != NULL && dayView->GetEvent(nId, &cTitle, &cStart, &cEnd))
			timeLabel->SetString(os::String().Format("%s, %02d:%02d to %02d:%02d", cTitle.c_str(), cStart.GetHour(), cStart.GetMin(), cEnd.GetHour(), cEnd.GetMin()));
	});
	dayView->on_event_double_clicked([this](int nId){
		os::String cTitle;
		if (timeLabel != NULL && dayView->GetEvent(nId, &cTitle, NULL, NULL))
			timeLabel->SetString(os::String().Format("Opened %s", cTitle.c_str()));
	});
	os::LayoutNode* pcDayNode = pcRight->AddChild(dayView);
	pcDayNode->ExtendMinSize(os::Point(DAY_MIN_WIDTH, 0.0f));
	pcRight->AddChild(new os::VLayoutSpacer("", 8, 8));

	// Time fields
	timeFields.clear();
	os::FrameView* pcTimeFrame = new os::FrameView(os::Rect(), "time_frame", "Time");
	os::VLayoutNode* pcTime = new os::VLayoutNode("times");
	os::TimeField* pcField;

	pcField = new os::TimeField(os::Rect(), "time_24");
	pcField->SetTime(14, 30);
	timeFields.push_back(addTime(pcTime, "24 hour", pcField));

	pcField = new os::TimeField(os::Rect(), "time_12");
	pcField->Set24Hour(false);
	pcField->SetTime(9, 5);
	timeFields.push_back(addTime(pcTime, "12 hour", pcField));

	pcField = new os::TimeField(os::Rect(), "time_seconds");
	pcField->SetShowSeconds(true);
	pcField->SetTime(23, 59, 30);
	timeFields.push_back(addTime(pcTime, "With seconds", pcField));

	pcField = new os::TimeField(os::Rect(), "time_step");
	pcField->Set24Hour(false);
	pcField->SetMinuteStep(15);
	pcField->SetTime(12, 45);
	pcField->SetSegment(os::TimeField::SEGMENT_MINUTE);
	timeFields.push_back(addTime(pcTime, "15 minute steps", pcField));

	pcField = new os::TimeField(os::Rect(), "time_disabled");
	pcField->SetTime(8, 0);
	pcField->SetEnable(false);
	addTime(pcTime, "Disabled", pcField);

	timeLabel = new os::StringView(os::Rect(), "time_label", "Click a part of a time, then use the arrow keys, the wheel or type", os::DTF_ALIGN_LEFT);
	timeLabel->SetStyle(os::StringView::STYLE_SECONDARY);
	timeLabel->SetWrap(true);
	// Weight 0: the hint keeps its own height, right under the rows
	pcTime->AddChild(timeLabel, 0.0f);

	pcTimeFrame->SetRoot(pcTime);
	// Weight 0: the fields at their own height, the day gets the rest
	os::LayoutNode* pcFrameNode = pcRight->AddChild(pcTimeFrame, 0.0f);
	pcFrameNode->ExtendMinSize(os::Point(TIME_COLUMN_WIDTH, 0.0f));
	root->AddChild(pcRow);
	insertNode(root);
}


void DatesLayoutView::alignmentChanged(os::alignment) {
	printf("dates: alignment changed not implemented yet\n");
}

void DatesLayoutView::stateChanged(uint32 nState){
	switch (nState){
		case os::DISABLED:{
			for (size_t i = 0; i < timeFields.size(); i++)
				timeFields[i]->SetEnable(false);
			if (dayView != NULL)
				dayView->SetEnabled(false);
			break;
		}

		case os::NORMAL:
		default:{
			for (size_t i = 0; i < timeFields.size(); i++)
				timeFields[i]->SetEnable(true);
			if (dayView != NULL)
				dayView->SetEnabled(true);
			break;
		}

		case os::ACTIVE:{
			break;
		}
		case os::HOVERED:{
			break;
		}
	}
}

void DatesLayoutView::styleChanged(struct Style s){

}

void DatesLayoutView::reset(os::alignment alignment,os::state state){
	alignmentChanged(alignment);
	stateChanged(state);
}
