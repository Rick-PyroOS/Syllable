/*
 *  The input server
 *
 *  Small header-only client for talking to the input server: read and
 *  change the keyboard and mouse settings. Used by the preferences apps and
 *  by libsyllable's os::Application keyboard calls.
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#ifndef __F_INPUTSERVER_INPUTSERVERCLIENT_H__
#define __F_INPUTSERVER_INPUTSERVERCLIENT_H__

#include <atheos/msgport.h>
#include <util/message.h>
#include <util/messenger.h>
#include <util/string.h>
#include <servers/inputserver/protocol.h>
#include <servers/inputserver/inputsettings.h>

namespace os
{
#if 0
}	// Fool Emacs auto-indent
#endif

/* Port of the running input server, or < 0 if it is not running */
inline port_id get_input_server_port()
{
	return find_port( INPUTSERVER_PORT_NAME );
}

/* Read the current settings (and keymap path, if pcKeymap != NULL) */
inline status_t get_input_server_settings( InputServerSettings& cSettings, String* pcKeymap = NULL )
{
	port_id hPort = get_input_server_port();
	if( hPort < 0 )
		return hPort;

	Message cReq( IS_GET_SETTINGS );
	Message cReply;
	status_t nError = Messenger( hPort ).SendMessage( &cReq, &cReply );
	if( nError < 0 )
		return nError;

	nError = cReply.FindObject( INPUTSERVER_SETTINGS_NAME, cSettings );
	if( nError < 0 )
		return nError;

	if( pcKeymap != NULL )
		cReply.FindString( INPUTSERVER_KEYMAP_NAME, pcKeymap );

	return 0;
}

/* Replace the settings. The input server saves them and passes them on to the appserver. */
inline status_t set_input_server_settings( const InputServerSettings& cSettings )
{
	port_id hPort = get_input_server_port();
	if( hPort < 0 )
		return hPort;

	Message cReq( IS_SET_SETTINGS );
	cReq.AddObject( INPUTSERVER_SETTINGS_NAME, cSettings );
	return Messenger( hPort ).SendMessage( &cReq );
}

/* Change the keymap (full path, e.g. "/system/keymaps/American") */
inline status_t set_input_server_keymap( const String& cKeymapPath )
{
	port_id hPort = get_input_server_port();
	if( hPort < 0 )
		return hPort;

	Message cReq( IS_SET_SETTINGS );
	cReq.AddString( INPUTSERVER_KEYMAP_NAME, cKeymapPath );
	return Messenger( hPort ).SendMessage( &cReq );
}

}

#endif /* __F_INPUTSERVER_INPUTSERVERCLIENT_H__ */
