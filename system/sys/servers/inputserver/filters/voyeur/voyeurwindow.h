

#ifndef _VOYEURWINDOW_H
#define _VOYEURWINDOW_H


#include <string>

#include <syllable/types.h>

#include <gui/window.h>
#include <gui/textview.h>
#include <gui/rect.h>
#include <util/locker.h>


using namespace os;

/* The Voyeur's window.  The filter runs on the input server's pipeline
 * thread and must never touch the window's views (they belong to the window
 * thread) or wait on it (that would stall all input).  So Append() only adds
 * text to a buffer under a small lock of its own, and a timer on the window
 * thread moves it into the TextView.
 *
 * Closing the window hides it instead of destroying it: the filter keeps a
 * pointer to it for as long as the add-on is loaded.  Ctrl+Alt+V shows it
 * again (Voyeur::Filter()). */
class VoyeurWindow : public Window
{
public:
	VoyeurWindow( const Rect& cFrame );
	~VoyeurWindow();
	
	/* Any thread */
	void Append( const char* pzText );
	bool IsShown() const { return m_bShown; }
	void Toggle();
	
	/* The window thread */
	virtual bool OkToQuit();
	virtual void HandleMessage( Message* pcMessage );
	virtual void TimerTick( int nID );
	
private:
	TextView*		m_pcView;
	Locker			m_cBufferLock;
	std::string		m_cBuffer;
	volatile bool	m_bShown;
	int				m_nLines;
};


#endif	// _VOYEURWINDOW_H
