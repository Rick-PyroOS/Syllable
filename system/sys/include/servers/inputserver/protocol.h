#ifndef __INPUTSERVER_PROTOCOL_H__
#define __INPUTSERVER_PROTOCOL_H__

#include <list>

#include <util/message.h>

using namespace std;

namespace os
{
#if 0
}	// Fool Emacs auto-indent
#endif

typedef std::list<Message> MessageList;

/* Public port of the input server (os::Application "input_server") */
static const char* const INPUTSERVER_PORT_NAME = "l:input_server";

/* Requests the input server answers on its port */
enum
{
	IS_GET_SETTINGS = 30001000,	/* reply: INPUTSERVER_SETTINGS_NAME object + INPUTSERVER_KEYMAP_NAME */
	IS_SET_SETTINGS,			/* optional INPUTSERVER_SETTINGS_NAME object and/or INPUTSERVER_KEYMAP_NAME */
	IS_GET_ADDONS,				/* reply: one entry per add-on file, see INPUTSERVER_ADDON_* (addonmanager.h) */
	IS_SET_ADDON_ENABLED		/* INPUTSERVER_ADDON_TYPE, _NAME, _ENABLED; reply: "error" (int32), INPUTSERVER_ADDON_LOADED */
};

/* Fields of IS_GET_ADDONS' reply (arrays, one index per add-on) and of IS_SET_ADDON_ENABLED */
static const char* const INPUTSERVER_ADDON_TYPE		= "addon_type";		/* int32: os::InputAddonType */
static const char* const INPUTSERVER_ADDON_NAME		= "addon_name";		/* string: file name */
static const char* const INPUTSERVER_ADDON_PATH		= "addon_path";		/* string: full path */
static const char* const INPUTSERVER_ADDON_ENABLED	= "addon_enabled";	/* bool */
static const char* const INPUTSERVER_ADDON_LOADED	= "addon_loaded";	/* bool: running now */

/* Full path of the keymap, e.g. "/system/keymaps/American" */
static const char* const INPUTSERVER_KEYMAP_NAME = "keymap";

/* Extra fields the input server adds to the events it sends the appserver */
static const char* const INPUTSERVER_EVENT_RAW_DELTA	= "raw_delta";		/* M_MOUSE_MOVED: delta from the device, before speed/acceleration */
static const char* const INPUTSERVER_EVENT_SPEED		= "_mouse_speed";	/* M_MOUSE_MOVED: speed used */
static const char* const INPUTSERVER_EVENT_ACCEL		= "_mouse_acceleration";	/* M_MOUSE_MOVED: acceleration factor used */
static const char* const INPUTSERVER_EVENT_RAW_BUTTON	= "raw_button";	/* M_MOUSE_DOWN/UP: button before swap */
static const char* const INPUTSERVER_EVENT_TIMESTAMP	= "_timestamp";	/* all events: time the input server dispatched it */

}
#endif /* __INPUTSERVER_PROTOCOL_H__ */

