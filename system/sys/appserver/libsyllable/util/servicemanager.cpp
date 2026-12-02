/*  libsyllable.so - the highlevel API library for Syllable
 *
 *  os::ServiceManager (see <util/servicemanager.h>): init_server's protocol
 *  (<servers/libserver/protocol.h>) on an os::ServerLink to l:init_server.
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */
#include <errno.h>
#include <util/servicemanager.h>
#include <util/handler.h>
#include <util/locker.h>
#include <util/messenger.h>
#include <servers/libserver/protocol.h>

using namespace os;

typedef char services_changed_matches[ (int)ServiceManager::M_SERVICES_CHANGED == (int)INIT_SERVICE_CHANGED ? 1 : -1 ];
typedef char logout_matches[ (int)ServiceManager::LOGOUT == (int)INIT_SHUTDOWN_LOGOUT ? 1 : -1 ];
typedef char poweroff_matches[ (int)ServiceManager::POWEROFF == (int)INIT_SHUTDOWN_POWEROFF ? 1 : -1 ];
typedef char reboot_matches[ (int)ServiceManager::REBOOT == (int)INIT_SHUTDOWN_REBOOT ? 1 : -1 ];

static Locker g_cInstanceLock( "service_manager_instance" );
static ServiceManager *g_pcInstance = NULL;

class ServiceManager::Private
{
public:
	Private() : m_cLock( "service_manager_watchers" ) {}
	struct Watcher
	{
		Handler *m_pcHandler;
		Messenger m_cTarget;
		std::string m_cName;		/* "": every service */
	};
	std::vector<Watcher> m_cWatchers;
	Locker m_cLock;
};

ServiceManager::ServiceManager()
	: ServerLink( INIT_SERVER_NAME )
{
	d = new Private;
	/* init is there from boot on, or not at all: don't wait for it */
	SetTimeouts( 0, DEFAULT_REQUEST_TIMEOUT );
}

ServiceManager::~ServiceManager()
{
	StopWatching();
	delete d;
}

ServiceManager *ServiceManager::Get()
{
	g_cInstanceLock.Lock();
	if( g_pcInstance == NULL )
		g_pcInstance = new ServiceManager();
	ServiceManager *pcManager = g_pcInstance;
	pcManager->AddRef();
	g_cInstanceLock.Unlock();
	return pcManager;
}

void ServiceManager::Put()
{
	g_cInstanceLock.Lock();
	if( Release() <= 0 )
	{
		if( g_pcInstance == this )
			g_pcInstance = NULL;
		g_cInstanceLock.Unlock();
		delete this;
		return;
	}
	g_cInstanceLock.Unlock();
}

status_t ServiceManager::Simple( int nCode, const std::string &cName, Message *pcReply, std::string *pcReason )
{
	Message cReq( nCode );
	if( !cName.empty() )
		cReq.AddString( "name", cName );
	return SendRequest( &cReq, pcReply, pcReason );
}

status_t ServiceManager::ListServices( std::vector<ServiceInfo> *pcList, std::string *pcReason )
{
	Message cReply;
	status_t nError = Simple( INIT_LIST_SERVICES, "", &cReply, pcReason );
	pcList->clear();
	if( nError == 0 )
		*pcList = ServiceInfo::ListFromMessage( cReply );
	return nError;
}

status_t ServiceManager::GetService( const std::string &cName, ServiceInfo *pcInfo, std::string *pcReason )
{
	Message cReply;
	status_t nError = Simple( INIT_GET_SERVICE, cName, &cReply, pcReason );
	*pcInfo = ServiceInfo();
	if( nError == 0 )
		pcInfo->FromMessage( cReply );
	return nError;
}

status_t ServiceManager::GetOrder( std::vector<std::string> *pcNames, std::string *pcReason )
{
	Message cReply;
	status_t nError = Simple( INIT_GET_ORDER, "", &cReply, pcReason );
	pcNames->clear();
	std::string cName;
	for( int i = 0; nError == 0 && cReply.FindString( "name", &cName, i ) == 0; i++ )
		pcNames->push_back( cName );
	return nError;
}

status_t ServiceManager::Start( const std::string &cName, std::string *pcReason )
{
	Message cReply;
	return Simple( INIT_START_SERVICE, cName, &cReply, pcReason );
}

status_t ServiceManager::Restart( const std::string &cName, std::string *pcReason )
{
	Message cReply;
	return Simple( INIT_RESTART_SERVICE, cName, &cReply, pcReason );
}

status_t ServiceManager::Stop( const std::string &cName, bool bWithDependents, std::string *pcReason,
							   std::vector<std::string> *pcDependents )
{
	Message cReq( INIT_STOP_SERVICE ), cReply;
	cReq.AddString( "name", cName );
	if( bWithDependents )
		cReq.AddBool( "with_dependents", true );
	status_t nError = SendRequest( &cReq, &cReply, pcReason );
	if( pcDependents != NULL )
	{
		pcDependents->clear();
		std::string cList;
		if( cReply.FindString( "dependents", &cList ) == 0 )
		{
			ServiceInfo cSplit;
			cSplit.m_cRequires = cList;
			*pcDependents = cSplit.GetRequires();
		}
	}
	return nError;
}

status_t ServiceManager::SetOption( const std::string &cName, const std::string &cKey, const std::string &cValue,
									std::string *pcNote, std::string *pcFile, std::string *pcReason )
{
	Message cReq( INIT_SET_SERVICE_OPTION ), cReply;
	cReq.AddString( "name", cName );
	if( cKey == "enabled" )
	{
		if( cValue == "yes" || cValue == "true" || cValue == "on" || cValue == "1" )
			cReq.AddBool( "enabled", true );
		else if( cValue == "no" || cValue == "false" || cValue == "off" || cValue == "0" )
			cReq.AddBool( "enabled", false );
		else
		{
			if( pcReason != NULL )
				*pcReason = "enabled is yes or no, not \"" + cValue + "\"";
			return -EINVAL;
		}
	}
	else if( cKey == "restart" )
		cReq.AddString( "restart", cValue );
	else
	{
		if( pcReason != NULL )
			*pcReason = "no option \"" + cKey + "\" (there are enabled and restart)";
		return -EINVAL;
	}
	status_t nError = SendRequest( &cReq, &cReply, pcReason );
	if( nError == 0 )
	{
		if( pcNote != NULL )
			cReply.FindString( "note", pcNote );
		if( pcFile != NULL )
			cReply.FindString( "file", pcFile );
	}
	return nError;
}

/* M_SERVER_SET_DEBUG to the service's own port; pbSet NULL: only ask */
static status_t send_debug( ServiceManager *pcManager, const std::string &cName, const bool *pbSet, bool *pbOn,
							std::string *pcReason )
{
	ServiceInfo cInfo;
	status_t nError = pcManager->GetService( cName, &cInfo, pcReason );
	if( nError < 0 )
		return nError;
	if( cInfo.m_nPid < 0 || cInfo.m_nPort < 0 )
	{
		if( pcReason != NULL )
			*pcReason = cName + " isn't running";
		return -ESRCH;
	}
	Message cReq( M_SERVER_SET_DEBUG ), cReply;
	if( pbSet != NULL )
		cReq.AddBool( "debug", *pbSet );
	Messenger cTarget( (port_id)cInfo.m_nPort );
	nError = cTarget.SendMessage( &cReq, &cReply, ServerLink::DEFAULT_REQUEST_TIMEOUT, ServerLink::DEFAULT_REQUEST_TIMEOUT );
	if( nError < 0 )
	{
		if( pcReason != NULL )
			*pcReason = cName + " didn't answer";
		return nError == -ETIMEDOUT ? -ETIMEDOUT : nError;
	}
	int32 nResult = 0;
	bool bOn = false;
	if( cReply.GetCode() != M_SERVER_SET_DEBUG || cReply.FindBool( "debug", &bOn ) != 0 )
	{
		if( pcReason != NULL )
			*pcReason = cName + " has no debug switch (it doesn't handle M_SERVER_SET_DEBUG)";
		return -ENOSYS;
	}
	if( cReply.FindInt32( "error", &nResult ) == 0 && nResult < 0 )
		return nResult;
	if( pbOn != NULL )
		*pbOn = bOn;
	return 0;
}

status_t ServiceManager::SetDebug( const std::string &cName, bool bOn, std::string *pcReason )
{
	return send_debug( this, cName, &bOn, NULL, pcReason );
}

status_t ServiceManager::GetDebug( const std::string &cName, bool *pbOn, std::string *pcReason )
{
	return send_debug( this, cName, NULL, pbOn, pcReason );
}

/* ---------------------------------------------------------------------- */
/* Watching                                                                */

status_t ServiceManager::Shutdown( int nMode, std::string *pcReason, std::vector<std::string> *pcStillOpen,
								   int nCloseTimeout )
{
	Message cReq( M_SYSTEM_SHUTDOWN ), cReply;
	cReq.AddInt32( "action", nMode );
	if( nCloseTimeout > 0 )
		cReq.AddInt32( "close_timeout", nCloseTimeout );
	bool bWait = pcStillOpen != NULL && nMode == LOGOUT;
	if( bWait )
		cReq.AddBool( "wait", true );
	/* A waited-for logout lasts as long as the applications take to close */
	bigtime_t nTimeout = -1;
	if( bWait )
		nTimeout = (bigtime_t)( ( nCloseTimeout > 0 ? nCloseTimeout : INIT_CLOSE_TIMEOUT ) + 30 ) * 1000000;
	status_t nError = SendRequest( &cReq, &cReply, pcReason, nTimeout );
	if( pcStillOpen != NULL )
	{
		pcStillOpen->clear();
		std::string cName;
		for( int i = 0; nError == 0 && cReply.FindString( "still_open", &cName, i ) == 0; i++ )
			pcStillOpen->push_back( cName );
	}
	return nError;
}

status_t ServiceManager::SetSession( const std::string &cUser, int nUid, int nGid, const std::string &cHome,
									 std::string *pcReason )
{
	Message cReq( INIT_SET_SESSION ), cReply;
	cReq.AddString( "user", cUser );
	cReq.AddInt32( "uid", nUid );
	cReq.AddInt32( "gid", nGid );
	cReq.AddString( "home", cHome );
	return SendRequest( &cReq, &cReply, pcReason );
}

status_t ServiceManager::GetLog( const std::string &cName, std::vector<LogEntry> *pcEntries, int nTail, int64 nAfter,
								 int64 *pnLast, std::string *pcLog, std::string *pcReason )
{
	pcEntries->clear();
	int64 nLast = nAfter;
	bool bFirst = true;
	/* One reply holds at most a few KB: ask again after the last one while
	   init says there is more (the tail only on the first request) */
	for( int nRounds = 0; nRounds < 1000; nRounds++ )
	{
		Message cReq( INIT_GET_LOG ), cReply;
		cReq.AddString( "name", cName );
		cReq.AddInt64( "after", nLast );
		if( bFirst && nTail > 0 )
			cReq.AddInt32( "tail", nTail );
		status_t nError = SendRequest( &cReq, &cReply, pcReason );
		if( nError < 0 )
			return nError;
		if( bFirst && pcLog != NULL )
		{
			pcLog->clear();
			cReply.FindString( "log", pcLog );
		}
		bFirst = false;
		int64 nSeq;
		int i;
		for( i = 0; cReply.FindInt64( "seq", &nSeq, i ) == 0; i++ )
		{
			LogEntry sEntry;
			int32 nValue = 0;
			sEntry.m_nSeq = nSeq;
			sEntry.m_nTime = 0;
			cReply.FindInt64( "time", &sEntry.m_nTime, i );
			cReply.FindInt32( "level", &nValue, i );
			sEntry.m_nLevel = nValue;
			nValue = -1;
			cReply.FindInt32( "pid", &nValue, i );
			sEntry.m_nPid = nValue;
			cReply.FindString( "tag", &sEntry.m_cTag, i );
			cReply.FindString( "text", &sEntry.m_cText, i );
			pcEntries->push_back( sEntry );
			if( nSeq > nLast )
				nLast = nSeq;
		}
		bool bMore = false;
		cReply.FindBool( "more", &bMore );
		if( !bMore || i == 0 )
			break;
	}
	if( pnLast != NULL )
		*pnLast = nLast;
	return 0;
}

status_t ServiceManager::GetSession( std::string *pcUser, int *pnUid, int *pnGid, std::string *pcHome,
									 std::string *pcReason )
{
	Message cReq( INIT_GET_SESSION ), cReply;
	status_t nError = SendRequest( &cReq, &cReply, pcReason );
	int32 nUid = -1, nGid = -1;
	std::string cUser, cHome;
	if( nError == 0 )
	{
		cReply.FindString( "user", &cUser );
		cReply.FindInt32( "uid", &nUid );
		cReply.FindInt32( "gid", &nGid );
		cReply.FindString( "home", &cHome );
	}
	if( pcUser != NULL )
		*pcUser = cUser;
	if( pnUid != NULL )
		*pnUid = nUid;
	if( pnGid != NULL )
		*pnGid = nGid;
	if( pcHome != NULL )
		*pcHome = cHome;
	return nError;
}

status_t ServiceManager::Watch( Handler *pcHandler, const std::string &cName, std::string *pcReason )
{
	if( pcHandler == NULL || pcHandler->GetLooper() == NULL )
	{
		if( pcReason != NULL )
			*pcReason = "the handler isn't in a looper";
		return -EINVAL;
	}
	d->m_cLock.Lock();
	bool bFound = false;
	for( size_t i = 0; i < d->m_cWatchers.size(); i++ )
	{
		if( d->m_cWatchers[i].m_pcHandler == pcHandler )
		{
			d->m_cWatchers[i].m_cName = cName;
			bFound = true;
		}
	}
	if( !bFound )
	{
		Private::Watcher sWatcher;
		sWatcher.m_pcHandler = pcHandler;
		sWatcher.m_cTarget = Messenger( pcHandler );
		sWatcher.m_cName = cName;
		d->m_cWatchers.push_back( sWatcher );
	}
	d->m_cLock.Unlock();

	if( IsWatching() )
	{
		/* Already watching: the new handler needs a snapshot.  Watching
		   again makes init send one (everyone gets it; a snapshot is the
		   whole state, so a second one changes nothing). */
		StopWatching();
	}
	status_t nError = StartWatching( pcReason );
	if( nError < 0 )
		Unwatch( pcHandler );
	return nError;
}

void ServiceManager::Unwatch( Handler *pcHandler )
{
	d->m_cLock.Lock();
	for( size_t i = 0; i < d->m_cWatchers.size(); i++ )
	{
		if( d->m_cWatchers[i].m_pcHandler == pcHandler )
		{
			d->m_cWatchers.erase( d->m_cWatchers.begin() + i );
			break;
		}
	}
	bool bNone = d->m_cWatchers.empty();
	d->m_cLock.Unlock();
	if( bNone )
		StopWatching();
}

/* From init, on the link's thread: to every handler, each its part */
void ServiceManager::ServicesChanged( Message *pcMessage )
{
	bool bSnapshot = false;
	pcMessage->FindBool( "snapshot", &bSnapshot );
	std::vector<ServiceInfo> cList = ServiceInfo::ListFromMessage( *pcMessage );

	d->m_cLock.Lock();
	for( size_t i = 0; i < d->m_cWatchers.size(); )
	{
		Private::Watcher &sWatcher = d->m_cWatchers[i];
		Message cOut( M_SERVICES_CHANGED );
		if( bSnapshot )
			cOut.AddBool( "snapshot", true );
		int nCount = 0;
		for( size_t j = 0; j < cList.size(); j++ )
		{
			if( !sWatcher.m_cName.empty() && cList[j].m_cName != sWatcher.m_cName )
				continue;
			cList[j].ToMessage( &cOut );
			nCount++;
		}
		/* A message for a handler whose looper has gone fails: forget it */
		if( nCount > 0 && sWatcher.m_cTarget.SendMessage( &cOut ) < 0 )
		{
			d->m_cWatchers.erase( d->m_cWatchers.begin() + i );
			continue;
		}
		i++;
	}
	d->m_cLock.Unlock();
	ServerLink::ServicesChanged( pcMessage );
}
