/*
 *  Services: start, stop and configure the services init_server runs.
 *
 *  A client of init_server through os::ServiceManager (libsyllable), as the
 *  service command is.  The list is kept up to date by
 *  ServiceManager::Watch(): this window gets M_SERVICES_CHANGED whenever a
 *  service changes, so nothing polls init.  Only the log pane uses a timer,
 *  to notice when the log file grows.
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

private:
	void Connect();
	void ServicesChanged( os::Message *pcMessage );
	void UpdateRow( const os::ServiceInfo &cInfo );
	os::ServiceInfo *Selected();
	void ShowSelection();
	void ShowLog( bool bForce );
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

	os::ListView *m_pcList;
	os::Button *m_pcStart, *m_pcStop, *m_pcRestart;
	os::StringView *m_pcName, *m_pcDescription, *m_pcType, *m_pcControl, *m_pcRequires, *m_pcWants, *m_pcLastExit, *m_pcLogFile;
	os::CheckBox *m_pcEnabled;
	os::DropdownMenu *m_pcRestartPolicy;
	os::TextView *m_pcLog;
	os::StringView *m_pcStatus;
};

#endif /* __F_SERVICES_WINDOW_H__ */
