/*  libsyllable.so - the highlevel API library for Syllable
 *
 *  os::ServiceInfo: one of init_server's services, as init describes it
 *  (os::ServiceManager, <util/servicemanager.h>).
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */
#ifndef	__F_UTIL_SERVICEINFO_H__
#define	__F_UTIL_SERVICEINFO_H__

#include <string>
#include <vector>
#include <util/message.h>

namespace os
{
#if 0
}
#endif // Fool Emacs auto-indent

/** A service init_server runs, as it last described it.
 * \ingroup util libserver_client
 * \par Description:
 *	The fields of init's service lists, INIT_GET_SERVICE and its live
 *	updates.  The ones only GetService() fills (m_nPort, m_cExec, m_cFile,
 *	m_cOverrideFile) are -1 or empty elsewhere.
 * \sa os::ServiceManager
 *****************************************************************************/
class ServiceInfo
{
public:
	/** The states (the same numbers as init's INIT_STATE_*) */
	enum State
	{
		STOPPED = 0,	/**< not running, not wanted */
		WAITING,		/**< wanted, waiting for a dependency or a restart delay */
		STARTING,		/**< running, not ready yet */
		READY,			/**< running and ready */
		STOPPING,		/**< asked to stop, not exited yet */
		DONE,			/**< a one-shot service that finished successfully */
		FAILED			/**< gave up: start failed, or too many restarts */
	};

	ServiceInfo();

	/** "ready", "failed", ... ("unknown" for a number that isn't a state) */
	static const char *StateName( int nState );
	const char *GetStateName() const { return StateName( m_nState ); }
	/** Running: it has a process */
	bool IsRunning() const { return m_nPid >= 0; }
	/** m_cRequires and m_cWants as lists */
	std::vector<std::string> GetRequires() const;
	std::vector<std::string> GetWants() const;

	/** Reads the nIndex'th service of an init message.  Fields that aren't
	   there keep their values (init's updates carry them all).  Returns
	   false when there is no nIndex'th "name". */
	bool FromMessage( const Message &cMessage, int nIndex = 0 );
	/** Adds this service's fields to a message, as init does */
	void ToMessage( Message *pcMessage, bool bFull = false ) const;
	/** Every service in an init message */
	static std::vector<ServiceInfo> ListFromMessage( const Message &cMessage );

	std::string m_cName, m_cDescription;
	std::string m_cType;		/**< simple, oneshot */
	std::string m_cControl;		/**< system, admin, user */
	std::string m_cRestart;		/**< the configured policy: always, on-failure, never */
	std::string m_cLog;			/**< inherit, none, file:PATH */
	std::string m_cRequires, m_cWants;		/**< space separated */
	std::string m_cReason;		/**< why it is waiting or failed */
	int m_nState;
	int m_nPid;					/**< -1: none */
	int m_nRestarts;
	int m_nLastExit;			/**< exit status, or -signal */
	bool m_bEnabled;			/**< started at boot */
	bool m_bWanted;				/**< init is keeping it running */
	bool m_bOverride;			/**< it has a local override file */
	/** GetService() only */
	int m_nPort;
	std::string m_cExec, m_cFile, m_cOverrideFile;
};

}

#endif	// __F_UTIL_SERVICEINFO_H__
