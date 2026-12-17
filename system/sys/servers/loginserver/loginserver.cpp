/*
 *  loginserver: authentication, the session and each user's session
 *  services (see loginserver.h)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <signal.h>
#include <unistd.h>
#include <sys/stat.h>
#include <atheos/msgport.h>
#include <atheos/time.h>
#include <util/message.h>
#include <util/messenger.h>
#include <util/settings.h>
#include <storage/file.h>
#include <servers/libserver/protocol.h>
#include <servers/libserver/servicegraph.h>
#include <servers/libserver/servicepolicy.h>
#include <servers/libserver/serviceshutdown.h>

#include "loginserver.h"

using namespace os;

enum { TICK_TIMER = 1 };
static const bigtime_t TICK = 100000;			/* 100 ms, as init */

/* "loginserver: ..." for the log; "PYRO-LOGIN: ..." for the image tests */
#define LOG( ... ) Supervisor::Log( LOG_INFO, __VA_ARGS__ )
#define MARK( ... ) Supervisor::Log( LOG_MARK, __VA_ARGS__ )

static const char *state_name( int nState )
{
	switch( nState )
	{
		case LOGIN_STATE_NONE:
			return "none";
		case LOGIN_STATE_STARTING:
			return "starting";
		case LOGIN_STATE_ACTIVE:
			return "active";
		case LOGIN_STATE_ENDING:
			return "ending";
	}
	return "?";
}

LoginReplies::LoginReplies( LoginServer *pcServer ) : Handler( "user_config_replies" ), m_pcServer( pcServer )
{
}

void LoginReplies::HandleMessage( Message *pcMessage )
{
	m_pcServer->ConfigReplied( pcMessage );
}

LoginInitWatch::LoginInitWatch( LoginServer *pcServer ) : Handler( "init_watch" ), m_pcServer( pcServer )
{
}

void LoginInitWatch::HandleMessage( Message *pcMessage )
{
	m_pcServer->InitChanged( pcMessage );
}

/* ---------------------------------------------------------------------- */

LoginServer::LoginServer()
	: Server( LOGIN_SERVER_NAME ), Supervisor( LOGIN_SERVER_PORT ),
	  m_nState( LOGIN_STATE_NONE ), m_nEndPhase( END_NONE ), m_nPhaseDeadline( 0 ), m_nPendingReplies( 0 ),
	  m_bSystemGoingDown( false ), m_bStopping( false ), m_nQuitStatus( 0 ), m_pcWindow( NULL ),
	  m_pcReplies( NULL ), m_pcWatch( NULL )
{
}

LoginServer::~LoginServer()
{
}

status_t LoginServer::Init()
{
	const char *pzBootMode = getenv( "BOOTMODE" );
	m_cBootMode = pzBootMode != NULL && pzBootMode[0] != '\0' ? pzBootMode : "normal";

	/* The login window: loginserver's own service, as root */
	m_pcWindow = new Service();
	m_pcWindow->m_cName = LOGIN_WINDOW_SERVICE;
	m_pcWindow->m_cDescription = "The login window";
	m_pcWindow->m_cExec = LOGIN_WINDOW_EXEC;
	m_pcWindow->m_cReady = "started";
	m_pcWindow->m_cRestart = m_pcWindow->m_cRestartSetting = "always";
	m_pcWindow->m_cStop = "signal";
	m_pcWindow->m_cControl = "system";
	m_pcWindow->m_nStopTimeout = 3;
	AddService( m_pcWindow );
	ComputeOrder();

	m_pcReplies = new LoginReplies( this );
	m_pcWatch = new LoginInitWatch( this );
	AddHandler( m_pcReplies );
	AddHandler( m_pcWatch );
	AddTimer( this, TICK_TIMER, TICK, false );

	WatchInit();
	AutoLogin();
	if( m_nState == LOGIN_STATE_NONE )
		ShowLoginWindow();
	return 0;
}

/* /system/config/autologin (dlogin's settings, an os::Settings file):
   "auto_login" (bool) and "auto_login_user".  Each time loginserver starts
   (at boot, or when it is restarted), not after a logout. */
void LoginServer::AutoLogin()
{
	bool bAuto = false;
	std::string cUser;
	try
	{
		/* (the Settings owns the File and deletes it) */
		Settings cSettings( new File( LOGIN_AUTOLOGIN_FILE, O_RDONLY ) );
		cSettings.Load();
		bAuto = cSettings.GetBool( "auto_login", false );
		cUser = cSettings.GetString( "auto_login_user", "" ).c_str();
	}
	catch( ... )
	{
		return;		/* no file: no autologin */
	}
	if( !bAuto || cUser.empty() )
		return;
	LoginUser sUser;
	if( login_find_user( cUser, &sUser ) < 0 )
	{
		LOG( "autologin: no user called \"%s\"", cUser.c_str() );
		return;
	}
	BeginSession( sUser, "autologin" );
}

/* ---------------------------------------------------------------------- */
/* Messages                                                                */

void LoginServer::DispatchMessage( Message *pcMessage, Handler *pcHandler )
{
	/* M_SERVER_QUIT and M_SERVER_RESTART end the session first (ServerCore
	   would exit at once and leave the session's services running) */
	int nCode = pcMessage->GetCode();
	if( ( pcHandler == NULL || pcHandler == this ) && ( nCode == M_SERVER_QUIT || nCode == M_SERVER_RESTART ) )
	{
		if( pcMessage->IsSourceWaiting() )
		{
			Message cReply( nCode );
			cReply.AddInt32( "error", 0 );
			pcMessage->SendReply( &cReply );
		}
		if( nCode == M_SERVER_QUIT )
			Quit( 0, "asked to quit" );
		else
			Quit( IsUnderInit() ? SERVER_EXIT_RESTART : 0, "asked to restart" );
		return;
	}
	Server::DispatchMessage( pcMessage, pcHandler );
}

void LoginServer::HandleMessage( Message *pcMessage )
{
	int nCode = pcMessage->GetCode();
	switch( nCode )
	{
		case M_SERVER_READY:
		{
			/* From a session service (INIT_SUPERVISOR is l:loginserver) */
			std::string cName;
			int32 hPort = -1, nPid = -1;
			bool bCore = false;
			pcMessage->FindString( "name", &cName );
			pcMessage->FindInt32( "port", &hPort );
			pcMessage->FindInt32( "pid", &nPid );
			pcMessage->FindBool( "server_core", &bCore );
			HandleReady( cName, hPort, nPid, bCore );
			return;
		}
		case LOGIN_AUTHENTICATE:
			HandleAuthenticate( pcMessage );
			return;
		case LOGIN_GET_SESSION:
			HandleGetSession( pcMessage );
			return;
		case INIT_SESSION_ENDING:
		{
			int32 nAction = INIT_SHUTDOWN_LOGOUT;
			pcMessage->FindInt32( "action", &nAction );
			if( nAction != INIT_SHUTDOWN_LOGOUT )
				m_bSystemGoingDown = true;
			MARK( "init: a %s has begun", init_shutdown_name( nAction ) );
			EndSession( nAction == INIT_SHUTDOWN_LOGOUT ? "logout" : init_shutdown_name( nAction ), true );
			return;
		}
	}
	if( nCode >= INIT_LIST_SERVICES && nCode < INIT_PRIVATE_FIRST )
	{
		HandleRequest( pcMessage );
		return;
	}
	Server::HandleMessage( pcMessage );
}

/* init's notice (M_SYSTEM_SHUTDOWN, as to every server_core service).
   INIT_SESSION_ENDING has normally come first; this is in case it didn't. */
void LoginServer::SystemShutdown( Message *pcMessage )
{
	int32 nAction = INIT_SHUTDOWN_LOGOUT;
	pcMessage->FindInt32( "action", &nAction );
	if( nAction != INIT_SHUTDOWN_LOGOUT )
		m_bSystemGoingDown = true;
	EndSession( nAction == INIT_SHUTDOWN_LOGOUT ? "logout" : init_shutdown_name( nAction ), true );
}

void LoginServer::Reply( Message *pcRequest, Message *pcReply, int nError, const std::string &cReason )
{
	if( !pcRequest->IsSourceWaiting() )
		return;
	pcReply->AddInt32( "error", nError );
	if( nError < 0 && !cReason.empty() )
		pcReply->AddString( "reason", cReason );
	pcRequest->SendReply( pcReply );
}

void LoginServer::HandleAuthenticate( Message *pcMessage )
{
	Message cReply( LOGIN_AUTHENTICATE );
	std::string cUser, cPassword;
	pcMessage->FindString( "user", &cUser );
	pcMessage->FindString( "password", &cPassword );
	if( m_nState != LOGIN_STATE_NONE || m_bStopping )
	{
		Reply( pcMessage, &cReply, -EBUSY, m_bStopping ? "loginserver is stopping" :
			   "a session is already " + std::string( state_name( m_nState ) ) );
		return;
	}
	LoginUser sUser;
	std::string cWhy;
	int nError = login_authenticate( cUser, cPassword, &sUser, &cWhy );
	if( nError < 0 )
	{
		MARK( "login: refused %s (%s)", cUser.c_str(), cWhy.c_str() );
		Reply( pcMessage, &cReply, nError, cWhy );
		return;
	}
	Reply( pcMessage, &cReply, 0 );
	BeginSession( sUser, "password" );
}

void LoginServer::HandleGetSession( Message *pcMessage )
{
	Message cReply( LOGIN_GET_SESSION );
	bool bUser = m_nState != LOGIN_STATE_NONE;
	cReply.AddString( "user", bUser ? m_sUser.m_cUser : "" );
	cReply.AddInt32( "uid", bUser ? m_sUser.m_nUid : -1 );
	cReply.AddInt32( "gid", bUser ? m_sUser.m_nGid : -1 );
	cReply.AddString( "home", bUser ? m_sUser.m_cHome : "" );
	cReply.AddInt32( "state", m_nState );
	Reply( pcMessage, &cReply, 0 );
}

/* init's service requests, for the session services */
void LoginServer::HandleRequest( Message *pcMessage )
{
	int nCode = pcMessage->GetCode();
	Message cReply( nCode );

	if( nCode == INIT_LIST_SERVICES || nCode == INIT_GET_ORDER )
	{
		for( size_t i = 0; i < m_cOrder.size(); i++ )
		{
			Service *pcService = Find( m_cOrder[i] );
			if( pcService == NULL || pcService == m_pcWindow )
				continue;
			if( nCode == INIT_LIST_SERVICES )
				AddFields( &cReply, pcService, false );
			else
				cReply.AddString( "name", pcService->m_cName );
		}
		Reply( pcMessage, &cReply, 0 );
		return;
	}
	if( nCode != INIT_GET_SERVICE && nCode != INIT_START_SERVICE && nCode != INIT_STOP_SERVICE &&
		nCode != INIT_RESTART_SERVICE )
	{
		Reply( pcMessage, &cReply, -EINVAL, "loginserver doesn't take that request" );
		return;
	}

	std::string cName;
	if( pcMessage->FindString( "name", &cName ) != 0 )
	{
		Reply( pcMessage, &cReply, -EINVAL, "no \"name\"" );
		return;
	}
	int32 nUid = -1;
	if( pcMessage->FindInt32( "uid", &nUid ) == 0 && nUid >= 0 &&
		( m_nState == LOGIN_STATE_NONE || nUid != m_sUser.m_nUid ) )
	{
		Reply( pcMessage, &cReply, -ENOENT, "that user isn't logged in" );
		return;
	}
	Service *pcService = Find( cName );
	if( pcService == NULL || pcService == m_pcWindow )
	{
		Reply( pcMessage, &cReply, -ENOENT, m_nState == LOGIN_STATE_NONE ? "nobody is logged in" :
			   "no session service called " + cName );
		return;
	}
	if( nCode == INIT_GET_SERVICE )
	{
		AddFields( &cReply, pcService, true );
		Reply( pcMessage, &cReply, 0 );
		return;
	}
	if( m_nState != LOGIN_STATE_ACTIVE )
	{
		Reply( pcMessage, &cReply, -EBUSY, std::string( "the session is " ) + state_name( m_nState ) );
		return;
	}
	std::string cWhy;
	int nError = 0;
	if( nCode == INIT_START_SERVICE )
		nError = RequestStart( pcService, &cWhy );
	else if( nCode == INIT_STOP_SERVICE )
	{
		bool bWithDependents = false;
		pcMessage->FindBool( "with_dependents", &bWithDependents );
		std::vector<std::string> cNames;
		nError = RequestStop( pcService, bWithDependents, &cNames, &cWhy );
		if( nError == -EBUSY )
			cReply.AddString( "dependents", init_join( cNames ) );
	}
	else
		nError = RequestRestart( pcService );
	Reply( pcMessage, &cReply, nError, cWhy );
}

/* M_SERVER_QUIT, M_SERVER_RESTART: the session ends, then loginserver
   exits with nStatus */
void LoginServer::Quit( int nStatus, const char *pzWhy )
{
	if( !m_bStopping )
		MARK( "stopping (%s)", pzWhy );
	m_bStopping = true;
	m_nQuitStatus = nStatus;
	StopWanting( "loginserver is stopping" );
	if( m_nState != LOGIN_STATE_NONE )
		EndSession( "loginserver is stopping", false );
}

/* ---------------------------------------------------------------------- */
/* The session                                                             */

void LoginServer::ShowLoginWindow()
{
	init_reset_for_start( m_pcWindow );
	if( m_pcWindow->m_nState != INIT_STATE_STOPPING )
		SetState( m_pcWindow, INIT_STATE_WAITING );
}

void LoginServer::BeginSession( const LoginUser &sUser, const char *pzHow )
{
	m_sUser = sUser;
	m_nState = LOGIN_STATE_STARTING;
	m_nEndPhase = END_NONE;
	m_cConfigSent.clear();
	/* the window quits by itself once loginwindow has its reply; it isn't
	   started again */
	m_pcWindow->m_bWanted = false;
	MARK( "login: %s (uid %d, home %s, %s)", m_sUser.m_cUser.c_str(), m_sUser.m_nUid, m_sUser.m_cHome.c_str(), pzHow );
	TellInit( true );
	m_nPendingReplies = SendUserConfig( M_SERVER_LOAD_USER_CONFIG );
	m_nPhaseDeadline = Now() + LOGIN_CONFIG_WAIT;
	/* SessionTick() starts the session services: on the looper thread
	   (the one that reaps them), once l:loginserver is public (their
	   M_SERVER_READY comes to it) */
}

/* The servers have the user's config (or didn't answer in time): the
   session services, as the user */
void LoginServer::StartSessionServices()
{
	if( m_pcWindow->m_nPid >= 0 )
		Stop( m_pcWindow, "logged in" );

	std::string cUserDir = m_sUser.m_cHome + "/" + SESSION_USER_SERVICE_DIR;
	SetLocalDir( cUserDir );
	std::vector<std::string> cErrors;
	std::vector<Service *> cLoaded = init_load_services( SESSION_SERVICE_DIR, cUserDir, m_cBootMode, "", &cErrors );
	for( size_t i = 0; i < cErrors.size(); i++ )
		LOG( "%s", cErrors[i].c_str() );
	for( size_t i = 0; i < cLoaded.size(); i++ )
	{
		Service *pcService = cLoaded[i];
		if( pcService->m_cName == LOGIN_WINDOW_SERVICE )
		{
			LOG( "%s: that name is loginserver's own; ignored", pcService->m_cPath.c_str() );
			delete pcService;
			continue;
		}
		pcService->m_bWanted = pcService->m_bEnabled;
		if( pcService->m_cExec.empty() )
			SetState( pcService, INIT_STATE_FAILED, "no exec in the service file" );
		else if( pcService->m_bEnabled )
			SetState( pcService, INIT_STATE_WAITING );
		AddService( pcService );
	}
	ComputeOrder();
	m_nState = LOGIN_STATE_ACTIVE;
	MARK( "session: %s's services starting (%d)", m_sUser.m_cUser.c_str(), (int)cLoaded.size() );
	Evaluate();
}

/* bWaitForDesktop: a logout or shutdown from init, where the appserver is
   closing the applications: the session services keep running until the
   desktop has gone (notification_server, say, while applications close) */
void LoginServer::EndSession( const char *pzWhy, bool bWaitForDesktop )
{
	if( m_nState == LOGIN_STATE_NONE )
		return;
	if( m_nState == LOGIN_STATE_ENDING )
	{
		if( !bWaitForDesktop && m_nEndPhase == END_CLOSING )
			m_nEndPhase = END_STOPPING;
		return;
	}
	MARK( "logout: %s (%s)", m_sUser.m_cUser.c_str(), pzWhy );
	m_nState = LOGIN_STATE_ENDING;
	StopWanting( "logout" );
	m_nEndPhase = bWaitForDesktop && DesktopRunning() ? END_CLOSING : END_STOPPING;
	m_nPhaseDeadline = Now() + LOGIN_CLOSE_WAIT;
	/* SessionTick() goes on from here, on the next tick (this may be
	   running inside os::Supervisor's own loops: an exit) */
}

bool LoginServer::DesktopRunning()
{
	for( ServiceMap::iterator i = m_cServices.begin(); i != m_cServices.end(); ++i )
		if( i->second->m_bEndsSession && i->second->m_nPid >= 0 )
			return true;
	return false;
}

void LoginServer::SessionTick()
{
	bigtime_t nNow = Now();
	switch( m_nState )
	{
		case LOGIN_STATE_NONE:
			if( m_bStopping )
			{
				/* the login window */
				if( StopNext( "loginserver is stopping" ).empty() )
				{
					MARK( "stopped" );
					Exit( m_nQuitStatus );
				}
			}
			return;

		case LOGIN_STATE_STARTING:
			if( m_nPendingReplies <= 0 || nNow > m_nPhaseDeadline )
			{
				if( m_nPendingReplies > 0 )
					MARK( "login: %d servers didn't answer the user's config in time; going on", m_nPendingReplies );
				StartSessionServices();
			}
			return;

		case LOGIN_STATE_ACTIVE:
			return;
	}

	/* ENDING */
	if( m_nEndPhase == END_CLOSING )
	{
		if( DesktopRunning() && nNow <= m_nPhaseDeadline )
			return;
		if( DesktopRunning() )
			MARK( "logout: the desktop is still there after %d s; stopping it", (int)( LOGIN_CLOSE_WAIT / 1000000 ) );
		m_nEndPhase = END_STOPPING;
	}
	if( m_nEndPhase == END_STOPPING )
	{
		if( !StopNext( "logout" ).empty() )
			return;
		MARK( "logout: the session services have stopped" );
		m_nEndPhase = END_SAVING;
		m_nPendingReplies = SendUserConfig( M_SERVER_SAVE_USER_CONFIG );
		m_nPhaseDeadline = nNow + LOGIN_CONFIG_WAIT;
	}
	if( m_nEndPhase == END_SAVING )
	{
		if( m_nPendingReplies > 0 && nNow <= m_nPhaseDeadline )
			return;
		if( m_nPendingReplies > 0 )
			MARK( "logout: %d servers didn't answer save-user-config in time; going on", m_nPendingReplies );
		FinishSession();
	}
}

void LoginServer::FinishSession()
{
	std::vector<Service *> cGone;
	for( ServiceMap::iterator i = m_cServices.begin(); i != m_cServices.end(); ++i )
		if( i->second != m_pcWindow )
			cGone.push_back( i->second );
	for( size_t i = 0; i < cGone.size(); i++ )
	{
		m_cServices.erase( cGone[i]->m_cName );
		delete cGone[i];
	}
	ComputeOrder();
	SetLocalDir( "" );
	TellInit( false );
	MARK( "logout: %s done", m_sUser.m_cUser.c_str() );
	m_sUser = LoginUser();
	m_nState = LOGIN_STATE_NONE;
	m_nEndPhase = END_NONE;
	m_nPendingReplies = 0;
	m_cConfigSent.clear();
	if( !m_bStopping && !m_bSystemGoingDown )
		ShowLoginWindow();
	SessionTick();		/* stopping: exit now */
}

/* ---------------------------------------------------------------------- */
/* init and the system servers                                             */

status_t LoginServer::AskInit( Message *pcRequest, Message *pcReply )
{
	port_id hInit = find_port( INIT_SERVER_PORT );
	if( hInit < 0 )
		return -ENOENT;
	if( Messenger( hInit ).SendMessage( pcRequest, pcReply ) < 0 )
		return -EIO;
	int32 nError = 0;
	pcReply->FindInt32( "error", &nError );
	return nError;
}

/* INIT_SET_SESSION: who is logged in, with loginserver as the manager (init
   tells it when a logout or shutdown begins, and leaves the user's config
   to it).  Nothing without init (run by hand). */
void LoginServer::TellInit( bool bLoggedIn )
{
	Message cSet( INIT_SET_SESSION ), cReply;
	if( bLoggedIn )
	{
		cSet.AddString( "user", m_sUser.m_cUser );
		cSet.AddInt32( "uid", m_sUser.m_nUid );
		cSet.AddInt32( "gid", m_sUser.m_nGid );
		cSet.AddString( "home", m_sUser.m_cHome );
		cSet.AddString( "manager", LOGIN_SERVER_PORT );
	}
	else
		cSet.AddString( "user", "" );
	status_t nError = AskInit( &cSet, &cReply );
	if( nError < 0 && nError != -ENOENT )
		LOG( "can't tell init_server who is logged in (%d)", (int)nError );
}

/* INIT_WATCH: a system server that becomes ready during the session gets
   the user's config (inputserver restarted mid-session, design doc 2.10) */
void LoginServer::WatchInit()
{
	port_id hInit = find_port( INIT_SERVER_PORT );
	if( hInit < 0 )
	{
		LOG( "init_server isn't running: not following the system servers" );
		return;
	}
	Message cWatch( INIT_WATCH );
	cWatch.AddInt32( "port", GetMsgPort() );
	if( Messenger( hInit ).SendMessage( &cWatch, m_pcWatch ) < 0 )
		LOG( "can't ask init_server to watch the services" );
}

void LoginServer::InitChanged( Message *pcMessage )
{
	if( pcMessage->GetCode() == INIT_WATCH )
	{
		int32 nError = 0;
		pcMessage->FindInt32( "error", &nError );
		if( nError < 0 )
			LOG( "init_server refused to watch (%d)", (int)nError );
		return;
	}
	if( pcMessage->GetCode() != INIT_SERVICE_CHANGED )
		return;
	if( m_nState != LOGIN_STATE_ACTIVE && m_nState != LOGIN_STATE_STARTING )
		return;
	std::string cName;
	for( int i = 0; pcMessage->FindString( "name", &cName, i ) == 0; i++ )
	{
		int32 nState = -1, nPid = -1;
		pcMessage->FindInt32( "state", &nState, i );
		pcMessage->FindInt32( "pid", &nPid, i );
		if( nState != INIT_STATE_READY || nPid < 0 || cName == LOGIN_SERVER_NAME )
			continue;
		std::map<std::string, int>::iterator j = m_cConfigSent.find( cName );
		if( j != m_cConfigSent.end() && j->second == nPid )
			continue;
		/* new, or restarted (a new pid) */
		SendUserConfigTo( cName, M_SERVER_LOAD_USER_CONFIG, false );
	}
}

/* M_SERVER_LOAD_USER_CONFIG (with M_SYSTEM_LOGIN) or
   M_SERVER_SAVE_USER_CONFIG to every ready system server that takes them.
   Returns how many replies to wait for. */
int LoginServer::SendUserConfig( int nCode )
{
	Message cList( INIT_LIST_SERVICES ), cReply;
	if( AskInit( &cList, &cReply ) < 0 )
		return 0;
	int nSent = 0;
	std::string cName;
	for( int i = 0; cReply.FindString( "name", &cName, i ) == 0; i++ )
	{
		int32 nState = -1;
		cReply.FindInt32( "state", &nState, i );
		if( nState != INIT_STATE_READY || cName == LOGIN_SERVER_NAME )
			continue;
		if( SendUserConfigTo( cName, nCode, true ) )
			nSent++;
	}
	return nSent;
}

/* bCountReply: the reply goes to m_pcReplies, which counts it */
bool LoginServer::SendUserConfigTo( const std::string &cName, int nCode, bool bCountReply )
{
	Message cGet( INIT_GET_SERVICE ), cInfo;
	cGet.AddString( "name", cName );
	if( AskInit( &cGet, &cInfo ) < 0 )
		return false;
	bool bCore = false;
	int32 hPort = -1, nPid = -1;
	cInfo.FindBool( "server_core", &bCore );
	cInfo.FindInt32( "port", &hPort );
	cInfo.FindInt32( "pid", &nPid );
	if( nCode == M_SERVER_LOAD_USER_CONFIG )
		m_cConfigSent[cName] = nPid;
	if( !bCore || hPort < 0 || hPort == GetMsgPort() )
		return false;

	const char *pzWhat = nCode == M_SERVER_LOAD_USER_CONFIG ? "load-user-config" : "save-user-config";
	Message cConfig( nCode );
	cConfig.AddInt32( "uid", m_sUser.m_nUid );
	cConfig.AddInt32( "gid", m_sUser.m_nGid );
	cConfig.AddString( "user", m_sUser.m_cUser );
	cConfig.AddString( "home", m_sUser.m_cHome );
	if( !SendNow( hPort, &cConfig, bCountReply ? m_pcReplies : NULL ) )
	{
		MARK( "%s: can't send %s (port full or gone)", cName.c_str(), pzWhat );
		return false;
	}
	MARK( "%s %s %s", cName.c_str(), pzWhat, m_sUser.m_cUser.c_str() );
	if( nCode == M_SERVER_LOAD_USER_CONFIG )
	{
		Message cLogin( M_SYSTEM_LOGIN );
		cLogin.AddString( "user", m_sUser.m_cUser );
		cLogin.AddInt32( "uid", m_sUser.m_nUid );
		cLogin.AddInt32( "gid", m_sUser.m_nGid );
		cLogin.AddString( "home", m_sUser.m_cHome );
		SendNow( hPort, &cLogin );
	}
	return true;
}

void LoginServer::ConfigReplied( Message *pcReply )
{
	int nCode = pcReply->GetCode();
	if( nCode != M_SERVER_LOAD_USER_CONFIG && nCode != M_SERVER_SAVE_USER_CONFIG )
		return;
	int32 nError = 0;
	pcReply->FindInt32( "error", &nError );
	if( nError < 0 )
		LOG( "a server answered %s with error %d", nCode == M_SERVER_LOAD_USER_CONFIG ? "load-user-config" :
			 "save-user-config", (int)nError );
	/* only the replies of the phase under way count */
	bool bLoading = m_nState == LOGIN_STATE_STARTING && nCode == M_SERVER_LOAD_USER_CONFIG;
	bool bSaving = m_nState == LOGIN_STATE_ENDING && m_nEndPhase == END_SAVING && nCode == M_SERVER_SAVE_USER_CONFIG;
	if( ( bLoading || bSaving ) && m_nPendingReplies > 0 )
		m_nPendingReplies--;
	SessionTick();
}

/* Without blocking loginserver: false when the port is gone or full */
bool LoginServer::SendNow( port_id hPort, Message *pcMsg, Handler *pcReplyHandler )
{
	port_info sInfo;
	if( hPort < 0 || get_port_info( hPort, &sInfo ) < 0 || sInfo.pi_cur_count >= sInfo.pi_max_count )
		return false;
	return Messenger( hPort ).SendMessage( pcMsg, pcReplyHandler ) >= 0;
}

/* ---------------------------------------------------------------------- */
/* os::Supervisor's hooks                                                  */

void LoginServer::TimerTick( int nID )
{
	if( nID != TICK_TIMER )
	{
		Server::TimerTick( nID );
		return;
	}
	Tick();
	SessionTick();
}

bigtime_t LoginServer::Now()
{
	return get_system_time();
}

bool LoginServer::SendQuit( Service *pcService )
{
	Message cQuit( M_SERVER_QUIT );
	return SendNow( pcService->m_hPort, &cQuit );
}

void LoginServer::LogLine( int nKind, const std::string &cLine )
{
	printf( "%s%s\n", nKind == LOG_MARK ? "PYRO-LOGIN: " : "loginserver: ", cLine.c_str() );
	fflush( stdout );
}

/* The child of a session service becomes the user (the login window stays
   root).  Async-signal-safe calls only. */
void LoginServer::InChild( Service *pcService )
{
	if( pcService == m_pcWindow )
		return;
	if( setgid( m_sUser.m_nGid ) < 0 || setuid( m_sUser.m_nUid ) < 0 )
	{
		static const char zMsg[] = "loginserver: can't become the user; not starting the service\n";
		ssize_t nIgnored = write( 2, zMsg, sizeof( zMsg ) - 1 );
		(void)nIgnored;
		_exit( 126 );
	}
	setenv( "HOME", m_sUser.m_cHome.c_str(), 1 );
	setenv( "USER", m_sUser.m_cUser.c_str(), 1 );
	setenv( "LOGNAME", m_sUser.m_cUser.c_str(), 1 );
	setenv( "SHELL", m_sUser.m_cShell.c_str(), 1 );
	if( chdir( m_sUser.m_cHome.c_str() ) < 0 )
	{
		int nIgnored = chdir( "/" );
		(void)nIgnored;
	}
}

/* A service with ends_session = true (the desktop) that has gone for good
   ends the session: it quit (a logout from the desktop's own menu, say), or
   it failed more often than its restart limit allows */
void LoginServer::ServiceExitDecided( Service *pcService, int nExit )
{
	if( pcService == m_pcWindow || !pcService->m_bEndsSession || m_nState != LOGIN_STATE_ACTIVE )
		return;
	if( pcService->m_bWanted )
		return;		/* it is being restarted */
	char zWhy[96];
	snprintf( zWhy, sizeof( zWhy ), nExit >= 0 ? "%s exited with status %d" : "%s was killed by signal %d",
			  pcService->m_cName.c_str(), nExit >= 0 ? nExit : -nExit );
	EndSession( zWhy, false );
}

SERVER_MAIN( LoginServer )
