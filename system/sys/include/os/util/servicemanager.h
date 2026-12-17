/*  libsyllable.so - the highlevel API library for Syllable
 *
 *  os::ServiceManager: init_server's services, for programs
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */
#ifndef	__F_UTIL_SERVICEMANAGER_H__
#define	__F_UTIL_SERVICEMANAGER_H__

#include <string>
#include <vector>
#include <util/serverlink.h>
#include <util/serviceinfo.h>

namespace os
{
#if 0
}
#endif // Fool Emacs auto-indent

class Handler;

/** Lists, starts, stops and configures the services init_server runs.
 * \ingroup util libserver_client
 * \par Description:
 *	The client of init_server (its public port, l:init_server): the service
 *	command and the Services preferences use it.  One per program: Get()
 *	it, and Put() it when done, once for every Get().
 *
 *	Every call returns 0 or a negative errno and, when given a string, says
 *	why in it, in init's own words where init refused (-EPERM for a
 *	control = system service, -EBUSY for a stop that would leave running
 *	services without what they require, -ENOENT for no such service), or
 *	"init_server isn't running" and "init_server didn't answer".
 *
 *	Watch() sends a handler M_SERVICES_CHANGED whenever a service changes:
 *	the changed services' fields (ServiceInfo::ListFromMessage() reads
 *	them), "snapshot" (bool) set on one with every service, which comes
 *	first and again whenever the handler may have missed something.
 *
 *	A program that is an os::Application can follow the same changes
 *	without a ServiceManager: init posts them as the appserver event
 *	"os/Init/ServiceChanged" (os::Event) once the appserver is up.
 *
 * \par Example:
 * \code
 *	os::ServiceManager *pcInit = os::ServiceManager::Get();
 *	std::vector<os::ServiceInfo> cServices;
 *	std::string cReason;
 *	if( pcInit->ListServices( &cServices, &cReason ) < 0 )
 *		fprintf( stderr, "service: %s\n", cReason.c_str() );
 *	pcInit->Watch( this );		// M_SERVICES_CHANGED to this handler from now on
 *	...
 *	pcInit->Unwatch( this );
 *	pcInit->Put();
 * \endcode
 * \sa os::ServiceInfo, os::ServerLink, \ref init_protocol, \ref service_watch
 *****************************************************************************/
class ServiceManager : public ServerLink
{
public:
	/** What Watch() sends (init's INIT_SERVICE_CHANGED) */
	enum { M_SERVICES_CHANGED = 2000000209 };

	static ServiceManager *Get();
	void Put();

	/** Every service, in start order */
	status_t ListServices( std::vector<ServiceInfo> *pcList, std::string *pcReason = NULL );
	/** One service, with the fields only it has (port, exec, files) */
	status_t GetService( const std::string &cName, ServiceInfo *pcInfo, std::string *pcReason = NULL );
	/** The service names in start order */
	status_t GetOrder( std::vector<std::string> *pcNames, std::string *pcReason = NULL );

	status_t Start( const std::string &cName, std::string *pcReason = NULL );
	/** -EBUSY when running services require it: they are in *pcDependents.
	   bWithDependents stops them too. */
	status_t Stop( const std::string &cName, bool bWithDependents = false, std::string *pcReason = NULL,
				   std::vector<std::string> *pcDependents = NULL );
	status_t Restart( const std::string &cName, std::string *pcReason = NULL );
	/** cKey "enabled" (cValue yes/no, true/false, on/off, 1/0) or "restart"
	   (always, on-failure, never).  init writes it to the service's local
	   override file (*pcFile); *pcNote says when it takes effect. */
	status_t SetOption( const std::string &cName, const std::string &cKey, const std::string &cValue,
						std::string *pcNote = NULL, std::string *pcFile = NULL, std::string *pcReason = NULL );

	/** The running service's debug switch (<servers/libserver/debug.h>):
	   on or off until it exits (M_SERVER_SET_DEBUG, sent to the service
	   itself).  -ESRCH when it isn't running, -ENOSYS when it doesn't
	   handle the message.  GetDebug() only asks. */
	status_t SetDebug( const std::string &cName, bool bOn, std::string *pcReason = NULL );
	status_t GetDebug( const std::string &cName, bool *pbOn, std::string *pcReason = NULL );

	/** What Shutdown() asks for (the numbers the appserver's DR_CLOSE_WINDOWS
	   has always taken) */
	enum ShutdownMode { LOGOUT = 0, POWEROFF = 1, REBOOT = 2 };

	/** Ends the session (init asks the appserver to close the applications
	   and the servers to save the user's config) and, for POWEROFF and
	   REBOOT, stops every service in reverse order and powers off or
	   reboots.  Returns once init has taken it on (0), or -EALREADY (a
	   logout or shutdown is under way), -EINVAL, or -ENOENT when init isn't
	   running: then the caller should do what it did before init
	   (DR_CLOSE_WINDOWS to the appserver).  nCloseTimeout: seconds the
	   applications get to close (0: init's default).  pcStillOpen, with
	   LOGOUT only: wait until the session has ended, and get the
	   applications that hadn't closed in time.  Anyone may ask: init can't
	   yet tell who sent a message. */
	status_t Shutdown( int nMode, std::string *pcReason = NULL, std::vector<std::string> *pcStillOpen = NULL,
					   int nCloseTimeout = 0 );

	/** Who is logged in, for init to pass on at logout and shutdown: from the
	   program that runs the session (loginserver; dlogin under the old
	   boot).  cUser "": nobody. */
	status_t SetSession( const std::string &cUser, int nUid, int nGid, const std::string &cHome,
						 std::string *pcReason = NULL );
	status_t GetSession( std::string *pcUser, int *pnUid = NULL, int *pnGid = NULL, std::string *pcHome = NULL,
						 std::string *pcReason = NULL );

	/** One line of the log init keeps (the last 64 KB of each service's
	   output, and init's own lines, tag "init") */
	struct LogEntry
	{
		int64 m_nSeq;				/**< init's number for it: GetLog()'s nAfter */
		bigtime_t m_nTime;			/**< get_real_time() */
		int m_nLevel;				/**< syslog's: 0 emerg ... 7 debug */
		int m_nPid;
		std::string m_cTag;
		std::string m_cText;
	};
	/** The log init keeps of service cName ("init": init's own lines; "":
	   every service), oldest first: the last nTail lines (0: all it has),
	   only those after nAfter (a number GetLog() returned before: to follow
	   it).  *pnLast: the newest line's number (nAfter when there is none).
	   *pcLog: the service's log setting (syslog, none, file:PATH).  This is
	   init's buffer, there with or without syslogserver; the files
	   (/var/log/system.log, /var/log/services/) have more. */
	status_t GetLog( const std::string &cName, std::vector<LogEntry> *pcEntries, int nTail = 0, int64 nAfter = 0,
					 int64 *pnLast = NULL, std::string *pcLog = NULL, std::string *pcReason = NULL );

	/** Live updates to pcHandler: of service cName, or of every service
	   (""). Watching again replaces the handler's name. */
	status_t Watch( Handler *pcHandler, const std::string &cName = "", std::string *pcReason = NULL );
	void Unwatch( Handler *pcHandler );

protected:
	virtual void ServicesChanged( Message *pcMessage );

private:
	ServiceManager();
	virtual ~ServiceManager();
	status_t Simple( int nCode, const std::string &cName, Message *pcReply, std::string *pcReason );

	class Private;
	Private *d;
};

}

#endif	// __F_UTIL_SERVICEMANAGER_H__
