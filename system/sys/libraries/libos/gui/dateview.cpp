#include "gui/dateview.h"
#include <gui/point.h>
#include <gui/button.h>
#include <util/application.h>
#include <gui/guidefines.h>
#include <graphics/controllook.h>
#include <graphics/graphics.h>

using namespace os;

//Static months of year
const static os::String MonthsOfYear[13] = {"","January","February","March","April","May","June","July","August","September","October","November","December"};

// Handler ids for on_changed(), above View's own
static const HandlerId FIRST_DATEVIEW_HANDLER = 0x50000000;

/* A small flat button with one arrow (a month) or two (a year) */
class DateView::NavButton : public os::Button
{
public:
	NavButton( const os::String& cName, os::Message* pcMsg, graphics::ControlLook::ArrowDirection eDirection, bool bDouble )
		: os::Button( os::Rect( 0, 0, 1, 1 ), cName, "", pcMsg )
	{
		m_eDirection = eDirection;
		m_bDouble = bDouble;
		SetStyle( STYLE_FLAT );
	}

	os::Point GetPreferredSize( bool bLargest ) const
	{
		return os::Point( m_bDouble ? 30.0f : 26.0f, 26.0f );
	}

	void Paint( const os::Rect& cUpdateRect, graphics::Graphics& cGraphics )
	{
		graphics::ControlLook* pcLook = graphics::ControlLook::Get();
		const uint32 nState = GetLookState();
		const os::Rect cBounds = GetBounds();
		pcLook->DrawButton( cGraphics, this, cBounds, nState );

		// The arrow (or two, a little apart) in the middle
		const float vSize = 10.0f;
		const float vCx = cBounds.left + ( cBounds.Width() + 1.0f ) / 2.0f;
		const float vCy = cBounds.top + ( cBounds.Height() + 1.0f ) / 2.0f;
		const uint32 nArrow = nState & graphics::ControlLook::STATE_DISABLED;
		if( m_bDouble )
		{
			pcLook->DrawArrow( cGraphics, this, os::Rect( vCx - vSize + 1.0f, vCy - vSize / 2.0f, vCx + 1.0f, vCy + vSize / 2.0f ), m_eDirection, nArrow );
			pcLook->DrawArrow( cGraphics, this, os::Rect( vCx - 1.0f, vCy - vSize / 2.0f, vCx + vSize - 1.0f, vCy + vSize / 2.0f ), m_eDirection, nArrow );
		}
		else
			pcLook->DrawArrow( cGraphics, this, os::Rect( vCx - vSize / 2.0f, vCy - vSize / 2.0f, vCx + vSize / 2.0f, vCy + vSize / 2.0f ), m_eDirection, nArrow );
		if( nState & graphics::ControlLook::STATE_FOCUSED )
			pcLook->DrawFocusRing( cGraphics, this, cBounds, nState );
	}

private:
	graphics::ControlLook::ArrowDirection m_eDirection;
	bool m_bDouble;
};

class DateView::Private
{
public:
	Private()
	{
		m_pcParent = NULL;
		m_cDate = os::DateTime::Now();
		m_nNextId = FIRST_DATEVIEW_HANDLER;
	}

	void UpdateLabel()
	{
		m_pcLabel->SetString( MonthsOfYear[m_nMonth] + os::String().Format( " %d", m_nYear ) );
	}

	os::Messenger* m_pcParent;
	os::DateTime m_cDate;
	int m_nMonth;
	int m_nYear;
	os::StringView* m_pcLabel;
	os::Button* m_apcButtons[4];
	os::HLayoutNode* m_pcRoot;
	HandlerId m_nNextId;
	CallbackList<int, int> m_cChangeHandlers;
};

DateView::DateView(const os::DateTime& date,os::Messenger* pcTarget) : os::LayoutView(os::Rect(0,0,1,1),"",NULL,os::CF_FOLLOW_NONE, WID_TRANSPARENT | WID_FULL_UPDATE_ON_RESIZE)
{
	m = new Private;
	m->m_cDate = date;
	m->m_nMonth = date.GetMonth();
	m->m_nYear = date.GetYear();
	pcTarget == NULL ? m->m_pcParent = new os::Messenger(os::Application::GetInstance()) : m->m_pcParent = pcTarget;
	_Layout();
}

DateView::~DateView()
{
	delete m;
}

void DateView::AllAttached()
{
	LayoutView::AllAttached();
	for( int i = 0; i < 4; ++i )
		m->m_apcButtons[i]->SetTarget( this );
}

void DateView::_Layout()
{
	// "December 2026", then the buttons: year back, month back, month on, year on
	m->m_pcLabel = new os::StringView( os::Rect( 0, 0, 1, 1 ), "display_string", "", os::DTF_ALIGN_LEFT );
	m->m_pcLabel->SetStyle( os::StringView::STYLE_HEADING );
	m->m_pcLabel->SetAccelShown( false );
	m->UpdateLabel();
	m->m_pcLabel->SetMinPreferredSize( 13 );

	m->m_apcButtons[0] = new NavButton( "year_prev", new os::Message( M_YEAR_PREV ), graphics::ControlLook::ARROW_LEFT, true );
	m->m_apcButtons[1] = new NavButton( "month_prev", new os::Message( M_MONTH_PREV ), graphics::ControlLook::ARROW_LEFT, false );
	m->m_apcButtons[2] = new NavButton( "month_next", new os::Message( M_MONTH_NEXT ), graphics::ControlLook::ARROW_RIGHT, false );
	m->m_apcButtons[3] = new NavButton( "year_next", new os::Message( M_YEAR_NEXT ), graphics::ControlLook::ARROW_RIGHT, true );

	m->m_pcRoot = new os::HLayoutNode( "dateview_root" );
	m->m_pcRoot->SetBorders( os::Rect( 4, 2, 2, 2 ) );
	m->m_pcRoot->AddChild( m->m_pcLabel, 1.0f );
	for( int i = 0; i < 4; ++i )
		m->m_pcRoot->AddChild( m->m_apcButtons[i], 0.0f );
	SetRoot( m->m_pcRoot );
}

// Step by nMonths (12 for a year), and tell everyone
void DateView::_Step( int nMonths )
{
	int nIndex = m->m_nYear * 12 + ( m->m_nMonth - 1 ) + nMonths;
	m->m_nYear = nIndex / 12;
	m->m_nMonth = nIndex % 12 + 1;
	m->UpdateLabel();

	os::Message cMsg( ( nMonths % 12 ) == 0 ? M_YEAR_CHANGED : M_MONTH_CHANGED );
	cMsg.AddObject( "date", os::DateTime( m->m_nYear, m->m_nMonth, 1 ) );
	m->m_pcParent->SendMessage( &cMsg );
	m->m_cChangeHandlers( m->m_nYear, m->m_nMonth );
}

void DateView::HandleMessage(os::Message* pcMessage)
{
	switch (pcMessage->GetCode())
	{
		case M_YEAR_NEXT:
			_Step( 12 );
			break;
		case M_YEAR_PREV:
			_Step( -12 );
			break;
		case M_MONTH_NEXT:
			_Step( 1 );
			break;
		case M_MONTH_PREV:
			_Step( -1 );
			break;
		default:
			LayoutView::HandleMessage( pcMessage );
			break;
	}
}

int DateView::GetMonth() const
{
	return m->m_nMonth;
}

int DateView::GetYear() const
{
	return m->m_nYear;
}

void DateView::SetDate( const os::DateTime& cDate )
{
	m->m_cDate = cDate;
	m->m_nMonth = cDate.GetMonth();
	m->m_nYear = cDate.GetYear();
	m->UpdateLabel();
}

void DateView::SetMessageTarget(os::Messenger* pcTarget)
{
	pcTarget == NULL ? m->m_pcParent = new os::Messenger(os::Application::GetInstance()) : m->m_pcParent = pcTarget;	
}

HandlerId DateView::on_changed( ChangeHandler fnHandler )
{
	return m->m_cChangeHandlers.Add( fnHandler, fnHandler ? m->m_nNextId++ : 0 );
}

bool DateView::remove_handler( HandlerId nId )
{
	if( m->m_cChangeHandlers.Remove( nId ) )
		return true;
	return View::remove_handler( nId );
}
