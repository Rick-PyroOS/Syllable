#include <stdlib.h>
#include <math.h>
#include <gui/calendarview.h>
#include <util/application.h>
#include <graphics/controllook.h>
#include <graphics/graphics.h>
#include <graphics/gfont.h>
#include <graphics/textlayout.h>
#include <graphics/penstyle.h>

const static os::String DaysOfTheWeek[7] = {"Sun","Mon","Tue","Wed","Thu","Fri","Sat"};
const static int days_in_month[13] = { 0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };

using namespace os;

// Handler ids for on_date_invoked(), above View's own
static const HandlerId FIRST_CALENDAR_HANDLER = 0x50000000;
// A day's cell, and the calendar's padding
static const float DAY_WIDTH = 34.0f;
static const float DAY_HEIGHT = 30.0f;
static const float CALENDAR_PADDING = 10.0f;

static int month_length( int nYear, int nMonth )
{
	if( nMonth == 2 && ( ( nYear % 4 == 0 && nYear % 100 != 0 ) || nYear % 400 == 0 ) )
		return 29;
	return days_in_month[nMonth];
}

// Text in the middle of cRect, in cColour; bSmall for the days of the week
static void draw_centred( graphics::Graphics& cGraphics, const os::Rect& cRect, const os::String& cText, const graphics::Colour& cColour, bool bSmall, bool bBold )
{
	graphics::TextLayout cLayout;
	cLayout.SetText( cText );
	graphics::GFont cFont;
	if( bSmall )
		cFont.SetSize( int( cFont.GetSize() * 0.85 ) );
	if( bBold )
		cFont.SetWeight( graphics::FONT_WEIGHT_SEMIBOLD );
	cLayout.SetFont( cFont );
	cLayout.SetSingleParagraphMode( true );
	cLayout.SetAlignment( graphics::TEXTLAYOUT_ALIGN_CENTER );
	cLayout.SetVertAlignment( graphics::TEXTLAYOUT_ALIGN_MIDDLE );
	graphics::PenStyle cPen( cColour );
	cGraphics.SetPen( cPen );
	cGraphics.DrawTextLayout( cRect, cLayout );
}

// The text colour a step towards the window's colour
static graphics::Colour quiet_text( double vMix )
{
	graphics::Colour cText( graphics::Colour::COL_TEXT );
	graphics::Colour cNormal( graphics::Colour::COL_NORMAL );
	cText.m_nRed = cText.m_nRed * ( 1.0 - vMix ) + cNormal.m_nRed * vMix;
	cText.m_nGreen = cText.m_nGreen * ( 1.0 - vMix ) + cNormal.m_nGreen * vMix;
	cText.m_nBlue = cText.m_nBlue * ( 1.0 - vMix ) + cNormal.m_nBlue * vMix;
	return cText;
}


class CalendarView::Private
{
public:
	Private()
	{
		m_pcParent = NULL;
		m_bOwnParent = false;
		m_pcDateView = NULL;
		m_nNextId = FIRST_CALENDAR_HANDLER;
	}

	os::DateTime m_cDate;		// The chosen date
	int m_nShownYear;			// The month on show
	int m_nShownMonth;
	os::TableView* m_pcView;
	os::DateView* m_pcDateView;
	os::Messenger* m_pcParent;
	bool m_bOwnParent;
	bool m_bShowDate;
	HandlerId m_nNextId;
	CallbackList<const os::DateTime&> m_cDateHandlers;
};


class CalendarView::DayView : public os::View
{
public:	
	DayView(const os::String&);

	//LibSyllable functions
	public:	
		void Paint(const os::Rect&);
		void Paint(const os::Rect&, graphics::Graphics& cGraphics);
		void MouseMove( const os::Point& cNewPos, int nCode, uint32 nButtons, os::Message* pcData );
		void FrameSized( const os::Point & cDelta );		
		void MouseDown( const os::Point& cPosition, uint32 nButtons );		
		void MouseUp( const os::Point& cPosition, uint32 nButtons, os::Message* pcData );		
		os::Point GetPreferredSize( bool bLargest ) const;

	public:
		void SetWeekend(bool week);
		void SetCurrentDay(bool current);
		void SetSelected(bool selected);
		void SetMessenger(const os::Messenger&);
		
		void SetString(const os::String& c);	
		os::String GetString();
	
		bool IsWeekend();
		bool IsCurrentDay();
		bool IsSelected();
		bool IsMouseOver();

	private:
		bool m_bIsWeekend;
		bool m_bIsSelected;
		bool m_bIsCurrentDay;
		bool m_bMouseOver;
		bool m_bPressed;
		os::String m_cDayString;
		os::Messenger cParent;	
};

class CalendarView::DOWView : public os::View
{
	public:
		DOWView(const os::String&);
		void FrameSized( const os::Point & cDelta );
		void Paint(const os::Rect& c);		
		void Paint(const os::Rect& c, graphics::Graphics& cGraphics);		
		os::Point GetPreferredSize( bool bLargest ) const;
};	


CalendarView::DOWView::DOWView(const os::String& cName) : os::View(os::Rect(),cName, CF_FOLLOW_NONE, WID_WILL_DRAW | WID_TRANSPARENT | WID_FULL_UPDATE_ON_RESIZE)
{
}

void CalendarView::DOWView::Paint(const os::Rect& c)
{
	// Drawn in Paint( const Rect&, graphics::Graphics& )
}

void CalendarView::DOWView::Paint(const os::Rect& c, graphics::Graphics& cGraphics)
{
	draw_centred( cGraphics, GetBounds(), GetName(), quiet_text( 0.45 ), true, true );
}

os::Point CalendarView::DOWView::GetPreferredSize( bool bLargest ) const
{
	if( bLargest )
		return os::Point( COORD_MAX, 22.0f );
	return os::Point( DAY_WIDTH, 22.0f );
}

void CalendarView::DOWView::FrameSized( const os::Point & cDelta )
{
	Invalidate();
	Flush();
}


CalendarView::DayView::DayView(const os::String& cName) : os::View(os::Rect(0,0,1,1),cName,os::CF_FOLLOW_ALL, WID_WILL_DRAW | WID_TRANSPARENT | WID_FULL_UPDATE_ON_RESIZE)
{
	m_bIsWeekend = false;
	m_bIsSelected = false;
	m_bIsCurrentDay = false;
	m_bMouseOver = false;
	m_bPressed = false;
}

void CalendarView::DayView::Paint(const os::Rect&)
{
	// Drawn in Paint( const Rect&, graphics::Graphics& ), by the control look
}

void CalendarView::DayView::Paint(const os::Rect&, graphics::Graphics& cGraphics)
{
	if( m_cDayString.empty() )
		return;

	uint32 nState = 0;
	if( m_bIsSelected )
		nState |= graphics::ControlLook::STATE_SELECTED;
	if( m_bIsCurrentDay )
		nState |= graphics::ControlLook::STATE_CHECKED;
	if( m_bMouseOver )
		nState |= graphics::ControlLook::STATE_HOVER;
	if( m_bPressed )
		nState |= graphics::ControlLook::STATE_ACTIVE;
	graphics::ControlLook::Get()->DrawCalendarDay( cGraphics, this, GetBounds(), nState );

	graphics::Colour cColour( graphics::Colour::COL_TEXT );
	if( m_bIsSelected )
		cColour = graphics::Colour( graphics::Colour::COL_SELECTION_TEXT );
	else if( m_bIsWeekend )
		cColour = quiet_text( 0.35 );
	draw_centred( cGraphics, GetBounds(), m_cDayString, cColour, false, m_bIsSelected || m_bIsCurrentDay );
}

os::Point CalendarView::DayView::GetPreferredSize( bool bLargest ) const
{
	if( bLargest )
		return os::Point( COORD_MAX, COORD_MAX );
	return os::Point( DAY_WIDTH, DAY_HEIGHT );
}

void CalendarView::DayView::SetWeekend(bool week)
{
	m_bIsWeekend = week;
	Invalidate();
}

void CalendarView::DayView::SetCurrentDay(bool current)
{
	m_bIsCurrentDay = current;
	Invalidate();
}

void CalendarView::DayView::SetSelected(bool selected)
{
	if( selected != m_bIsSelected )
	{
		m_bIsSelected = selected;
		Invalidate();
	}
}

void CalendarView::DayView::SetMessenger(const os::Messenger& c)
{
	cParent = c;
}

void CalendarView::DayView::MouseDown( const os::Point& cPosition, uint32 nButtons )
{
	if( nButtons == 0x01 && !m_cDayString.empty() )
	{
		m_bPressed = true;
		Invalidate();
		Flush();
		return;
	}
	View::MouseDown( cPosition, nButtons );
}

void CalendarView::DayView::MouseUp( const os::Point& cPosition, uint32 nButtons, os::Message* pcData )
{
	if( !m_bPressed )
	{
		View::MouseUp( cPosition, nButtons, pcData );
		return;
	}
	m_bPressed = false;
	Invalidate();
	Flush();
	if( GetBounds().DoIntersect( cPosition ) )
	{
		os::Message cMsg( M_CALENDAR_DATE_INVOKED );
		cMsg.AddInt32( "day", atoi( m_cDayString.c_str() ) );
		cParent.SendMessage( &cMsg );
	}
}

void CalendarView::DayView::MouseMove( const os::Point& cNewPos, int nCode, uint32 nButtons, os::Message* pcData )
{
	const bool bOver = !m_cDayString.empty() && nCode != os::MOUSE_EXITED && GetBounds().DoIntersect( cNewPos );
	if( bOver != m_bMouseOver )
	{
		m_bMouseOver = bOver;
		Invalidate();
		Flush();
	}
	View::MouseMove( cNewPos, nCode, nButtons, pcData );
}

void CalendarView::DayView::FrameSized( const os::Point & cDelta )
{
	View::FrameSized(cDelta);
	Invalidate();
	Flush();
}

void CalendarView::DayView::SetString(const os::String& c)
{
	m_cDayString = c;
	if( c.empty() )
		m_bMouseOver = false;
	Invalidate();
}

os::String CalendarView::DayView::GetString()
{
	return (m_cDayString);
}

bool CalendarView::DayView::IsWeekend()
{
	return m_bIsWeekend;
}

bool CalendarView::DayView::IsCurrentDay()
{
	return m_bIsCurrentDay;
}

bool CalendarView::DayView::IsSelected()
{
	return m_bIsSelected;
}

bool CalendarView::DayView::IsMouseOver()
{
	return m_bMouseOver;
}


CalendarView::CalendarView(const os::Rect& cRect,const os::String& cName,os::Messenger* parent,const os::DateTime& date, bool bShowDateView,uint32 nResizeMask, uint32 nFlags) : os::LayoutView(cRect,cName,NULL,nResizeMask,( nFlags | WID_TRANSPARENT | WID_FULL_UPDATE_ON_RESIZE ) & ~WID_CLEAR_BACKGROUND)
{
	m = new Private();
	m->m_cDate = date;
	m->m_nShownYear = date.GetYear();
	m->m_nShownMonth = date.GetMonth();
	
	if (parent)
		m->m_pcParent = parent;
	else
	{
		m->m_pcParent = new os::Messenger(os::Application::GetInstance());
		m->m_bOwnParent = true;
	}
	m->m_bShowDate = bShowDateView;
	
	_Layout();
	Update();
}

CalendarView::~CalendarView()
{
	if( m->m_bOwnParent )
		delete m->m_pcParent;
	delete m;
}


void CalendarView::AllAttached()
{
	LayoutView::AllAttached();
	os::Messenger cMessenger(this);
	for (int i=0; i<7; i++)
	{
		for (int j=1; j<7; j++)
		{
			os::TableCell* cell = m->m_pcView->GetCell(i,j);
			DayView* view = dynamic_cast<DayView*> (cell->GetView());
			view->SetMessenger(cMessenger);
		}
	}
	if (m->m_pcDateView)
		m->m_pcDateView->SetMessageTarget(new os::Messenger(this));
}


void CalendarView::SetDate(const os::DateTime& cDate)
{
	m->m_cDate = cDate;
	m->m_nShownYear = cDate.GetYear();
	m->m_nShownMonth = cDate.GetMonth();
	if( m->m_pcDateView != NULL )
		m->m_pcDateView->SetDate( cDate );
	Update();
}

os::DateTime CalendarView::GetDate() const
{
	return m->m_cDate;
}

void CalendarView::Update()
{
	const os::DateTime cFirst( m->m_nShownYear, m->m_nShownMonth, 1 );
	const int nFirstDay = cFirst.GetDayOfWeek();
	const int nDays = month_length( m->m_nShownYear, m->m_nShownMonth );
	const os::DateTime cNow = os::DateTime::Now();
	const bool bShowsToday = cNow.GetMonth() == m->m_nShownMonth && cNow.GetYear() == m->m_nShownYear;
	const bool bShowsChosen = m->m_cDate.GetMonth() == m->m_nShownMonth && m->m_cDate.GetYear() == m->m_nShownYear;

	// Row 0 holds the days of the week; the days start in row 1
	for (int j=1; j<7; j++)
	{
		for (int i=0; i<7; i++)
		{
			DayView* view = dynamic_cast<DayView*> (m->m_pcView->GetCell(i,j)->GetView());
			const int nDay = ( j - 1 ) * 7 + i - nFirstDay + 1;
			if( nDay < 1 || nDay > nDays )
			{
				view->SetString("");
				view->SetWeekend(false);
				view->SetCurrentDay(false);
				view->SetSelected(false);
				continue;
			}
			view->SetString(os::String().Format("%d",nDay));
			view->SetWeekend(i == 0 || i == 6);
			view->SetCurrentDay(bShowsToday && nDay == cNow.GetDay());
			view->SetSelected(bShowsChosen && nDay == m->m_cDate.GetDay());
		}
	}
	Flush();
}

void CalendarView::_DrawRoundedFrame( View* view )
{
	// The look draws the frame now (Paint( const Rect&, graphics::Graphics& ))
	Invalidate();
}
	
void CalendarView::Paint(const os::Rect& cRect)
{
	// Drawn in Paint( const Rect&, graphics::Graphics& ), by the control look
}

void CalendarView::Paint(const os::Rect& cRect, graphics::Graphics& cGraphics)
{
	// A rounded panel around the month
	os::Rect cBounds = GetBounds();
	cBounds.Floor();
	graphics::ControlLook::Get()->DrawGroupFrame( cGraphics, this, cBounds, os::Rect( 0.0f, 0.0f, -1.0f, -1.0f ), 0 );
}

HandlerId CalendarView::on_date_invoked( DateHandler fnHandler )
{
	return m->m_cDateHandlers.Add( fnHandler, fnHandler ? m->m_nNextId++ : 0 );
}

bool CalendarView::remove_handler( HandlerId nId )
{
	if( m->m_cDateHandlers.Remove( nId ) )
		return true;
	return View::remove_handler( nId );
}

void CalendarView::_Chosen( int nDay )
{
	m->m_cDate = os::DateTime( m->m_nShownYear, m->m_nShownMonth, nDay );
	Update();

	os::Message cMsg(M_CALENDAR_DATE_INVOKED);
	cMsg.AddObject("date",m->m_cDate);
	m->m_pcParent->SendMessage(&cMsg);
	m->m_cDateHandlers( m->m_cDate );
}

void CalendarView::HandleMessage(os::Message* pcMessage)
{
	switch (pcMessage->GetCode())
	{
		case M_MONTH_CHANGED:
		case M_YEAR_CHANGED:
		{
			// Show another month; the chosen date stays as it is
			m->m_nShownYear = m->m_pcDateView->GetYear();
			m->m_nShownMonth = m->m_pcDateView->GetMonth();
			Update();
			break;
		}
		
		case M_CALENDAR_DATE_INVOKED:
		{
			int32 day;
			if (pcMessage->FindInt32("day",&day) == 0)
				_Chosen( day );
			break;
		}

		default:
			LayoutView::HandleMessage( pcMessage );
			break;
	}
}

void CalendarView::_Layout()
{
	m->m_pcView = new os::TableView(os::Rect(),"table","",7,7,os::CF_FOLLOW_ALL);
	
	for (int i=0; i<7; i++)
	{
		m->m_pcView->SetChild(new DOWView(DaysOfTheWeek[i]),i,0);
	}
	
	for (int i=0; i<7; i++)
	{
		for (int j= 1; j<7; j++)
		{
			DayView* view = new DayView("");
			m->m_pcView->SetChild(view,i,j);
		} 
	}
	m->m_pcView->SetCellBorders( 1, 1, 1, 1 );
	
	os::VLayoutNode* root = new os::VLayoutNode("calendar_view_root");
	root->SetBorders( os::Rect( CALENDAR_PADDING, CALENDAR_PADDING - 2.0f, CALENDAR_PADDING, CALENDAR_PADDING ) );
	root->SetHAlignment(os::ALIGN_CENTER);
	root->SetVAlignment(os::ALIGN_CENTER);
	root->AddChild(m->m_pcDateView = new DateView(m->m_cDate),0.0f);
	root->AddChild(new os::VLayoutSpacer("",6,6));
	root->AddChild(m->m_pcView);
	SetRoot(root);
}
