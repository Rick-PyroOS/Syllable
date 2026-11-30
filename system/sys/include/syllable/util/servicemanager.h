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
 * \ingroup util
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
 * \sa os::ServiceInfo, os::ServerLink
 *****************************************************************************/
class ServiceManager : public ServerLink
{
public:
	/* What Watch() sends (init's INIT_SERVICE_CHANGED) */
	enum { M_SERVICES_CHANGED = 2000000209 };

	static ServiceManager *Get();
	void Put();

	/* Every service, in start order */
	status_t ListServices( std::vector<ServiceInfo> *pcList, std::string *pcReason = NULL );
	/* One service, with the fields only it has (port, exec, files) */
	status_t GetService( const std::string &cName, ServiceInfo *pcInfo, std::string *pcReason = NULL );
	/* The service names in start order */
	status_t GetOrder( std::vector<std::string> *pcNames, std::string *pcReason = NULL );

	status_t Start( const std::string &cName, std::string *pcReason = NULL );
	/* -EBUSY when running services require it: they are in *pcDependents.
	   bWithDependents stops them too. */
	status_t Stop( const std::string &cName, bool bWithDependents = false, std::string *pcReason = NULL,
				   std::vector<std::string> *pcDependents = NULL );
	status_t Restart( const std::string &cName, std::string *pcReason = NULL );
	/* cKey "enabled" (cValue yes/no, true/false, on/off, 1/0) or "restart"
	   (always, on-failure, never).  init writes it to the service's local
	   override file (*pcFile); *pcNote says when it takes effect. */
	status_t SetOption( const std::string &cName, const std::string &cKey, const std::string &cValue,
						std::string *pcNote = NULL, std::string *pcFile = NULL, std::string *pcReason = NULL );

	/* Live updates to pcHandler: of service cName, or of every service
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
