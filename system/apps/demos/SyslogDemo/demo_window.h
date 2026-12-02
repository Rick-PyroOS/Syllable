/*
 *  SyslogDemo's window: a level, a line of text, and two buttons that log
 *  it, one through os::ServerLog and one through syslog().
 */
#ifndef __F_SYSLOGDEMO_DEMO_WINDOW_H__
#define __F_SYSLOGDEMO_DEMO_WINDOW_H__

#include <string>
#include <gui/window.h>
#include <gui/button.h>
#include <gui/dropdownmenu.h>
#include <gui/stringview.h>
#include <gui/textview.h>

class DemoWindow : public os::Window
{
public:
	DemoWindow( const os::Rect &cFrame );

	virtual void HandleMessage( os::Message *pcMessage );
	virtual bool OkToQuit();

	/* SyslogDemo --send TEXT: log TEXT through ServerLog as if the button
	   had been pressed (for the tests' screenshot) */
	void SendNow( const std::string &cText );

private:
	enum
	{
		M_LOG_SERVERLOG = 1,
		M_LOG_SYSLOG
	};

	void LogWithServerLog();
	void LogWithSyslog();
	void ShowResult( const char *pzHow, const std::string &cTag, int nLevel, bool bDelivered );

	os::DropdownMenu *m_pcLevel;
	os::TextView *m_pcText;
	os::Button *m_pcServerLog;
	os::Button *m_pcSyslog;
	os::StringView *m_pcStatus;
	os::StringView *m_pcFile;
	os::StringView *m_pcCommand;
	int m_nSent;
};

#endif /* __F_SYSLOGDEMO_DEMO_WINDOW_H__ */
