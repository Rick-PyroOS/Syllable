/*
 *  The Syllable input server
 *	addonmanager.cpp - list the input server's add-ons and turn them on or off
 *	(see <servers/inputserver/addonmanager.h>)
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#include <posix/errno.h>
#include <string.h>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <algorithm>

#include <atheos/msgport.h>
#include <storage/file.h>
#include <storage/directory.h>
#include <util/message.h>
#include <util/messenger.h>
#include <util/settings.h>

#include <servers/inputserver/addonmanager.h>
#include <servers/inputserver/protocol.h>

/* The server's paths and settings names; header-only constants */
#include "../server/inputserverpaths.h"
#include "../server/settings.h"

using namespace os;

/* How long to wait for the input server to answer */
static const bigtime_t SERVER_TIMEOUT = 5000000LL;

class AddonManager::Private
{
public:
	Private() : m_bServer( false ) {}

	std::vector<InputAddonInfo>	m_cAddons;
	bool						m_bServer;
};

/* The file name part of a path */
static const char* leaf_name( const String& cName )
{
	const char* pzName = strrchr( cName.c_str(), '/' );
	return ( pzName == NULL ) ? cName.c_str() : pzName + 1;
}

/* The settings list a type is kept in, and whether being in it means enabled */
static const char* list_name( InputAddonType eType, bool* pbOptIn )
{
	switch( eType )
	{
		case INPUT_ADDON_FILTER:
			*pbOptIn = true;
			return SETTINGS_ENABLED_FILTERS;
		case INPUT_ADDON_METHOD:
			*pbOptIn = false;
			return SETTINGS_DISABLED_METHODS;
		case INPUT_ADDON_DEVICE:
		default:
			*pbOptIn = false;
			return SETTINGS_DISABLED_DEVICES;
	}
}

static bool settings_list_has( const Settings* pcSettings, const char* pzList, const char* pzName )
{
	String cEntry;
	for( int i = 0; pcSettings->FindString( pzList, &cEntry, i ) == 0; i++ )
		if( cEntry == pzName )
			return true;
	return false;
}

/* Open the settings file, or NULL. bWrite creates it (and its folder). */
static Settings* open_settings( bool bWrite )
{
	if( bWrite && !Directory::Exists( INPUTSERVER_CONFIG_DIR ) )
		Directory::Create( INPUTSERVER_CONFIG_DIR, S_IRWXU | S_IRGRP | S_IXGRP | S_IROTH | S_IXOTH );

	try
	{
		return new Settings( new File( INPUTSERVER_SETTINGS_FILE, bWrite ? ( O_RDWR | O_CREAT ) : O_RDONLY ) );
	}
	catch( ... )
	{
		return NULL;
	}
}

static port_id input_server_port()
{
	return find_port( INPUTSERVER_PORT_NAME );
}


/* ---- Static helpers ---- */

const char* AddonManager::GetTypeName( InputAddonType eType )
{
	switch( eType )
	{
		case INPUT_ADDON_DEVICE:	return "device";
		case INPUT_ADDON_METHOD:	return "method";
		case INPUT_ADDON_FILTER:	return "filter";
		default:					return "unknown";
	}
}

const char* AddonManager::GetDirectory( InputAddonType eType )
{
	switch( eType )
	{
		case INPUT_ADDON_DEVICE:	return INPUTSERVER_DEVICES_DIR;
		case INPUT_ADDON_METHOD:	return INPUTSERVER_METHODS_DIR;
		case INPUT_ADDON_FILTER:	return INPUTSERVER_FILTERS_DIR;
		default:					return NULL;
	}
}

status_t AddonManager::ListDirectory( InputAddonType eType, std::vector<String>& cNames )
{
	const char* pzDir = GetDirectory( eType );
	if( pzDir == NULL )
		return -EINVAL;

	DIR* pcDir = opendir( pzDir );
	if( pcDir == NULL )
		return -errno;

	struct dirent* psEntry;
	while( ( psEntry = readdir( pcDir ) ) != NULL )
	{
		if( psEntry->d_name[0] == '.' )		/* ".", ".." and hidden files */
			continue;
		cNames.push_back( String( psEntry->d_name ) );
	}
	closedir( pcDir );

	std::sort( cNames.begin(), cNames.end() );
	return 0;
}

bool AddonManager::IsEnabled( const Settings* pcSettings, InputAddonType eType, const String& cName )
{
	const char* pzName = leaf_name( cName );
	bool bOptIn;
	const char* pzList = list_name( eType, &bOptIn );

	if( pcSettings == NULL || pcSettings->GetNameInfo( pzList ) < 0 )
	{
		/* Not in the settings: the defaults */
		if( eType != INPUT_ADDON_FILTER )
			return true;
		for( int i = 0; DEFAULT_ENABLED_FILTERS[i] != NULL; i++ )
			if( strcmp( DEFAULT_ENABLED_FILTERS[i], pzName ) == 0 )
				return true;
		return false;
	}

	bool bListed = settings_list_has( pcSettings, pzList, pzName );
	return bOptIn ? bListed : !bListed;
}

void AddonManager::SetEnabled( Settings* pcSettings, InputAddonType eType, const String& cName, bool bEnabled )
{
	if( pcSettings == NULL )
		return;

	AddDefaults( pcSettings );

	const char* pzName = leaf_name( cName );
	bool bOptIn;
	const char* pzList = list_name( eType, &bOptIn );
	bool bWantListed = ( bEnabled == bOptIn );

	/* Take it out (every copy), then add it back if it belongs in the list */
	String cEntry;
	for( int i = 0; pcSettings->FindString( pzList, &cEntry, i ) == 0; )
	{
		if( cEntry == pzName || cEntry.empty() )
			pcSettings->RemoveData( pzList, i );
		else
			i++;
	}
	if( bWantListed )
		pcSettings->AddString( pzList, pzName );

	/* Removing the last entry removes the name itself, and a missing
	 * enabled_filters means "the defaults" to IsEnabled() and to the
	 * server's LoadConfig(). Keep an empty entry so "no filters" stays saved;
	 * "" never matches a file name. */
	if( bOptIn && pcSettings->GetNameInfo( pzList ) < 0 )
		pcSettings->AddString( pzList, "" );
}

bool AddonManager::AddDefaults( Settings* pcSettings )
{
	if( pcSettings == NULL )
		return false;

	bool bAdded = false;
	if( pcSettings->GetNameInfo( SETTINGS_ENABLED_FILTERS ) < 0 )
	{
		for( int i = 0; DEFAULT_ENABLED_FILTERS[i] != NULL; i++ )
			pcSettings->AddString( SETTINGS_ENABLED_FILTERS, DEFAULT_ENABLED_FILTERS[i] );
		bAdded = true;
	}
	/* The opt-out lists start empty; a missing one already means "none" */
	return bAdded;
}

void AddonManager::AddToMessage( Message* pcMessage, const InputAddonInfo& cInfo )
{
	pcMessage->AddInt32( INPUTSERVER_ADDON_TYPE, (int32)cInfo.m_eType );
	pcMessage->AddString( INPUTSERVER_ADDON_NAME, cInfo.m_cName );
	pcMessage->AddString( INPUTSERVER_ADDON_PATH, cInfo.m_cPath );
	pcMessage->AddBool( INPUTSERVER_ADDON_ENABLED, cInfo.m_bEnabled );
	pcMessage->AddBool( INPUTSERVER_ADDON_LOADED, cInfo.m_bLoaded );
}

status_t AddonManager::FindInMessage( const Message* pcMessage, int nIndex, InputAddonInfo* pcInfo )
{
	int32 nType;
	status_t nError = pcMessage->FindInt32( INPUTSERVER_ADDON_TYPE, &nType, nIndex );
	if( nError < 0 )
		return nError;
	if( nType < 0 || nType >= INPUT_ADDON_TYPE_COUNT )
		return -EINVAL;
	pcInfo->m_eType = (InputAddonType)nType;
	if( pcMessage->FindString( INPUTSERVER_ADDON_NAME, &pcInfo->m_cName, nIndex ) < 0 )
		return -EINVAL;
	if( pcMessage->FindString( INPUTSERVER_ADDON_PATH, &pcInfo->m_cPath, nIndex ) < 0 )
		pcInfo->m_cPath = String( GetDirectory( pcInfo->m_eType ) ) + "/" + pcInfo->m_cName;
	if( pcMessage->FindBool( INPUTSERVER_ADDON_ENABLED, &pcInfo->m_bEnabled, nIndex ) < 0 )
		pcInfo->m_bEnabled = false;
	if( pcMessage->FindBool( INPUTSERVER_ADDON_LOADED, &pcInfo->m_bLoaded, nIndex ) < 0 )
		pcInfo->m_bLoaded = false;
	return 0;
}


/* ---- The client ---- */

AddonManager::AddonManager()
{
	m = new Private;
	Refresh();
}

AddonManager::~AddonManager()
{
	delete m;
}

bool AddonManager::IsServerRunning() const
{
	return m->m_bServer;
}

const std::vector<InputAddonInfo>& AddonManager::GetAddons() const
{
	return m->m_cAddons;
}

const InputAddonInfo* AddonManager::FindAddon( InputAddonType eType, const String& cName ) const
{
	const char* pzName = leaf_name( cName );
	for( uint i = 0; i < m->m_cAddons.size(); i++ )
		if( m->m_cAddons[i].m_eType == eType && m->m_cAddons[i].m_cName == pzName )
			return &m->m_cAddons[i];
	return NULL;
}

status_t AddonManager::Refresh()
{
	m->m_cAddons.clear();
	m->m_bServer = false;

	/* Ask the input server: it knows what is loaded */
	port_id hPort = input_server_port();
	if( hPort >= 0 )
	{
		Message cReq( IS_GET_ADDONS );
		Message cReply;
		/* An input server that predates IS_GET_ADDONS does not answer: the
		 * timeout then falls through to the settings file */
		if( Messenger( hPort ).SendMessage( &cReq, &cReply, SERVER_TIMEOUT, SERVER_TIMEOUT ) >= 0 )
		{
			InputAddonInfo cInfo;
			for( int i = 0; FindInMessage( &cReply, i, &cInfo ) == 0; i++ )
				m->m_cAddons.push_back( cInfo );
			m->m_bServer = true;
			return 0;
		}
	}

	/* No input server (or an old one): the folders and the settings file */
	Settings* pcSettings = open_settings( false );
	if( pcSettings != NULL && pcSettings->Load() != 0 )
	{
		delete pcSettings;
		pcSettings = NULL;
	}

	for( int nType = 0; nType < INPUT_ADDON_TYPE_COUNT; nType++ )
	{
		std::vector<String> cNames;
		ListDirectory( (InputAddonType)nType, cNames );
		for( uint i = 0; i < cNames.size(); i++ )
		{
			InputAddonInfo cInfo;
			cInfo.m_eType = (InputAddonType)nType;
			cInfo.m_cName = cNames[i];
			cInfo.m_cPath = String( GetDirectory( cInfo.m_eType ) ) + "/" + cNames[i];
			cInfo.m_bEnabled = IsEnabled( pcSettings, cInfo.m_eType, cNames[i] );
			cInfo.m_bLoaded = false;
			m->m_cAddons.push_back( cInfo );
		}
	}

	delete pcSettings;
	return 0;
}

status_t AddonManager::SetEnabled( InputAddonType eType, const String& cName, bool bEnabled )
{
	if( eType < 0 || eType >= INPUT_ADDON_TYPE_COUNT )
		return -EINVAL;

	const char* pzName = leaf_name( cName );
	bool bLoaded = false;
	bool bSaved = false;	/* the setting was changed (whatever the load did) */
	status_t nError;

	port_id hPort = input_server_port();
	if( hPort >= 0 )
	{
		/* The server owns the settings file (it saves it on exit), so it
		 * has to make the change */
		Message cReq( IS_SET_ADDON_ENABLED );
		cReq.AddInt32( INPUTSERVER_ADDON_TYPE, (int32)eType );
		cReq.AddString( INPUTSERVER_ADDON_NAME, pzName );
		cReq.AddBool( INPUTSERVER_ADDON_ENABLED, bEnabled );
		Message cReply;
		nError = Messenger( hPort ).SendMessage( &cReq, &cReply, SERVER_TIMEOUT, SERVER_TIMEOUT );
		if( nError >= 0 )
		{
			bSaved = true;
			int32 nResult = 0;
			cReply.FindInt32( "error", &nResult );
			cReply.FindBool( INPUTSERVER_ADDON_LOADED, &bLoaded );
			nError = nResult;
		}
	}
	else
	{
		Settings* pcSettings = open_settings( true );
		if( pcSettings == NULL )
			return -EACCES;
		pcSettings->Load();		/* a new, empty file is fine */
		SetEnabled( pcSettings, eType, pzName, bEnabled );
		nError = ( pcSettings->Save() == 0 ) ? 0 : -EIO;
		bSaved = ( nError == 0 );
		delete pcSettings;
	}

	/* Keep our list in step. The setting is saved even when the add-on
	 * failed to load, so the entry shows it enabled but not loaded. */
	for( uint i = 0; bSaved && i < m->m_cAddons.size(); i++ )
	{
		InputAddonInfo& cInfo = m->m_cAddons[i];
		if( cInfo.m_eType == eType && cInfo.m_cName == pzName )
		{
			cInfo.m_bEnabled = bEnabled;
			cInfo.m_bLoaded = bLoaded;
		}
	}

	return nError;
}
