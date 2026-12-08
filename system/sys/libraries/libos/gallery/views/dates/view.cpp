#include <stdio.h>
#include "view.h"

#include <gui/stringview.h>
#include <algorithm>

// The time column: labels, and the whole frame
static const float TIME_LABEL_WIDTH = 110.0f;
static const float TIME_COLUMN_WIDTH = 270.0f;
// The calendar: seven day columns and its padding
static const float CALENDAR_MIN_WIDTH = 280.0f;

DatesLayoutView::DatesLayoutView(const os::Rect& cFrame) : BaseView(cFrame){
	timeLabel = NULL;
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

	// The calendar on the left, at full height; the time fields beside it
	os::HLayoutNode* pcRow = new os::HLayoutNode("dates_row");
	os::LayoutNode* pcCalendarNode = pcRow->AddChild(splitter);
	pcCalendarNode->ExtendMinSize(os::Point(CALENDAR_MIN_WIDTH, 0.0f));
	pcRow->AddChild(new os::HLayoutSpacer("", 8, 8));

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
	// The rest of the column's height goes below the rows
	pcTime->AddChild(new os::VLayoutSpacer(""));

	pcTimeFrame->SetRoot(pcTime);
	os::LayoutNode* pcFrameNode = pcRow->AddChild(pcTimeFrame, 0.0f);
	pcFrameNode->ExtendMinSize(os::Point(TIME_COLUMN_WIDTH, 0.0f));
	pcFrameNode->LimitMaxSize(os::Point(TIME_COLUMN_WIDTH, os::COORD_MAX));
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
			break;
		}

		case os::NORMAL:
		default:{
			for (size_t i = 0; i < timeFields.size(); i++)
				timeFields[i]->SetEnable(true);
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
