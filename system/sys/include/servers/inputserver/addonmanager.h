/*
 *  The Syllable input server
 *	addonmanager.h - list the input server's add-ons and turn them on or off
 *
 *  The input server loads three kinds of add-on from
 *  /system/drivers/servers/inputserver/{devices,methods,filters}. Which of
 *  them it loads is kept in its settings file
 *  (/system/config/inputserver/Settings):
 *
 *    enabled_filters   the filters to load, by file name (opt-in: a filter
 *                      that is not listed is not loaded; none by default)
 *    disabled_devices  the devices NOT to load, by file name (opt-out)
 *    disabled_methods  the input methods NOT to load, by file name (opt-out)
 *
 *  AddonManager is how a program reads and changes that. While the input
 *  server runs, AddonManager asks it (IS_GET_ADDONS, IS_SET_ADDON_ENABLED in
 *  protocol.h): the server saves the setting and loads or unloads the add-on
 *  at once. When it does not run, AddonManager reads and writes the settings
 *  file itself, for the next start.
 *
 *  The static helpers work on an os::Settings the caller owns; the input
 *  server uses them on its own settings so both sides agree on the format.
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#ifndef __F_INPUTSERVER_ADDONMANAGER_H__
#define __F_INPUTSERVER_ADDONMANAGER_H__

#include <vector>

#include <atheos/types.h>
#include <util/string.h>

namespace os
{
#if 0
}	// Fool Emacs auto-indent
#endif

class Settings;
class Message;

enum InputAddonType
{
	INPUT_ADDON_DEVICE = 0,
	INPUT_ADDON_METHOD,
	INPUT_ADDON_FILTER,
	INPUT_ADDON_TYPE_COUNT
};

/* One add-on file */
class InputAddonInfo
{
public:
	InputAddonInfo() : m_eType( INPUT_ADDON_DEVICE ), m_bEnabled( false ), m_bLoaded( false ) {}

	String			m_cName;		/* file name, e.g. "ps2mouse" */
	String			m_cPath;		/* full path */
	InputAddonType	m_eType;
	bool			m_bEnabled;		/* loaded at start-up / when copied in */
	bool			m_bLoaded;		/* running now (only known while the server runs) */
};

class AddonManager
{
public:
	AddonManager();
	~AddonManager();

	/* Read the list again: from the input server if it runs, otherwise
	 * from the add-on folders and the settings file */
	status_t		Refresh();

	/* True when the last Refresh() reached the input server */
	bool			IsServerRunning() const;

	const std::vector<InputAddonInfo>&	GetAddons() const;
	const InputAddonInfo*				FindAddon( InputAddonType eType, const String& cName ) const;

	/* Enable or disable an add-on. With the input server running it is loaded
	 * or unloaded at once; either way it is saved in the settings file.
	 * Updates the entry in GetAddons(). */
	status_t		SetEnabled( InputAddonType eType, const String& cName, bool bEnabled );

	/* ---- Shared by the input server and AddonManager ---- */

	/* "device", "method", "filter" */
	static const char*	GetTypeName( InputAddonType eType );
	/* The folder the add-ons of a type are loaded from */
	static const char*	GetDirectory( InputAddonType eType );
	/* File names of the add-ons in GetDirectory( eType ), sorted */
	static status_t		ListDirectory( InputAddonType eType, std::vector<String>& cNames );

	/* Is the add-on (a file name or a path) enabled in pcSettings?
	 * pcSettings may be NULL: the defaults then apply. */
	static bool			IsEnabled( const Settings* pcSettings, InputAddonType eType, const String& cName );
	/* Enable or disable it in pcSettings (does not save) */
	static void			SetEnabled( Settings* pcSettings, InputAddonType eType, const String& cName, bool bEnabled );
	/* Add the default add-on lists to pcSettings where they are missing;
	 * returns true if it added any */
	static bool			AddDefaults( Settings* pcSettings );

	/* Add-on list <-> message (the IS_GET_ADDONS reply) */
	static void			AddToMessage( Message* pcMessage, const InputAddonInfo& cInfo );
	static status_t		FindInMessage( const Message* pcMessage, int nIndex, InputAddonInfo* pcInfo );

private:
	AddonManager( const AddonManager& );
	AddonManager& operator=( const AddonManager& );

	class Private;
	Private* m;
};

}

#endif /* __F_INPUTSERVER_ADDONMANAGER_H__ */
