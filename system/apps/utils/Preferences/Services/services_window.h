/*
 *  Services: start, stop and configure the services init_server runs.
 *
 *  A client of init_server through os::ServiceManager (libsyllable), as the
 *  service command is.  The list is kept up to date by
 *  ServiceManager::Watch(): this window gets M_SERVICES_CHANGED whenever a
 *  service changes, so nothing polls init.  Only the log pane uses a timer:
 *  once a second it reads the selected service's log file again if it
 *  changed (/var/log/services/NAME.log while syslogserver runs, or PATH for
 *  log = file:PATH), or asks init for its new lines (no syslogserver).
 *
 *  For the tests (init_test): Services --select NAME selects NAME once it is
 *  listed; --log-dump FILE writes what the log pane shows to FILE each time
 *  it changes ("service NAME", "pane LEFT TOP RIGHT BOTTOM": the text's
 *  place on screen, for a screendump; the label line; the text).
 */
#ifndef __F_SERVICES_WINDOW_H__
#define __F_SERVICES_WINDOW_H__

#include <string>
#include <map>
#include <sys/types.h>
#include <gui/window.h>
#include <gui/listview.h>
#include <gui/button.h>
#include <gui/checkbox.h>
#include <gui/dropdownmenu.h>
#include <gui/textview.h>
#include <gui/stringview.h>
#include <util/message.h>
#include <util/servicemanager.h>

class ServicesWindow : public os::Window
{
public:
	ServicesWindow( const os::Rect &cFrame );
	virtual ~ServicesWindow();

	virtual void HandleMessage( os::Message *pcMessage );
	virtual void TimerTick( int nID );
	virtual bool OkToQuit();
	void SetTestOptions( const std::string &cSelect, const std::string &cLogDump );

private:
	void Connect();
	void ServicesChanged( os::Message *pcMessage );
	void UpdateRow( const os::ServiceInfo &cInfo );
	os::ServiceInfo *Selected();
	void ShowSelection();
	void ShowLog( bool bForce );
	void ShowInitLog( os::ServiceInfo *pcInfo, bool bForce );
	void SetLogText( const std::string &cText );
	enum Action { START, STOP, RESTART };
	void Act( Action eAction, bool bWithDependents = false );
	void SetOption( bool bEnabled, bool bSetEnabled, const std::string &cRestart );
	void SetStatus( const std::string &cText );

	os::ServiceManager *m_pcManager;
	bool m_bInit;							/* init_server is running */
	bool m_bWatching;
	std::map<std::string, os::ServiceInfo> m_cServices;
	std::map<std::string, int> m_cRows;			/* name -> list row */
	std::string m_cSelected;

	/* The log pane: the file shown and what it was when last read */
	std::string m_cLogPath;
	std::string m_cLogFor;					/* the service it's for */
	off_t m_nLogSize;
	time_t m_nLogTime;
	int64 m_nLogSeq;						/* init's log: the newest line shown */
	std::string m_cLogText;
	std::string m_cWantSelected;			/* --select */
	std::string m_cLogDump;					/* --log-dump */

	os::ListView *m_pcList;
	os::Button *m_pcStart, *m_pcStop, *m_pcRestart;
	os::StringView *m_pcName, *m_pcDescription, *m_pcType, *m_pcControl, *m_pcRequires, *m_pcWants, *m_pcLastExit, *m_pcLogFile;
	os::CheckBox *m_pcEnabled;
	os::DropdownMenu *m_pcRestartPolicy;
	os::TextView *m_pcLog;
	os::StringView *m_pcStatus;
};

#endif /* __F_SERVICES_WINDOW_H__ */
