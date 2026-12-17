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
	IS_SET_ADDON_ENABLED,		/* INPUTSERVER_ADDON_TYPE, _NAME, _ENABLED; reply: "error" (int32), INPUTSERVER_ADDON_LOADED */

	/* Global (system-wide) keyboard shortcuts, kept by the "shortcuts" filter
	   (filters/shortcuts).  The input server hands these to its filters
	   (InputServerFilter::HandleRequest()); every reply has "error" (int32):
	   0, or -ENOSYS when no loaded filter handles them (shortcuts is off).
	   The client side is os::GlobalShortcuts (<servers/inputserver/globalshortcuts.h>). */
	IS_REGISTER_SHORTCUT,		/* INPUTSERVER_SHORTCUT, _PORT, _CODE, optional _LABEL; error -EINVAL (bad
								   chord), -EBUSY (another live process has it), -ESRCH (no such port) */
	IS_UNREGISTER_SHORTCUT,		/* INPUTSERVER_SHORTCUT, _PORT; error -ENOENT, -EPERM (not the owner) */
	IS_UNREGISTER_SHORTCUTS,	/* INPUTSERVER_SHORTCUT_PORT: drop every shortcut of that port's process */
	IS_GET_SHORTCUTS			/* reply: arrays INPUTSERVER_SHORTCUT, _LABEL, _OWNER, _PORT, _CODE */
};

/* Fields of the IS_*_SHORTCUT* requests and replies */
static const char* const INPUTSERVER_SHORTCUT		= "shortcut";	/* string: the chord, e.g. "SUPER+T", "CTRL+ALT+F1" */
static const char* const INPUTSERVER_SHORTCUT_PORT	= "port";		/* int32: port the shortcut is sent to; its owner owns the shortcut */
static const char* const INPUTSERVER_SHORTCUT_CODE	= "code";		/* int32: code of the message sent */
static const char* const INPUTSERVER_SHORTCUT_LABEL	= "label";		/* string: what it does, for a preferences list */
static const char* const INPUTSERVER_SHORTCUT_OWNER	= "owner";		/* int64: the owning process (IS_GET_SHORTCUTS) */

/* The message sent to the owner when its shortcut is pressed has the code it
   registered and: INPUTSERVER_SHORTCUT (the chord, as the filter writes it),
   INPUTSERVER_SHORTCUT_LABEL, "_raw_key", "_qualifiers" (int32) and
   INPUTSERVER_EVENT_TIMESTAMP. */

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
static const char* const INPUTSERVER_EVENT_TRANSLATED	= "_translated";	/* M_KEY_DOWN/UP: bool, the keymap and qualifiers were applied
																		   ("_raw_key", "_qualifiers", "_string"...): done once, before the filters */

}
#endif /* __INPUTSERVER_PROTOCOL_H__ */

