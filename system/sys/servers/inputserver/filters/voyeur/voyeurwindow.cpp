

#include <syllable/types.h>
#include <syllable/kernel.h>

#include <gui/window.h>
#include <gui/textview.h>
#include <gui/rect.h>
#include <util/message.h>

#include "voyeurwindow.h"


using namespace os;

enum
{
	VOYEUR_TIMER = 1,
	M_VOYEUR_TOGGLE = 1000
};

static const bigtime_t FLUSH_INTERVAL = 100000;		/* 100 ms */
static const size_t MAX_PENDING = 65536;			/* text waiting for the view, at most */
static const int MAX_LINES = 2000;					/* the view is cleared beyond this */

VoyeurWindow::VoyeurWindow( const Rect& cFrame )
	: Window(cFrame, "InputServer Voyeur", "InputServer Voyeur", 0, ALL_DESKTOPS),
	  m_cBufferLock( "voyeur_buffer" ), m_bShown( true ), m_nLines( 0 )
{
	m_pcView = new TextView(GetBounds(), "Voyeur View", "", CF_FOLLOW_ALL, WID_FULL_UPDATE_ON_RESIZE | WID_WILL_DRAW);
	m_pcView->SetMultiLine(true);
	m_pcView->SetReadOnly(true);
	AddChild(m_pcView);
	AddTimer( this, VOYEUR_TIMER, FLUSH_INTERVAL, false );
}

VoyeurWindow::~VoyeurWindow()
{
	/* m_pcView is a child: the window deletes it */
}

void VoyeurWindow::Append( const char* pzText )
{
	if( !m_bShown )
		return;		/* nobody is looking */
	m_cBufferLock.Lock();
	if( m_cBuffer.size() < MAX_PENDING )
		m_cBuffer += pzText;
	m_cBufferLock.Unlock();
}

void VoyeurWindow::Toggle()
{
	PostMessage( M_VOYEUR_TOGGLE, this );
}

bool VoyeurWindow::OkToQuit()
{
	/* The close button: hide, don't quit (the filter still points here) */
	if( m_bShown )
	{
		m_bShown = false;
		Hide();
	}
	return false;
}

void VoyeurWindow::HandleMessage( Message* pcMessage )
{
	if( pcMessage->GetCode() != M_VOYEUR_TOGGLE )
	{
		Window::HandleMessage( pcMessage );
		return;
	}
	if( m_bShown )
	{
		m_bShown = false;
		Hide();
	}
	else
	{
		m_bShown = true;
		Show();
		MakeFocus();
	}
}

void VoyeurWindow::TimerTick( int nID )
{
	if( nID != VOYEUR_TIMER )
		return;
	std::string cText;
	m_cBufferLock.Lock();
	cText.swap( m_cBuffer );
	m_cBufferLock.Unlock();
	if( cText.empty() || !m_bShown )
		return;

	for( size_t i = 0; i < cText.size(); i++ )
		if( cText[i] == '\n' )
			m_nLines++;
	if( m_nLines > MAX_LINES )
	{
		m_pcView->Clear( false );
		m_nLines = 0;
	}
	m_pcView->Insert( cText.c_str(), false );
}
