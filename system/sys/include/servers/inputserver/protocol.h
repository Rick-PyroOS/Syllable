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
	IS_SET_SETTINGS				/* optional INPUTSERVER_SETTINGS_NAME object and/or INPUTSERVER_KEYMAP_NAME */
};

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

