#ifndef __F_INPUTSERVER_PATHS_H__
#define __F_INPUTSERVER_PATHS_H__

/* Filesystem paths used by the input server.
 * Collected here so the code reads by name rather than by literal path. */

namespace os
{

/* Device nodes published by input drivers */
static const char* const INPUT_DEVICE_DIR			= "/dev/input/";
/* Same directory without the trailing slash (used by StopMonitoringDevice) */
static const char* const INPUT_DEVICE_DIR_NO_SLASH	= "/dev/input";

/* Input server add-on directories */
static const char* const INPUTSERVER_ADDON_DIR		= "/system/drivers/servers/inputserver/";
static const char* const INPUTSERVER_DEVICES_DIR	= "/system/drivers/servers/inputserver/devices";
static const char* const INPUTSERVER_METHODS_DIR	= "/system/drivers/servers/inputserver/methods";
static const char* const INPUTSERVER_FILTERS_DIR	= "/system/drivers/servers/inputserver/filters";

/* Configuration: the input server's settings file (os::Settings format).
 * LoadConfig() creates the directory and the file with the defaults from
 * settings.h when either is missing. */
static const char* const INPUTSERVER_CONFIG_DIR		= "/system/config/inputserver";
static const char* const INPUTSERVER_SETTINGS_FILE	= "/system/config/inputserver/Settings";

/* Keymaps */
static const char* const KEYMAP_DIR					= "/system/keymaps";

}

#endif /* __F_INPUTSERVER_PATHS_H__ */
