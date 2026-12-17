/*  libsyllable.so - the highlevel API library for Syllable
 *
 *  os::ServerLink (see <util/serverlink.h>)
 *
 *  Timeouts: Messenger::SendMessage() with a reply waits on a reply port
 *  of its own with get_msg_x() and the reply timeout, which the kernel
 *  honours (only the send timeout is ignored, and sends don't wait on this
 *  kernel).  So a request to a stuck server ends after the request timeout,
 *  and one to a server that has gone fails at once (its port is gone).
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <atheos/msgport.h>
#include <atheos/time.h>
#include <atheos/threads.h>
#include <util/serverlink.h>
#include <util/serviceinfo.h>
#include <util/looper.h>
#include <util/locker.h>
#include <util/messenger.h>
#include <servers/libserver/protocol.h>

using namespace os;

static bool port_alive( port_id hPort )
{
	port_info sInfo;
	return hPort >= 0 && get_port_info( hPort, &sInfo ) >= 0;
}

static void set_reason( std::string *pcReason, const std::string &cText )
{
	if( pcReason != NULL )
		*pcReason = cText;
}

static std::string seconds( bigtime_t nTime )
{
	char zText[32];
	if( nTime % 1000000 == 0 )
		sprintf( zText, "%d s", (int)( nTime / 1000000 ) );
	else
		sprintf( zText, "%d ms", (int)( nTime / 1000 ) );
	return zText;
}

/* The reply's own "error" and "reason" */
static status_t reply_error( Message *pcReply, std::string *pcReason )
{
	int32 nError = 0;
	if( pcReply->FindInt32( "error", &nError ) != 0 || nError >= 0 )
		return 0;
	std::string cReason;
	pcReply->FindString( "reason", &cReason );
	set_reason( pcReason, cReason.empty() ? strerror( -nError ) : cReason );
	return nError;
}

namespace os
{

/* The link's watch thread: init's INIT_SERVICE_CHANGED messages */
class ServerLinkWatcher : public Looper
{
public:
	ServerLinkWatcher( ServerLink *pcLink, const std::string &cName )
		: Looper( ( "link:" + cName ).c_str() ), m_pcLink( pcLink ), m_bReplied( false ), m_nError( 0 ) {}
	virtual bool OkToQuit() { return true; }
	virtual void HandleMessage( Message *pcMessage )
	{
		switch( pcMessage->GetCode() )
		{
			case INIT_WATCH:
			{
				int32 nError = 0;
				pcMessage->FindInt32( "error", &nError );
				m_nError = nError;
				m_bReplied = true;
				break;
			}
			case INIT_UNWATCH:
				break;
			case INIT_SERVICE_CHANGED:
				if( m_pcLink != NULL )
					m_pcLink->_Changed( pcMessage );
				break;
			default:
				Looper::HandleMessage( pcMessage );
				break;
		}
	}
	ServerLink *m_pcLink;		/* NULL once the link has let go (with the looper locked) */
	volatile bool m_bReplied;
	volatile int m_nError;
};

}

class ServerLink::Private
{
public:
	Private() : m_cLock( "server_link_lock" ) {}
	std::string m_cServer, m_cService, m_cPortName;
	ServerLink::Scope m_eScope;
	int m_nUid;						/* PER_USER: whose server; SYSTEM: -1 */
	bigtime_t m_nConnectTimeout, m_nRequestTimeout;
	port_id m_hPort;				/* the last port found (it may have gone since) */
	int m_nPid;						/* the service's pid, as init last said */
	int m_nRefCount;
	ServerLinkWatcher *m_pcWatcher;
	Locker m_cLock;
};

ServerLink::ServerLink( const std::string &cServer, const std::string &cService )
{
	m = new Private;
	m->m_cServer = cServer;
	m->m_cService = cService;
	m->m_cPortName = "l:" + cServer;
	m->m_eScope = SYSTEM;
	m->m_nUid = -1;
	m->m_nConnectTimeout = DEFAULT_CONNECT_TIMEOUT;
	m->m_nRequestTimeout = DEFAULT_REQUEST_TIMEOUT;
	m->m_hPort = -1;
	m->m_nPid = -1;
	m->m_nRefCount = 0;
	m->m_pcWatcher = NULL;
}

/* "l:<server>:<uid>" */
static std::string user_port_name( const std::string &cServer, int nUid )
{
	char zName[256];
	snprintf( zName, sizeof( zName ), SERVER_USER_PORT_FORMAT, cServer.c_str(), nUid );
	return zName;
}

ServerLink::ServerLink( const std::string &cServer, const std::string &cService, Scope eScope, int nUid )
{
	m = new Private;
	m->m_cServer = cServer;
	m->m_cService = cService;
	m->m_eScope = eScope;
	if( eScope == PER_USER )
	{
		m->m_nUid = nUid < 0 ? (int)getuid() : nUid;
		m->m_cPortName = user_port_name( cServer, m->m_nUid );
	}
	else
	{
		m->m_nUid = -1;
		m->m_cPortName = "l:" + cServer;
	}
	m->m_nConnectTimeout = DEFAULT_CONNECT_TIMEOUT;
	m->m_nRequestTimeout = DEFAULT_REQUEST_TIMEOUT;
	m->m_hPort = -1;
	m->m_nPid = -1;
	m->m_nRefCount = 0;
	m->m_pcWatcher = NULL;
}

ServerLink::Scope ServerLink::GetScope() const
{
	return m->m_eScope;
}

int ServerLink::GetUid() const
{
	m->m_cLock.Lock();
	int nUid = m->m_nUid;
	m->m_cLock.Unlock();
	return nUid;
}

status_t ServerLink::SetUid( int nUid )
{
	if( m->m_eScope != PER_USER || nUid < 0 )
		return -EINVAL;
	m->m_cLock.Lock();
	if( nUid != m->m_nUid )
	{
		m->m_nUid = nUid;
		m->m_cPortName = user_port_name( m->m_cServer, nUid );
		m->m_hPort = -1;			/* found again by the next request */
		m->m_nPid = -1;
	}
	m->m_cLock.Unlock();
	return 0;
}

std::string ServerLink::GetPortName() const
{
	m->m_cLock.Lock();
	std::string cName = m->m_cPortName;
	m->m_cLock.Unlock();
	return cName;
}

ServerLink::~ServerLink()
{
	StopWatching();
	delete m;
}

const std::string &ServerLink::GetServerName() const
{
	return m->m_cServer;
}

const std::string &ServerLink::GetServiceName() const
{
	return m->m_cService;
}

void ServerLink::SetTimeouts( bigtime_t nConnect, bigtime_t nRequest )
{
	m->m_cLock.Lock();
	m->m_nConnectTimeout = nConnect < 0 ? 0 : nConnect;
	m->m_nRequestTimeout = nRequest;
	m->m_cLock.Unlock();
}

void ServerLink::AddRef()
{
	m->m_cLock.Lock();
	m->m_nRefCount++;
	m->m_cLock.Unlock();
}

int ServerLink::Release()
{
	m->m_cLock.Lock();
	int nLeft = --m->m_nRefCount;
	m->m_cLock.Unlock();
	return nLeft;
}

port_id ServerLink::GetPort() const
{
	m->m_cLock.Lock();
	port_id hPort = m->m_hPort;
	m->m_cLock.Unlock();
	return hPort;
}

bool ServerLink::IsConnected() const
{
	return port_alive( GetPort() );
}

void ServerLink::Reconnected()
{
}

/* The port is (now) hPort.  A new one after another: Reconnected(). */
void ServerLink::_Moved( port_id hNew )
{
	m->m_cLock.Lock();
	port_id hOld = m->m_hPort;
	m->m_hPort = hNew;
	m->m_cLock.Unlock();
	if( hOld >= 0 && hNew >= 0 && hOld != hNew )
		Reconnected();
}

port_id ServerLink::_Find()
{
	return find_port( GetPortName().c_str() );
}

status_t ServerLink::InitRequest( Message *pcRequest, Message *pcReply, std::string *pcReason, bigtime_t nTimeout )
{
	return SupervisorRequest( INIT_SERVER_PORT, pcRequest, pcReply, pcReason, nTimeout );
}

/* A request to init_server or loginserver (pzPort): the same requests and
   replies */
status_t ServerLink::SupervisorRequest( const char *pzPort, Message *pcRequest, Message *pcReply, std::string *pcReason,
										bigtime_t nTimeout )
{
	std::string cName = std::string( pzPort ).substr( 2 );		/* "l:" */
	port_id hPort = find_port( pzPort );
	if( hPort < 0 )
	{
		set_reason( pcReason, cName + " isn't running (no " + pzPort + " port)" );
		return -ENOENT;
	}
	if( Messenger( hPort ).SendMessage( pcRequest, pcReply, INFINITE_TIMEOUT, nTimeout ) < 0 )
	{
		set_reason( pcReason, cName + " didn't answer" );
		return -ETIMEDOUT;
	}
	return reply_error( pcReply, pcReason );
}

status_t ServerLink::Connect( std::string *pcReason )
{
	m->m_cLock.Lock();
	port_id hKnown = m->m_hPort;
	bigtime_t nTimeout = m->m_nConnectTimeout;
	m->m_cLock.Unlock();
	if( port_alive( hKnown ) )
		return 0;

	bigtime_t nEnd = get_system_time() + nTimeout;
	std::string cState;				/* what init last said */
	bigtime_t nNextAsk = 0;
	for( ;; )
	{
		port_id hPort = _Find();
		if( hPort >= 0 )
		{
			_Moved( hPort );
			return 0;
		}
		/* Who would know why it isn't there: init, or for a user server
		   loginserver, which runs the logged-in user's session services */
		bool bUser = m->m_eScope == PER_USER;
		const char *pzSupervisor = bUser ? LOGIN_SERVER_PORT : INIT_SERVER_PORT;
		const char *pzSupervisorName = bUser ? LOGIN_SERVER_NAME : INIT_SERVER_NAME;
		if( bUser && m->m_cService.empty() )
		{
			char zUid[16];
			snprintf( zUid, sizeof( zUid ), "%d", GetUid() );
			set_reason( pcReason, m->m_cServer + " isn't running for uid " + zUid + " (no " + GetPortName() + " port)" );
			return -ENOENT;
		}
		bigtime_t nNow = get_system_time();
		if( !m->m_cService.empty() && nNow >= nNextAsk )
		{
			/* Why isn't it there?  Ask (twice a second at most) */
			nNextAsk = nNow + 500000;
			Message cReq( INIT_GET_SERVICE ), cReply;
			cReq.AddString( "name", m->m_cService );
			if( bUser )
				cReq.AddInt32( "uid", GetUid() );
			std::string cWhy;
			status_t nError = SupervisorRequest( pzSupervisor, &cReq, &cReply, &cWhy, 2000000 );
			if( nError == -ENOENT && find_port( pzSupervisor ) < 0 )
			{
				set_reason( pcReason, m->m_cServer + " isn't running (no " + GetPortName() + " port), and " +
							pzSupervisorName + " isn't running" );
				return -ENOENT;
			}
			if( nError < 0 )
			{
				set_reason( pcReason, m->m_cServer + " isn't running: " + cWhy );
				return nError == -ETIMEDOUT ? -ETIMEDOUT : -ENOENT;
			}
			ServiceInfo cInfo;
			cInfo.FromMessage( cReply );
			cState = cInfo.GetStateName();
			if( !cInfo.m_cReason.empty() )
				cState += " (" + cInfo.m_cReason + ")";
			if( cInfo.m_nState == ServiceInfo::STOPPED || cInfo.m_nState == ServiceInfo::DONE || cInfo.m_nState == ServiceInfo::FAILED )
			{
				set_reason( pcReason, "the " + m->m_cService + " service is " + cState );
				return -ECONNREFUSED;
			}
		}
		if( nNow >= nEnd )
		{
			if( cState.empty() )
				set_reason( pcReason, m->m_cServer + " isn't running (no " + m->m_cPortName + " port)" );
			else
				set_reason( pcReason, "the " + m->m_cService + " service is still " + cState + " after " + seconds( nTimeout ) );
			return cState.empty() ? -ENOENT : -ETIMEDOUT;
		}
		snooze( 100000 );
	}
}

status_t ServerLink::SendRequest( Message *pcRequest, Message *pcReply, std::string *pcReason, bigtime_t nTimeout )
{
	if( nTimeout < 0 )
	{
		m->m_cLock.Lock();
		nTimeout = m->m_nRequestTimeout;
		m->m_cLock.Unlock();
	}
	for( int nAttempt = 0;; nAttempt++ )
	{
		status_t nError = Connect( pcReason );
		if( nError < 0 )
			return nError;
		port_id hPort = GetPort();
		if( Messenger( hPort ).SendMessage( pcRequest, pcReply, INFINITE_TIMEOUT, nTimeout ) >= 0 )
			return reply_error( pcReply, pcReason );

		int nErrno = errno;
		bool bTimedOut = nErrno == ETIME || nErrno == ETIMEDOUT;
		if( port_alive( hPort ) )
		{
			if( bTimedOut )
			{
				set_reason( pcReason, m->m_cServer + " didn't answer in " + seconds( nTimeout ) );
				return -ETIMEDOUT;
			}
			set_reason( pcReason, "can't send to " + m->m_cServer + ": " + strerror( nErrno ) );
			return -EIO;
		}
		/* Its port has gone.  Not sent at all: find it again (it may have
		   been restarted) and send once more.  Sent, but it went before it
		   answered: it may have done it, so don't send it twice. */
		if( bTimedOut || nAttempt > 0 )
		{
			set_reason( pcReason, m->m_cServer + " went away before it answered" );
			return -EIO;
		}
	}
}

status_t ServerLink::SendMessage( Message *pcMessage, std::string *pcReason )
{
	for( int nAttempt = 0;; nAttempt++ )
	{
		status_t nError = Connect( pcReason );
		if( nError < 0 )
			return nError;
		port_id hPort = GetPort();
		if( Messenger( hPort ).SendMessage( pcMessage ) >= 0 )
			return 0;
		if( port_alive( hPort ) || nAttempt > 0 )
		{
			set_reason( pcReason, "can't send to " + m->m_cServer + ": " + strerror( errno ) );
			return -EIO;
		}
	}
}

/* ---------------------------------------------------------------------- */
/* Watching                                                                */

bool ServerLink::IsWatching() const
{
	m->m_cLock.Lock();
	bool bWatching = m->m_pcWatcher != NULL;
	m->m_cLock.Unlock();
	return bWatching;
}

status_t ServerLink::StartWatching( std::string *pcReason )
{
	m->m_cLock.Lock();
	if( m->m_pcWatcher != NULL )
	{
		m->m_cLock.Unlock();
		return 0;
	}
	port_id hInit = find_port( INIT_SERVER_PORT );
	if( hInit < 0 )
	{
		m->m_cLock.Unlock();
		set_reason( pcReason, "init_server isn't running (no " INIT_SERVER_PORT " port)" );
		return -ENOENT;
	}
	ServerLinkWatcher *pcWatcher = new ServerLinkWatcher( this, m->m_cServer );
	pcWatcher->Run();
	m->m_pcWatcher = pcWatcher;
	m->m_cLock.Unlock();

	Message cReq( INIT_WATCH );
	cReq.AddInt32( "port", pcWatcher->GetMsgPort() );
	status_t nError = 0;
	if( Messenger( hInit ).SendMessage( &cReq, pcWatcher ) < 0 )
	{
		set_reason( pcReason, "can't send to init_server" );
		nError = -EIO;
	}
	else
	{
		bigtime_t nEnd = get_system_time() + 5000000;
		while( !pcWatcher->m_bReplied && get_system_time() < nEnd )
			snooze( 10000 );
		if( !pcWatcher->m_bReplied )
		{
			set_reason( pcReason, "init_server didn't answer" );
			nError = -ETIMEDOUT;
		}
		else if( pcWatcher->m_nError < 0 )
		{
			set_reason( pcReason, std::string( "init_server refused: " ) + strerror( -pcWatcher->m_nError ) );
			nError = pcWatcher->m_nError;
		}
	}
	if( nError < 0 )
		StopWatching();
	return nError;
}

void ServerLink::StopWatching()
{
	m->m_cLock.Lock();
	ServerLinkWatcher *pcWatcher = m->m_pcWatcher;
	m->m_pcWatcher = NULL;
	m->m_cLock.Unlock();
	if( pcWatcher == NULL )
		return;

	port_id hInit = find_port( INIT_SERVER_PORT );
	if( hInit >= 0 )
	{
		Message cReq( INIT_UNWATCH );
		cReq.AddInt32( "port", pcWatcher->GetMsgPort() );
		Messenger( hInit ).SendMessage( &cReq, pcWatcher );
	}
	/* Waits for a ServicesChanged() that is running to end */
	pcWatcher->Lock();
	pcWatcher->m_pcLink = NULL;
	pcWatcher->Unlock();
	pcWatcher->PostMessage( M_QUIT );
}

status_t ServerLink::WatchRestarts()
{
	if( m->m_eScope == PER_USER )
		return -ENOSYS;		/* loginserver runs user servers, and doesn't take INIT_WATCH yet */
	if( m->m_cService.empty() )
		return -EINVAL;
	return StartWatching();
}

void ServerLink::_Changed( Message *pcMessage )
{
	ServicesChanged( pcMessage );
}

void ServerLink::ServicesChanged( Message *pcMessage )
{
	if( m->m_cService.empty() )
		return;
	ServiceInfo cInfo;
	for( int i = 0; cInfo.FromMessage( *pcMessage, i ); i++ )
	{
		if( cInfo.m_cName != m->m_cService )
			continue;
		if( cInfo.m_nState != ServiceInfo::READY || cInfo.m_nPid < 0 )
			continue;
		m->m_cLock.Lock();
		bool bNew = cInfo.m_nPid != m->m_nPid;
		m->m_nPid = cInfo.m_nPid;
		m->m_cLock.Unlock();
		if( bNew )
		{
			port_id hPort = _Find();
			if( hPort >= 0 )
				_Moved( hPort );
		}
	}
}
