/*  DayView - one day's schedule: the hours down the side, the day's events
 *  as blocks beside them.
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#include <algorithm>
#include <math.h>
#include <stdio.h>

#include <atheos/time.h>
#include <gui/dayview.h>
#include <gui/scrollbar.h>
#include <gui/window.h>
#include <util/looper.h>
#include <util/message.h>
#include <graphics/controllook.h>
#include <graphics/graphics.h>
#include <graphics/textlayout.h>
#include <graphics/gfont.h>

using namespace os;

// Handler ids for the on_*() handlers, above View's own (and CalendarView's)
static const HandlerId FIRST_DAYVIEW_HANDLER = 0x51000000;

static const float GUTTER_WIDTH = 60.0f;	// The hours' labels
static const float ALL_DAY_HEIGHT = 28.0f;	// The strip of all-day events, when there are any
static const float MIN_EVENT_HEIGHT = 18.0f;	// A short event is at least this tall
static const float EVENT_GAP = 2.0f;		// Between events side by side, and from the grid's edge
static const int MINUTES_PER_DAY = 24 * 60;
static const bigtime_t DOUBLE_CLICK_TIME = 500000;

enum
{
	M_DAYVIEW_SCROLLED = 0x51000001,
	NOW_TIMER = 1		// Moves the line marking the time, once a minute
};

namespace
{

struct Event
{
	int nId;
	DateTime cStart;
	DateTime cEnd;
	String cTitle;
	graphics::Colour cColour;
	bool bAllDay;
};

// A day as one number, to compare days
int day_key( const DateTime& c )
{
	return c.GetYear() * 10000 + c.GetMonth() * 100 + c.GetDay();
}

int minute_of_day( const DateTime& c )
{
	return c.GetHour() * 60 + c.GetMin();
}

String two( int n )
{
	char z[8];
	sprintf( z, "%02d", n );
	return String( z );
}

// "9:30" or "9:30 AM"
String time_label( int nMinutes, bool b24Hour )
{
	const int h = ( nMinutes / 60 ) % 24, mi = nMinutes % 60;
	if( b24Hour )
		return two( h ) + ":" + two( mi );
	char z[16];
	sprintf( z, "%d:%02d %s", h % 12 == 0 ? 12 : h % 12, mi, h < 12 ? "AM" : "PM" );
	return String( z );
}

}

class DayView::Private
{
public:
	Private() : m_cDate( DateTime::Now() )
	{
		m_b24Hour = false;
		m_nSlotMinutes = 30;
		m_vHourHeight = 48.0f;
		m_vScroll = 0.0f;
		m_pcScrollBar = NULL;
		m_nNextEventId = 1;
		m_nSelected = -1;
		m_nHover = -1;
		m_nCursor = -1;
		m_nLastClickEvent = -1;
		m_nLastClickTime = 0;
		m_nNextId = FIRST_DAYVIEW_HANDLER;
		m_bTimer = false;
		m_bEnabled = true;
	}

	DateTime m_cDate;
	bool m_b24Hour;
	int m_nSlotMinutes;
	float m_vHourHeight;
	float m_vScroll;
	ScrollBar* m_pcScrollBar;
	std::vector<Event> m_cEvents;
	int m_nNextEventId;
	int m_nSelected;	// The selected event's id, or -1
	int m_nHover;		// The event under the pointer, or -1
	int m_nCursor;		// The keyboard's slot (minutes), or -1
	int m_nLastClickEvent;
	bigtime_t m_nLastClickTime;
	HandlerId m_nNextId;
	bool m_bTimer;
	bool m_bEnabled;
	CallbackList<const DateTime&> m_cSlotHandlers;
	CallbackList<int> m_cClickHandlers;
	CallbackList<int> m_cDoubleClickHandlers;

	// Where things are, for a view of cBounds
	float StripHeight() const
	{
		for( size_t i = 0; i < m_cEvents.size(); ++i )
			if( m_cEvents[i].bAllDay && day_key( m_cEvents[i].cStart ) == day_key( m_cDate ) )
				return ALL_DAY_HEIGHT;
		return 0.0f;
	}
	Rect GridFrame( const Rect& cBounds ) const
	{
		Rect cGrid( cBounds.left + GUTTER_WIDTH, cBounds.top + StripHeight(), cBounds.right, cBounds.bottom );
		if( m_pcScrollBar != NULL )
			cGrid.right -= m_pcScrollBar->GetFrame().Width() + 1.0f;
		return cGrid;
	}
	float DayHeight() const
	{
		return m_vHourHeight * 24.0f;
	}
	// The y of midnight in the view
	float MidnightY( const Rect& cBounds ) const
	{
		return GridFrame( cBounds ).top - m_vScroll;
	}

	// The event's minutes on the shown day, false when it isn't on it
	bool SpanOnDay( const Event& e, double* pvStart, double* pvEnd ) const
	{
		if( e.bAllDay )
			return false;
		const int nDay = day_key( m_cDate );
		const int nStartDay = day_key( e.cStart ), nEndDay = day_key( e.cEnd );
		if( nStartDay > nDay || nEndDay < nDay )
			return false;
		double vStart = nStartDay < nDay ? 0.0 : minute_of_day( e.cStart );
		double vEnd = nEndDay > nDay ? MINUTES_PER_DAY : minute_of_day( e.cEnd );
		if( vEnd <= vStart )
		{
			if( nEndDay > nStartDay )
				return false;	// Ends at midnight: nothing of it on this day
			vEnd = vStart + 1.0;	// No length: still shown
		}
		*pvStart = vStart;
		*pvEnd = vEnd;
		return true;
	}

	// The shown day's timed events, and where they go
	struct Block
	{
		int nIndex;
		Rect cFrame;
		int nStart;
		int nEnd;
	};
	std::vector<Block> Blocks( const Rect& cBounds ) const
	{
		std::vector<Span> cSpans;
		std::vector<int> cIndex;
		for( size_t i = 0; i < m_cEvents.size(); ++i )
		{
			double vStart, vEnd;
			if( SpanOnDay( m_cEvents[i], &vStart, &vEnd ) )
			{
				Span s = { m_cEvents[i].nId, vStart, vEnd };
				cSpans.push_back( s );
				cIndex.push_back( i );
			}
		}
		std::vector<Column> cColumns = PlaceEvents( cSpans );
		const Rect cGrid = GridFrame( cBounds );
		const float vMidnight = MidnightY( cBounds );
		const float vWidth = cGrid.Width() + 1.0f - EVENT_GAP * 2.0f;
		std::vector<Block> cBlocks;
		for( size_t i = 0; i < cSpans.size(); ++i )
		{
			const float vColumn = vWidth / cColumns[i].nColumns;
			Block b;
			b.nIndex = cIndex[i];
			b.nStart = int( cSpans[i].vStart );
			b.nEnd = int( cSpans[i].vEnd );
			b.cFrame.left = floor( cGrid.left + EVENT_GAP + vColumn * cColumns[i].nColumn );
			b.cFrame.right = floor( cGrid.left + EVENT_GAP + vColumn * ( cColumns[i].nColumn + 1 ) ) - EVENT_GAP;
			b.cFrame.top = floor( vMidnight + MinutesToY( cSpans[i].vStart, m_vHourHeight ) ) + 1.0f;
			b.cFrame.bottom = floor( vMidnight + MinutesToY( cSpans[i].vEnd, m_vHourHeight ) ) - 1.0f;
			if( b.cFrame.Height() + 1.0f < MIN_EVENT_HEIGHT )
				b.cFrame.bottom = b.cFrame.top + MIN_EVENT_HEIGHT - 1.0f;
			cBlocks.push_back( b );
		}
		return cBlocks;
	}

	// The shown day's all-day events, as chips in the strip
	std::vector<Block> Chips( const Rect& cBounds ) const
	{
		std::vector<int> cIndex;
		for( size_t i = 0; i < m_cEvents.size(); ++i )
			if( m_cEvents[i].bAllDay && day_key( m_cEvents[i].cStart ) == day_key( m_cDate ) )
				cIndex.push_back( i );
		std::vector<Block> cChips;
		if( cIndex.empty() )
			return cChips;
		const Rect cGrid = GridFrame( cBounds );
		const float vWidth = ( cGrid.Width() + 1.0f - EVENT_GAP * 2.0f ) / cIndex.size();
		for( size_t i = 0; i < cIndex.size(); ++i )
		{
			Block b;
			b.nIndex = cIndex[i];
			b.nStart = 0;
			b.nEnd = MINUTES_PER_DAY;
			b.cFrame = Rect( floor( cGrid.left + EVENT_GAP + vWidth * i ), cBounds.top + 3.0f,
					 floor( cGrid.left + EVENT_GAP + vWidth * ( i + 1 ) ) - EVENT_GAP, cBounds.top + ALL_DAY_HEIGHT - 4.0f );
			cChips.push_back( b );
		}
		return cChips;
	}

	int IndexOf( int nId ) const
	{
		for( size_t i = 0; i < m_cEvents.size(); ++i )
			if( m_cEvents[i].nId == nId )
				return i;
		return -1;
	}

	// The event at cPos (the strip first), or -1
	int EventAt( const Rect& cBounds, const Point& cPos ) const
	{
		std::vector<Block> cChips = Chips( cBounds );
		for( size_t i = 0; i < cChips.size(); ++i )
			if( cChips[i].cFrame.DoIntersect( cPos ) )
				return m_cEvents[cChips[i].nIndex].nId;
		if( cPos.y < GridFrame( cBounds ).top )
			return -1;
		std::vector<Block> cBlocks = Blocks( cBounds );
		// The last drawn is on top
		for( int i = cBlocks.size() - 1; i >= 0; --i )
			if( cBlocks[i].cFrame.DoIntersect( cPos ) )
				return m_cEvents[cBlocks[i].nIndex].nId;
		return -1;
	}

	// The shown day's events in time order (all-day first), as ids
	std::vector<int> Order( const Rect& cBounds ) const
	{
		std::vector<int> cIds;
		std::vector<Block> cChips = Chips( cBounds );
		for( size_t i = 0; i < cChips.size(); ++i )
			cIds.push_back( m_cEvents[cChips[i].nIndex].nId );
		std::vector<Block> cBlocks = Blocks( cBounds );
		std::stable_sort( cBlocks.begin(), cBlocks.end(), []( const Block& a, const Block& b ) {
			return a.nStart != b.nStart ? a.nStart < b.nStart : a.cFrame.left < b.cFrame.left; } );
		for( size_t i = 0; i < cBlocks.size(); ++i )
			cIds.push_back( m_cEvents[cBlocks[i].nIndex].nId );
		return cIds;
	}
};

///////////////////////////////////////////////////////////////////////////////
// The maths

std::vector<DayView::Column> DayView::PlaceEvents( const std::vector<Span>& cSpans )
{
	// In start order (the longer first at the same start), each takes the
	// first column whose last event has ended.  A group is the events that
	// overlap, directly or through others: they share the column count
	std::vector<size_t> cOrder( cSpans.size() );
	for( size_t i = 0; i < cOrder.size(); ++i )
		cOrder[i] = i;
	std::stable_sort( cOrder.begin(), cOrder.end(), [&cSpans]( size_t a, size_t b ) {
		if( cSpans[a].vStart != cSpans[b].vStart )
			return cSpans[a].vStart < cSpans[b].vStart;
		return cSpans[a].vEnd > cSpans[b].vEnd; } );

	std::vector<Column> cResult( cSpans.size() );
	std::vector<double> cColumnEnds;	// Each column's last end, in this group
	std::vector<size_t> cGroup;		// The group's events (indexes into cSpans)
	double vGroupEnd = -1.0;

	auto close_group = [&]() {
		for( size_t k = 0; k < cGroup.size(); ++k )
			cResult[cGroup[k]].nColumns = cColumnEnds.size();
		cGroup.clear();
		cColumnEnds.clear();
	};

	for( size_t n = 0; n < cOrder.size(); ++n )
	{
		const size_t i = cOrder[n];
		const Span& s = cSpans[i];
		if( !cGroup.empty() && s.vStart >= vGroupEnd )
			close_group();
		size_t nColumn = 0;
		while( nColumn < cColumnEnds.size() && cColumnEnds[nColumn] > s.vStart )
			++nColumn;
		if( nColumn == cColumnEnds.size() )
			cColumnEnds.push_back( s.vEnd );
		else
			cColumnEnds[nColumn] = s.vEnd;
		cResult[i].nId = s.nId;
		cResult[i].nColumn = nColumn;
		cGroup.push_back( i );
		vGroupEnd = cGroup.size() == 1 ? s.vEnd : std::max( vGroupEnd, s.vEnd );
	}
	close_group();
	return cResult;
}

float DayView::MinutesToY( double vMinutes, float vHourHeight )
{
	return float( vMinutes / 60.0 * vHourHeight );
}

double DayView::YToMinutes( float y, float vHourHeight, int nSnapMinutes )
{
	double vMinutes = vHourHeight > 0.0f ? y / vHourHeight * 60.0 : 0.0;
	if( nSnapMinutes > 0 )
		vMinutes = floor( vMinutes / nSnapMinutes ) * nSnapMinutes;
	const double vLast = MINUTES_PER_DAY - ( nSnapMinutes > 0 ? nSnapMinutes : 1 );
	return std::max( 0.0, std::min( vLast, vMinutes ) );
}

String DayView::HourLabel( int nHour, bool b24Hour )
{
	nHour %= 24;
	if( b24Hour )
		return two( nHour ) + ":00";
	char z[16];
	sprintf( z, "%d %s", nHour % 12 == 0 ? 12 : nHour % 12, nHour < 12 ? "AM" : "PM" );
	return String( z );
}

///////////////////////////////////////////////////////////////////////////////
// The view

DayView::DayView( const Rect& cFrame, const String& cName, const DateTime& cDate, uint32 nResizeMask, uint32 nFlags )
	: View( cFrame, cName, nResizeMask, nFlags )
{
	m = new Private;
	m->m_cDate = cDate;
	const float vBar = graphics::ControlLook::Get()->GetScrollBarSize( this );
	const Rect cBounds = GetBounds();
	m->m_pcScrollBar = new ScrollBar( Rect( cBounds.right - vBar + 1.0f, cBounds.top, cBounds.right, cBounds.bottom ), "dayview_scroll",
					  new Message( M_DAYVIEW_SCROLLED ), 0, 0, VERTICAL, CF_FOLLOW_RIGHT | CF_FOLLOW_TOP | CF_FOLLOW_BOTTOM );
	AddChild( m->m_pcScrollBar );
	// Morning, at first
	m->m_vScroll = m->m_vHourHeight * 8.0f;
}

DayView::~DayView()
{
	delete m;
}

void DayView::SetDate( const DateTime& cDate )
{
	m->m_cDate = cDate;
	m->m_nHover = -1;
	if( m->m_nSelected >= 0 )
	{
		// Still selected only if it is on the new day
		bool bShown = false;
		std::vector<int> cIds = m->Order( GetBounds() );
		for( size_t i = 0; i < cIds.size(); ++i )
			bShown |= cIds[i] == m->m_nSelected;
		if( !bShown )
			m->m_nSelected = -1;
	}
	FrameSized( Point( 0, 0 ) );
	Invalidate();
	Flush();
}

DateTime DayView::GetDate() const
{
	return m->m_cDate;
}

void DayView::Set24Hour( bool b24Hour )
{
	m->m_b24Hour = b24Hour;
	Invalidate();
	Flush();
}

bool DayView::Is24Hour() const
{
	return m->m_b24Hour;
}

void DayView::SetSlotMinutes( int nMinutes )
{
	m->m_nSlotMinutes = nMinutes <= 15 ? 15 : nMinutes <= 30 ? 30 : 60;
	if( m->m_nCursor >= 0 )
		m->m_nCursor -= m->m_nCursor % m->m_nSlotMinutes;
	Invalidate();
	Flush();
}

int DayView::GetSlotMinutes() const
{
	return m->m_nSlotMinutes;
}

void DayView::SetHourHeight( float vHeight )
{
	// Keep the time at the top where it was
	const double vTop = m->m_vScroll / m->m_vHourHeight;
	m->m_vHourHeight = std::max( 12.0f, vHeight );
	m->m_vScroll = vTop * m->m_vHourHeight;
	FrameSized( Point( 0, 0 ) );
	Invalidate();
	Flush();
}

float DayView::GetHourHeight() const
{
	return m->m_vHourHeight;
}

int DayView::AddEvent( const DateTime& cStart, const DateTime& cEnd, const String& cTitle, const graphics::Colour& cColour )
{
	Event e;
	e.nId = m->m_nNextEventId++;
	e.cStart = cStart;
	e.cEnd = cEnd < cStart ? cStart : cEnd;
	e.cTitle = cTitle;
	e.cColour = cColour;
	e.bAllDay = false;
	m->m_cEvents.push_back( e );
	Invalidate();
	Flush();
	return e.nId;
}

int DayView::AddAllDayEvent( const DateTime& cDate, const String& cTitle, const graphics::Colour& cColour )
{
	Event e;
	e.nId = m->m_nNextEventId++;
	e.cStart = DateTime( cDate.GetYear(), cDate.GetMonth(), cDate.GetDay() );
	e.cEnd = e.cStart;
	e.cTitle = cTitle;
	e.cColour = cColour;
	e.bAllDay = true;
	m->m_cEvents.push_back( e );
	FrameSized( Point( 0, 0 ) );	// The strip may have appeared
	Invalidate();
	Flush();
	return e.nId;
}

bool DayView::RemoveEvent( int nId )
{
	const int i = m->IndexOf( nId );
	if( i < 0 )
		return false;
	m->m_cEvents.erase( m->m_cEvents.begin() + i );
	if( m->m_nSelected == nId )
		m->m_nSelected = -1;
	if( m->m_nHover == nId )
		m->m_nHover = -1;
	FrameSized( Point( 0, 0 ) );
	Invalidate();
	Flush();
	return true;
}

void DayView::ClearEvents()
{
	m->m_cEvents.clear();
	m->m_nSelected = -1;
	m->m_nHover = -1;
	FrameSized( Point( 0, 0 ) );
	Invalidate();
	Flush();
}

int DayView::GetEventCount() const
{
	return m->m_cEvents.size();
}

bool DayView::GetEvent( int nId, String* pcTitle, DateTime* pcStart, DateTime* pcEnd ) const
{
	const int i = m->IndexOf( nId );
	if( i < 0 )
		return false;
	if( pcTitle != NULL )
		*pcTitle = m->m_cEvents[i].cTitle;
	if( pcStart != NULL )
		*pcStart = m->m_cEvents[i].cStart;
	if( pcEnd != NULL )
		*pcEnd = m->m_cEvents[i].cEnd;
	return true;
}

void DayView::SelectEvent( int nId )
{
	if( nId >= 0 && m->IndexOf( nId ) < 0 )
		nId = -1;
	m->m_nSelected = nId;
	if( nId >= 0 )
		m->m_nCursor = -1;
	Invalidate();
	Flush();
}

int DayView::GetSelectedEvent() const
{
	return m->m_nSelected;
}

void DayView::ScrollToTime( int nHour, int nMinute )
{
	// A little of the hour before shows above it
	const float vY = MinutesToY( nHour * 60 + nMinute, m->m_vHourHeight ) - m->m_vHourHeight / 4.0f;
	const float vMax = std::max( 0.0f, m->DayHeight() - ( m->GridFrame( GetBounds() ).Height() + 1.0f ) );
	m->m_vScroll = std::max( 0.0f, std::min( vMax, ( float )floor( vY ) ) );
	m->m_pcScrollBar->SetValue( m->m_vScroll, false );
	Invalidate();
	Flush();
}

void DayView::SetEnabled( bool bEnabled )
{
	if( bEnabled == m->m_bEnabled )
		return;
	m->m_bEnabled = bEnabled;
	m->m_nHover = -1;
	m->m_pcScrollBar->SetEnable( bEnabled );
	Invalidate();
	Flush();
}

bool DayView::IsEnabled() const
{
	return m->m_bEnabled;
}

HandlerId DayView::on_slot_clicked( SlotHandler fnHandler )
{
	return m->m_cSlotHandlers.Add( fnHandler, fnHandler ? m->m_nNextId++ : 0 );
}

HandlerId DayView::on_event_clicked( EventHandler fnHandler )
{
	return m->m_cClickHandlers.Add( fnHandler, fnHandler ? m->m_nNextId++ : 0 );
}

HandlerId DayView::on_event_double_clicked( EventHandler fnHandler )
{
	return m->m_cDoubleClickHandlers.Add( fnHandler, fnHandler ? m->m_nNextId++ : 0 );
}

bool DayView::remove_handler( HandlerId nId )
{
	if( m->m_cSlotHandlers.Remove( nId ) || m->m_cClickHandlers.Remove( nId ) || m->m_cDoubleClickHandlers.Remove( nId ) )
		return true;
	return View::remove_handler( nId );
}

void DayView::FrameSized( const Point& cDelta )
{
	// The scroll bar's range, and the scroll kept inside it
	const float vVisible = m->GridFrame( GetBounds() ).Height() + 1.0f;
	const float vTotal = m->DayHeight();
	const float vMax = std::max( 0.0f, vTotal - vVisible );
	m->m_vScroll = std::max( 0.0f, std::min( vMax, m->m_vScroll ) );
	// The bar runs beside the hours, under the strip
	Rect cBar = m->m_pcScrollBar->GetFrame();
	cBar.top = GetBounds().top + m->StripHeight();
	cBar.bottom = GetBounds().bottom;
	m->m_pcScrollBar->SetFrame( cBar );
	m->m_pcScrollBar->SetMinMax( 0, vMax );
	m->m_pcScrollBar->SetProportion( vTotal > 0.0f ? std::min( 1.0f, vVisible / vTotal ) : 1.0f );
	m->m_pcScrollBar->SetSteps( m->m_vHourHeight / 2.0f, std::max( vVisible - m->m_vHourHeight, 1.0f ) );
	m->m_pcScrollBar->SetValue( m->m_vScroll, false );
	View::FrameSized( cDelta );
}

void DayView::AttachedToWindow()
{
	View::AttachedToWindow();
	m->m_pcScrollBar->SetTarget( this );
	FrameSized( Point( 0, 0 ) );
	// The line marking the time moves once a minute
	Looper* pcLooper = GetLooper();
	if( pcLooper != NULL && !m->m_bTimer )
	{
		pcLooper->AddTimer( this, NOW_TIMER, 60000000LL, false );
		m->m_bTimer = true;
	}
}

void DayView::DetachedFromWindow()
{
	Looper* pcLooper = GetLooper();
	if( pcLooper != NULL && m->m_bTimer )
		pcLooper->RemoveTimer( this, NOW_TIMER );
	m->m_bTimer = false;
	View::DetachedFromWindow();
}

void DayView::TimerTick( int nID )
{
	if( nID == NOW_TIMER && day_key( m->m_cDate ) == day_key( DateTime::Now() ) )
	{
		Invalidate();
		Flush();
	}
	View::TimerTick( nID );
}

void DayView::HandleMessage( Message* pcMessage )
{
	if( pcMessage->GetCode() == M_DAYVIEW_SCROLLED )
	{
		m->m_vScroll = floor( m->m_pcScrollBar->GetValue().AsFloat() );
		m->m_nHover = -1;
		Invalidate();
		Flush();
		return;
	}
	View::HandleMessage( pcMessage );
}

void DayView::Paint( const Rect& cUpdateRect )
{
	// Drawn in Paint( const Rect&, graphics::Graphics& ), with the control look
}

void DayView::Paint( const Rect& cUpdateRect, graphics::Graphics& cGraphics )
{
	using graphics::ControlLook;
	ControlLook* pcLook = ControlLook::Get();
	const Rect cBounds = GetBounds();
	const Rect cGrid = m->GridFrame( cBounds );
	const float vMidnight = m->MidnightY( cBounds );
	const bool bFocus = HasFocus();
	uint32 nViewState = 0;
	if( bFocus )
		nViewState |= ControlLook::STATE_FOCUSED;
	if( GetWindow() != NULL && !GetWindow()->IsActive() )
		nViewState |= ControlLook::STATE_INACTIVE_WINDOW;

	pcLook->DrawBackground( cGraphics, this, cBounds, 0 );

	// The hours: the grid, and the labels beside it, clipped below the strip
	Rect cHours( cBounds.left, cGrid.top, cGrid.right, cGrid.bottom );
	cGraphics.PushState();
	graphics::Shape cClip;
	cClip.Rectangle( cHours );
	cGraphics.SetClip( cClip );

	pcLook->DrawScheduleGrid( cGraphics, this, cGrid, vMidnight, m->m_vHourHeight, m->m_nSlotMinutes, nViewState );

	graphics::GFont cSmall;
	cSmall.SetSize( int( cSmall.GetSize() * 0.85 ) );
	graphics::Colour cLabel( graphics::Colour::COL_TEXT );
	cLabel.m_nAlpha = 0.6;
	for( int h = 0; h <= 24; ++h )
	{
		const float y = floor( vMidnight + MinutesToY( h * 60, m->m_vHourHeight ) );
		if( y < cGrid.top - 10.0f || y > cGrid.bottom + 10.0f || h == 0 || h == 24 )
			continue;
		graphics::TextLayout cLayout;
		cLayout.SetText( HourLabel( h, m->m_b24Hour ) );
		cLayout.SetFont( cSmall );
		cLayout.SetSingleParagraphMode( true );
		cLayout.SetAlignment( graphics::TEXTLAYOUT_ALIGN_RIGHT );
		cLayout.SetVertAlignment( graphics::TEXTLAYOUT_ALIGN_MIDDLE );
		graphics::PenStyle cPen( cLabel );
		cGraphics.SetPen( cPen );
		cGraphics.DrawTextLayout( Rect( cBounds.left + 2.0f, y - 8.0f, cGrid.left - 8.0f, y + 8.0f ), cLayout );
	}

	// The chosen slot (clicked, or moved to with the keys), with the focus
	// ring when the day has the focus
	if( m->m_nSelected < 0 && m->m_nCursor >= 0 && IsEnabled() )
	{
		Rect cSlot( cGrid.left + 2.0f, floor( vMidnight + MinutesToY( m->m_nCursor, m->m_vHourHeight ) ) + 1.0f,
			    cGrid.right - 2.0f, floor( vMidnight + MinutesToY( m->m_nCursor + m->m_nSlotMinutes, m->m_vHourHeight ) ) - 1.0f );
		pcLook->DrawSelectionMarquee( cGraphics, this, cSlot, nViewState );
		if( bFocus )
		{
			Rect cRing = cSlot;
			cRing.Resize( -2.0f, -2.0f, 2.0f, 2.0f );
			pcLook->DrawFocusRing( cGraphics, this, cRing, nViewState );
		}
	}

	// The events
	std::vector<Private::Block> cBlocks = m->Blocks( cBounds );
	for( size_t i = 0; i < cBlocks.size(); ++i )
	{
		const Event& e = m->m_cEvents[cBlocks[i].nIndex];
		uint32 nState = nViewState;
		if( e.nId == m->m_nSelected )
			nState |= ControlLook::STATE_SELECTED;
		if( e.nId == m->m_nHover )
			nState |= ControlLook::STATE_HOVER;
		if( !IsEnabled() )
			nState |= ControlLook::STATE_DISABLED;
		const String cTime = time_label( minute_of_day( e.cStart ), m->m_b24Hour ) + " - " + time_label( minute_of_day( e.cEnd ), m->m_b24Hour );
		// Scrolled partly out of sight, the block starts at the top of the
		// grid, so its title still shows
		Rect cFrame = cBlocks[i].cFrame;
		if( cFrame.top < cGrid.top && cFrame.bottom > cGrid.top + MIN_EVENT_HEIGHT )
			cFrame.top = cGrid.top - 3.0f;	// Its rounded top out of sight
		pcLook->DrawEventBlock( cGraphics, this, cFrame, e.cColour, e.cTitle, cTime, nState );
	}

	// Now, when the day is today
	const DateTime cNow = DateTime::Now();
	if( day_key( cNow ) == day_key( m->m_cDate ) )
	{
		const float y = floor( vMidnight + MinutesToY( minute_of_day( cNow ), m->m_vHourHeight ) ) + 0.5f;
		pcLook->DrawNowLine( cGraphics, this, Rect( cGrid.left - 4.0f, y, cGrid.right, y ), nViewState );
	}
	cGraphics.PopState();

	// The all-day strip, over the top
	std::vector<Private::Block> cChips = m->Chips( cBounds );
	for( size_t i = 0; i < cChips.size(); ++i )
	{
		const Event& e = m->m_cEvents[cChips[i].nIndex];
		uint32 nState = nViewState;
		if( e.nId == m->m_nSelected )
			nState |= ControlLook::STATE_SELECTED;
		if( e.nId == m->m_nHover )
			nState |= ControlLook::STATE_HOVER;
		if( !IsEnabled() )
			nState |= ControlLook::STATE_DISABLED;
		pcLook->DrawEventBlock( cGraphics, this, cChips[i].cFrame, e.cColour, e.cTitle, "", nState );
	}
	if( !cChips.empty() )
	{
		graphics::TextLayout cLayout;
		cLayout.SetText( "All day" );
		cLayout.SetFont( cSmall );
		cLayout.SetSingleParagraphMode( true );
		cLayout.SetAlignment( graphics::TEXTLAYOUT_ALIGN_RIGHT );
		cLayout.SetVertAlignment( graphics::TEXTLAYOUT_ALIGN_MIDDLE );
		graphics::PenStyle cPen( cLabel );
		cGraphics.SetPen( cPen );
		cGraphics.DrawTextLayout( Rect( cBounds.left + 2.0f, cBounds.top, cGrid.left - 8.0f, cGrid.top - 1.0f ), cLayout );
	}
}

void DayView::MouseDown( const Point& cPosition, uint32 nButtons )
{
	MakeFocus();
	if( nButtons != 1 || !IsEnabled() )
	{
		View::MouseDown( cPosition, nButtons );
		return;
	}
	const Rect cBounds = GetBounds();
	const int nEvent = m->EventAt( cBounds, cPosition );
	if( nEvent >= 0 )
	{
		const bigtime_t nNow = get_system_time();
		const bool bDouble = nEvent == m->m_nLastClickEvent && nNow - m->m_nLastClickTime < DOUBLE_CLICK_TIME;
		m->m_nLastClickEvent = bDouble ? -1 : nEvent;
		m->m_nLastClickTime = nNow;
		SelectEvent( nEvent );
		m->m_cClickHandlers( nEvent );
		if( bDouble )
			m->m_cDoubleClickHandlers( nEvent );
		return;
	}

	m->m_nLastClickEvent = -1;
	const Rect cGrid = m->GridFrame( cBounds );
	if( cGrid.DoIntersect( cPosition ) )
	{
		const int nMinutes = int( YToMinutes( cPosition.y - m->MidnightY( cBounds ), m->m_vHourHeight, m->m_nSlotMinutes ) );
		m->m_nSelected = -1;
		m->m_nCursor = nMinutes;
		Invalidate();
		Flush();
		DateTime cTime( m->m_cDate.GetYear(), m->m_cDate.GetMonth(), m->m_cDate.GetDay() );
		cTime.SetTime( nMinutes / 60, nMinutes % 60, 0, 0 );
		m->m_cSlotHandlers( cTime );
		return;
	}
	View::MouseDown( cPosition, nButtons );
}

void DayView::MouseMove( const Point& cPosition, int nCode, uint32 nButtons, Message* pcData )
{
	const int nHover = nCode == MOUSE_EXITED || !IsEnabled() ? -1 : m->EventAt( GetBounds(), cPosition );
	if( nHover != m->m_nHover )
	{
		m->m_nHover = nHover;
		Invalidate();
		Flush();
	}
	View::MouseMove( cPosition, nCode, nButtons, pcData );
}

void DayView::WheelMoved( const Point& cDelta )
{
	const float vMax = std::max( 0.0f, m->DayHeight() - ( m->GridFrame( GetBounds() ).Height() + 1.0f ) );
	m->m_vScroll = std::max( 0.0f, std::min( vMax, ( float )floor( m->m_vScroll + cDelta.y * m->m_vHourHeight / 2.0f ) ) );
	m->m_pcScrollBar->SetValue( m->m_vScroll, false );
	m->m_nHover = -1;
	Invalidate();
	Flush();
}

void DayView::Activated( bool bIsActive )
{
	// The selection's colours and the keyboard's slot follow the focus
	Invalidate();
	Flush();
	View::Activated( bIsActive );
}

void DayView::KeyDown( const char* pzString, const char* pzRawString, uint32 nQualifiers )
{
	if( !IsEnabled() || pzString[1] != '\0' )
	{
		View::KeyDown( pzString, pzRawString, nQualifiers );
		return;
	}
	const Rect cBounds = GetBounds();
	std::vector<int> cOrder = m->Order( cBounds );
	int nAt = -1;
	for( size_t i = 0; i < cOrder.size(); ++i )
		if( cOrder[i] == m->m_nSelected )
			nAt = i;

	// Keep the keyboard's slot or event in sight
	auto show_minutes = [this]( int nMinutes, int nEnd ) {
		const Rect cGrid = m->GridFrame( GetBounds() );
		const float vVisible = cGrid.Height() + 1.0f;
		const float vTop = MinutesToY( nMinutes, m->m_vHourHeight ), vBottom = MinutesToY( nEnd, m->m_vHourHeight );
		if( vTop < m->m_vScroll )
			m->m_vScroll = floor( vTop );
		else if( vBottom > m->m_vScroll + vVisible )
			m->m_vScroll = ceil( vBottom - vVisible );
		const float vMax = std::max( 0.0f, m->DayHeight() - vVisible );
		m->m_vScroll = std::max( 0.0f, std::min( vMax, m->m_vScroll ) );
		m->m_pcScrollBar->SetValue( m->m_vScroll, false );
	};
	auto select = [&]( int nId ) {
		SelectEvent( nId );
		const int i = m->IndexOf( nId );
		if( i >= 0 && !m->m_cEvents[i].bAllDay )
		{
			double vStart = 0.0, vEnd = 0.0;
			if( m->SpanOnDay( m->m_cEvents[i], &vStart, &vEnd ) )
				show_minutes( int( vStart ), int( vEnd ) );
		}
		m->m_cClickHandlers( nId );
		Invalidate();
		Flush();
	};

	switch( pzString[0] )
	{
		case VK_TAB:
			if( cOrder.empty() )
				break;	// To the next view
			if( nQualifiers & QUAL_SHIFT )
			{
				if( nAt > 0 )
				{
					select( cOrder[nAt - 1] );
					return;
				}
			}
			else if( nAt + 1 < ( int )cOrder.size() )
			{
				select( cOrder[nAt + 1] );
				return;
			}
			break;	// Off the end: to the next view
		case VK_UP_ARROW:
		case VK_DOWN_ARROW:
		{
			const int nStep = pzString[0] == VK_UP_ARROW ? -m->m_nSlotMinutes : m->m_nSlotMinutes;
			int nCursor = m->m_nCursor;
			if( m->m_nSelected >= 0 )
			{
				// From the selected event's start
				const int i = m->IndexOf( m->m_nSelected );
				double vStart = 8 * 60, vEnd = 0.0;
				if( i >= 0 )
					m->SpanOnDay( m->m_cEvents[i], &vStart, &vEnd );
				nCursor = int( vStart ) - int( vStart ) % m->m_nSlotMinutes;
			}
			else if( nCursor < 0 )
				nCursor = int( YToMinutes( m->m_vScroll + m->m_vHourHeight / 4.0f, m->m_vHourHeight, m->m_nSlotMinutes ) ) - nStep;
			nCursor = std::max( 0, std::min( MINUTES_PER_DAY - m->m_nSlotMinutes, nCursor + nStep ) );
			m->m_nSelected = -1;
			m->m_nCursor = nCursor;
			show_minutes( nCursor, nCursor + m->m_nSlotMinutes );
			Invalidate();
			Flush();
			return;
		}
		case VK_ENTER:
			if( m->m_nSelected >= 0 )
			{
				m->m_cDoubleClickHandlers( m->m_nSelected );
				return;
			}
			if( m->m_nCursor >= 0 )
			{
				DateTime cTime( m->m_cDate.GetYear(), m->m_cDate.GetMonth(), m->m_cDate.GetDay() );
				cTime.SetTime( m->m_nCursor / 60, m->m_nCursor % 60, 0, 0 );
				m->m_cSlotHandlers( cTime );
				return;
			}
			break;
		case VK_ESCAPE:
			if( m->m_nSelected >= 0 || m->m_nCursor >= 0 )
			{
				m->m_nSelected = -1;
				m->m_nCursor = -1;
				Invalidate();
				Flush();
				return;
			}
			break;
	}
	View::KeyDown( pzString, pzRawString, nQualifiers );
}

Point DayView::GetPreferredSize( bool bLargest ) const
{
	if( bLargest )
		return Point( COORD_MAX, COORD_MAX );
	return Point( GUTTER_WIDTH + 200.0f, m->m_vHourHeight * 4.0f );
}
