/*
 *  loginserver: authentication, the session and each user's session
 *  services (milestone M6a; Sections 2.14 and 2.15 of
 *  docs/init-server-design-2026-11-08.md).
 *
 *  An init service (/system/config/services/loginserver) on l:loginserver.
 *  - It runs the login window, loginwindow, as root, and starts it again if
 *    it exits while nobody is logged in.  loginwindow sends LOGIN_AUTHENTICATE
 *    (<servers/libserver/protocol.h>) and quits when it's accepted.
 *  - At login it tells init who is logged in (INIT_SET_SESSION, with itself
 *    as the session's manager), sends the system servers that take it
 *    (M_SERVER_READY's "server_core") M_SERVER_LOAD_USER_CONFIG and
 *    M_SYSTEM_LOGIN, waits up to LOGIN_CONFIG_WAIT for their replies, then
 *    starts the session services as the user: the service files in
 *    /system/config/session/ and ~/Settings/Session/ (the user's own
 *    additions and overrides), with libserver's os::Supervisor, the same
 *    supervision code init uses.  A system server that (re)starts during
 *    the session gets M_SERVER_LOAD_USER_CONFIG again (it follows init
 *    through INIT_WATCH).
 *  - The session ends when init begins a logout or shutdown
 *    (INIT_SESSION_ENDING), when a service with ends_session = true (the
 *    desktop) exits for good, or when loginserver itself is stopped.  It
 *    waits for the desktop to go (the appserver is closing the
 *    applications), stops the session services last started first,
 *    sends M_SERVER_SAVE_USER_CONFIG, clears the session with init and
 *    shows the login window again.
 *  - Its port answers init's own service requests for the session services
 *    (the service command can ask it), and LOGIN_GET_SESSION.
 *
 *  Everything runs on the looper thread, which forks the children and so
 *  is the one that reaps them.
 */
#ifndef __F_LOGINSERVER_H__
#define __F_LOGINSERVER_H__

#include <string>
#include <vector>
#include <map>
#include <util/handler.h>
#include <servers/libserver/server.h>
#include <servers/libserver/supervisor.h>
#include "auth.h"

/* The login window's service (loginserver's own, not from a file) */
#define LOGIN_WINDOW_SERVICE	"login-window"
#define LOGIN_WINDOW_EXEC		"/system/programs/loginwindow"
/* dlogin's autologin settings (an os::Settings file) */
#define LOGIN_AUTOLOGIN_FILE	"/system/config/autologin"

/* How long the servers get to load or save the user's config */
static const bigtime_t LOGIN_CONFIG_WAIT = 3000000;
/* How long a logout waits for the desktop to go before stopping it */
static const bigtime_t LOGIN_CLOSE_WAIT = 45000000;

class LoginServer;

/* The replies to M_SERVER_LOAD/SAVE_USER_CONFIG come here, not to the
   server itself (os::ServerCore would take them for requests) */
class LoginReplies : public os::Handler
{
public:
	LoginReplies( LoginServer *pcServer );
	virtual void HandleMessage( os::Message *pcMessage );
private:
	LoginServer *m_pcServer;
};

/* init's INIT_SERVICE_CHANGED (INIT_WATCH) */
class LoginInitWatch : public os::Handler
{
public:
	LoginInitWatch( LoginServer *pcServer );
	virtual void HandleMessage( os::Message *pcMessage );
private:
	LoginServer *m_pcServer;
};

class LoginServer : public os::Server, public os::Supervisor
{
public:
	LoginServer();
	virtual ~LoginServer();

	/* os::ServerCore */
	virtual status_t Init();
	virtual void SystemShutdown( os::Message *pcMessage );

	/* os::Looper */
	virtual void DispatchMessage( os::Message *pcMessage, os::Handler *pcHandler );
	virtual void HandleMessage( os::Message *pcMessage );
	virtual void TimerTick( int nID );

	/* From the handlers above */
	void ConfigReplied( os::Message *pcReply );
	void InitChanged( os::Message *pcMessage );

protected:
	/* os::Supervisor's hooks */
	virtual bigtime_t Now();
	virtual bool SendQuit( Service *pcService );
	virtual void LogLine( int nKind, const std::string &cLine );
	virtual void InChild( Service *pcService );
	virtual void ServiceExitDecided( Service *pcService, int nExit );

private:
	/* Where an ending session is */
	enum { END_NONE, END_CLOSING, END_STOPPING, END_SAVING };

	void HandleAuthenticate( os::Message *pcMessage );
	void HandleGetSession( os::Message *pcMessage );
	void HandleRequest( os::Message *pcMessage );
	void Reply( os::Message *pcRequest, os::Message *pcReply, int nError, const std::string &cReason = "" );
	void Quit( int nStatus, const char *pzWhy );

	void AutoLogin();
	void BeginSession( const LoginUser &sUser, const char *pzHow );
	void StartSessionServices();
	void EndSession( const char *pzWhy, bool bWaitForDesktop );
	void FinishSession();
	void SessionTick();
	bool DesktopRunning();
	void ShowLoginWindow();

	status_t AskInit( os::Message *pcRequest, os::Message *pcReply );
	void TellInit( bool bLoggedIn );
	void WatchInit();
	int SendUserConfig( int nCode );
	bool SendUserConfigTo( const std::string &cName, int nCode, bool bCountReply );
	bool SendNow( port_id hPort, os::Message *pcMsg, os::Handler *pcReplyHandler = NULL );

	LoginUser m_sUser;					/* who is logged in (state not NONE) */
	int m_nState;						/* LOGIN_STATE_* */
	int m_nEndPhase;					/* END_* while ENDING */
	bigtime_t m_nPhaseDeadline;
	int m_nPendingReplies;				/* user config replies still to come */
	bool m_bSystemGoingDown;			/* a power off or reboot: no login window afterwards */
	bool m_bStopping;					/* M_SERVER_QUIT or _RESTART: exit when the session has ended */
	int m_nQuitStatus;
	std::string m_cBootMode;
	Service *m_pcWindow;
	LoginReplies *m_pcReplies;
	LoginInitWatch *m_pcWatch;
	/* The system servers and the pid each had when it last got the
	   user's config (or was found not to take it) */
	std::map<std::string, int> m_cConfigSent;
};

#endif
