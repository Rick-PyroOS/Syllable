#ifndef __F_INPUTSERVER_SETTINGS_H__
#define __F_INPUTSERVER_SETTINGS_H__

#include <atheos/types.h>

namespace os
{

// Defaults, taken from the appserver's AppserverConfig constructor
static const char* const DEFAULT_KEYMAP					= "American";
static const bigtime_t	 DEFAULT_KEY_DELAY				= 300LL;
static const bigtime_t	 DEFAULT_KEY_REPEAT				= 30LL;
static const bigtime_t	 DEFAULT_DOUBLECLICK_DELAY		= 500000LL;
static const float		 DEFAULT_MOUSE_SPEED			= 1.5f;
static const float		 DEFAULT_MOUSE_ACCELERATION		= 0.0f;
static const bool		 DEFAULT_MOUSE_SWAP_BUTTONS		= false;

// Filters to load: the file names, in INPUTSERVER_FILTERS_DIR, of the filters
// in the "enabled_filters" list of the settings file (one string per filter).
// A filter that is not in the list is not loaded, at start-up or when it is
// copied into the folder. The list ends with NULL.
static const char* const SETTINGS_ENABLED_FILTERS		= "enabled_filters";
// Shortcuts (global keyboard shortcuts, filters/shortcuts) is on by default.
// Voyeur (the event viewer, a debugging aid) is turned on from Preferences >
// InputAddons when it is wanted.  A settings file that already has the list
// keeps it: there, shortcuts is turned on from InputAddons too.
static const char* const DEFAULT_ENABLED_FILTERS[]		= { "shortcuts", NULL };

// Devices and input methods are loaded unless they are in these lists (file
// names in INPUTSERVER_DEVICES_DIR / INPUTSERVER_METHODS_DIR). Both are empty
// by default. os::AddonManager (<servers/inputserver/addonmanager.h>) reads
// and changes all three lists.
static const char* const SETTINGS_DISABLED_DEVICES		= "disabled_devices";
static const char* const SETTINGS_DISABLED_METHODS		= "disabled_methods";

}

#endif /* __F_INPUTSERVER_SETTINGS_H__ */
