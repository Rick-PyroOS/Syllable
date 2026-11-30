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

struct Service
{
	Service();

	/* From the service file */
	std::string m_cName;
	std::string m_cPath;				/* the file it came from */
	std::string m_cDescription;
	std::string m_cExec;
	std::vector<std::string> m_cRequires;
	std::vector<std::string> m_cWants;
	std::string m_cType;				/* simple, oneshot */
	std::string m_cReady;				/* message, started, port:<name> */
	std::string m_cRestart;				/* always, on-failure, never: what applies to this run */
	std::string m_cRestartSetting;		/* the configured one, applied at the next start */
	std::string m_cStop;				/* message, signal */
	std::string m_cControl;				/* system, admin, user */
	std::string m_cLog;					/* inherit, none, file:<path> */
	int m_nReadyTimeout;				/* seconds */
	int m_nRestartDelay;				/* seconds, the first delay */
	int m_nRestartLimit;				/* restarts ... */
	int m_nRestartWindow;				/* ... in this many seconds */
	int m_nStopTimeout;					/* seconds */
	bool m_bEnabled;
	bool m_bDisplayServer;				/* the appserver: reset the kernel's port when it exits */
	bool m_bProfile;					/* run it with /etc/profile's environment */
	bool m_bOverride;					/* has a file in the local services dir */

	/* Run-time state */
	int m_nState;
	bool m_bWanted;						/* should be running */
	pid_t m_nPid;
	port_id m_hPort;
	int m_nRestarts;
	int m_nLastExit;					/* exit status, or -signal */
	std::string m_cReason;				/* why it's waiting or failed */
	bigtime_t m_nStartedAt;
	bigtime_t m_nNextStart;				/* restart delay: not before this */
	bigtime_t m_nDeadline;				/* ready or stop timeout */
	bigtime_t m_nCurrentDelay;
	std::vector<bigtime_t> m_cRestartTimes;
	bool m_bKilled;						/* init sent it SIGKILL */
	bool m_bRan;						/* a oneshot that has run this boot (only a start or restart request runs it again) */
	bigtime_t m_nOrphanSince;			/* main thread gone, other threads left: since when (0: not seen) */
	std::string m_cSentKey;				/* what watchers were last told (see InitServer::Flush()) */
};

class InitServer : public os::Looper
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

	void ComputeOrder();
	void Evaluate();
	void Reap();
	void CheckTimers();
	bool CheckGone( Service *pcService, bigtime_t nNow );
	bool Start( Service *pcService );
	void Stop( Service *pcService, const char *pzWhy );
	void Exited( Service *pcService, int nStatus );
	void MarkReady( Service *pcService, port_id hPort );
	void StopDependents( Service *pcService, const char *pzWhy );
	bool DependencyReady( const std::string &cName, std::string *pcWhy, bool bRequired );
	std::vector<Service *> RunningDependents( Service *pcService );
	Service *Find( const std::string &cName );
	Service *FindPid( pid_t nPid );
	void SetState( Service *pcService, int nState, const std::string &cReason = "" );

	void Reply( os::Message *pcRequest, os::Message *pcReply, int nError, const std::string &cReason = "" );
	void HandleRequest( os::Message *pcMessage );
	void HandleWatch( os::Message *pcMessage );
	void SetOption( os::Message *pcMessage, Service *pcService );

	/* Watchers (INIT_WATCH): AddFields() puts a service's fields in a
	   message; Flush() sends what changed since the last Flush() */
	void AddFields( os::Message *pcMsg, Service *pcService, bool bFull );
	std::string Key( Service *pcService );
	void Flush();
	void Snapshot( os::Message *pcMsg );
	enum { SENT, PORT_FULL, GONE };
	int Send( const Watcher &sWatcher, os::Message *pcMsg );

	std::string m_cBootMode;
	std::string m_cAppserverPath;
	std::map<std::string, Service *> m_cServices;
	std::vector<std::string> m_cOrder;
	std::vector<Watcher> m_cWatchers;
};

#endif /* __F_INIT_SERVER_H__ */
