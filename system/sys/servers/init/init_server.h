/*
 *  init_server: Syllable's init.  The kernel runs /system/programs/init,
 *  which sets up the root symlinks and then execs this.  It reads one
 *  "key = value" file per service from /system/config/services/, starts the
 *  services in dependency order once what they need is ready, restarts them
 *  when they exit, and answers requests on its public port, l:init_server
 *  (<servers/libserver/protocol.h>).
 */
#ifndef __F_INIT_SERVER_H__
#define __F_INIT_SERVER_H__

#include <string>
#include <vector>
#include <map>
#include <sys/types.h>
#include <atheos/types.h>
#include <util/looper.h>
#include <util/message.h>
#include <util/messenger.h>

#include <servers/libserver/service.h>
#include <servers/libserver/supervisor.h>

#include "initlog.h"

class InitServer : public os::Looper, public os::Supervisor
{
public:
	InitServer( const std::string &cBootMode, const std::string &cAppserverPath );
	virtual ~InitServer();

	/* Reads the service files. Returns how many services were loaded. */
	int LoadServices();

	virtual void HandleMessage( os::Message *pcMessage );
	virtual void TimerTick( int nID );
	virtual bool OkToQuit();

private:
	struct Watcher
	{
		os::Messenger m_cTarget;
		port_id m_hPort;				/* for the "is it full?" check */
		bigtime_t m_nBehindSince;		/* a send found its port full: since when (0: up to date) */
	};

	/* os::Supervisor's hooks (starting, readiness and exits are
	   libserver's; these add the log pipes, $BOOTMODE, the appserver's
	   event and port, and syslogserver's records) */
	virtual bigtime_t Now();
	virtual bool SendQuit( Service *pcService );
	virtual void LogLine( int nKind, const std::string &cLine );
	virtual void ExpandArgs( Service *pcService, std::vector<std::string> *pcArgs );
	virtual bool BeforeFork( Service *pcService );
	virtual void ForkFailed( Service *pcService );
	virtual bool ChildOutput( Service *pcService );
	virtual void AfterFork( Service *pcService, pid_t nPid );
	virtual void ServiceReady( Service *pcService );
	virtual void ServiceStopping( Service *pcService );
	virtual void ServiceExited( Service *pcService, int nExit );

	void Reply( os::Message *pcRequest, os::Message *pcReply, int nError, const std::string &cReason = "" );
	void HandleRequest( os::Message *pcMessage );
	void HandleWatch( os::Message *pcMessage );
	void SetOption( os::Message *pcMessage, Service *pcService );
	void HandleGetLog( os::Message *pcMessage );

	/* Watchers (INIT_WATCH): AddFields() (os::Supervisor's) puts a
	   service's fields in a message; Flush() sends what changed since the
	   last Flush() */
	std::string Key( Service *pcService );
	void Flush();
	void Snapshot( os::Message *pcMsg );
	enum { SENT, PORT_FULL, GONE };
	int Send( const Watcher &sWatcher, os::Message *pcMsg );

	/* Logout and shutdown (M_SYSTEM_SHUTDOWN), see init_server.cpp */
	struct Session
	{
		Session() : m_nUid( -1 ), m_nGid( -1 ) {}
		std::string m_cUser;			/* "": nobody logged in */
		int m_nUid, m_nGid;
		std::string m_cHome;
		std::string m_cManager;			/* the session manager's port (loginserver's), or "" */
	};
	enum { SD_NONE, SD_CLOSING, SD_STOPPING, SD_FINAL };
	void HandleShutdown( os::Message *pcMessage );
	void HandleSession( os::Message *pcMessage );
	void TellManager();
	void ShutdownTick();
	void SessionClosed( os::Message *pcReply );
	void NotifyServers();
	void SessionEnded( const std::vector<std::string> &cStillOpen );
	void StopForShutdown( bigtime_t nNow );
	void PowerOff();
	port_id AppserverPort();
	bool SendNow( port_id hPort, os::Message *pcMsg, os::Handler *pcReplyHandler = NULL );

	/* The os/Init/ServiceChanged os::Event (the appserver's): registered
	   when the appserver is ready, posted on every change while it is up */
	void RegisterEvent( Service *pcAppserver );
	void PostEvent( os::Message *pcChanged );
	bool SendToAppserver( os::Message *pcMsg );

	std::string m_cBootMode;
	std::string m_cAppserverPath;
	std::vector<Watcher> m_cWatchers;
	port_id m_hEventPort;				/* the appserver the event is registered with (-1: none) */
	Session m_sSession;					/* who is logged in (INIT_SET_SESSION) */
	Session m_sShutdownSession;			/* ... when the logout or shutdown began */
	int m_nShutdownAction;				/* INIT_SHUTDOWN_*, or -1: none under way */
	int m_nShutdownPhase;				/* SD_* */
	int m_nCloseCookie;					/* this logout's DR_CLOSE_WINDOWS (its reply carries it back) */
	bigtime_t m_nShutdownStart;
	bigtime_t m_nPhaseDeadline;			/* closing: the appserver should have answered by then */
	bigtime_t m_nShutdownDeadline;		/* power off or reboot by then, whatever is still running */
	os::Message *m_pcWaitingLogout;		/* a logout request with "wait": replied to when the session has ended */
	bool m_bEventFullLogged;
	/* The start under way (BeforeFork() to AfterFork()): its log pipes */
	InitLog::Pipes m_sPipes;
	bool m_bPipes;
	std::string m_cToken;
};

#endif /* __F_INIT_SERVER_H__ */
