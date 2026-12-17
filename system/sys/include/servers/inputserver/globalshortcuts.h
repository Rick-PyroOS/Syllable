/*
 *  The input server
 *
 *  os::GlobalShortcuts: register and unregister global (system-wide)
 *  keyboard shortcuts with the input server's "shortcuts" filter.  Header
 *  only, like inputserverclient.h.
 *
 *  A global shortcut works whatever window has the focus.  When its chord is
 *  pressed, no window gets the keys; the message code you registered is sent
 *  to your looper (your os::Application, say), with the fields described in
 *  <servers/inputserver/protocol.h> (INPUTSERVER_SHORTCUT, ..._LABEL, ...).
 *
 *    enum { MSG_OPEN_TERMINAL = 1000 };
 *    os::GlobalShortcuts::Register( "SUPER+T", this, MSG_OPEN_TERMINAL, "Open a terminal" );
 *    ...
 *    void MyApp::HandleMessage( os::Message* pcMsg )
 *    {
 *        if( pcMsg->GetCode() == MSG_OPEN_TERMINAL ) ...
 *
 *  Chords: qualifiers and one key joined by '+', any case: CTRL, ALT,
 *  SHIFT, SUPER (or WIN) mean either side; LCTRL, RALT, LSUPER... one side.
 *  The key is a character ("T", as on the key without Shift, whatever the
 *  keymap), a name (F1-F12, ESC, TAB, SPACE, ENTER, BACKSPACE, DELETE,
 *  INSERT, HOME, END, PAGEUP, PAGEDOWN, UP, DOWN, LEFT, RIGHT, PRINTSCREEN,
 *  SCROLLLOCK, PAUSE, MENU, KPENTER) or a raw key code ("RAW:0x2b").  A
 *  character needs a qualifier other than Shift.  The qualifiers must match
 *  exactly: "SUPER+T" doesn't fire for Super+Shift+T.
 *
 *  The shortcut belongs to the process that owns the target looper's port.
 *  Only that process can unregister it, and another process can't register
 *  the same chord while it runs (-EBUSY).  When it exits, its shortcuts go.
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#ifndef __F_INPUTSERVER_GLOBALSHORTCUTS_H__
#define __F_INPUTSERVER_GLOBALSHORTCUTS_H__

#include <vector>

#include <posix/errno.h>
#include <atheos/msgport.h>
#include <util/looper.h>
#include <util/message.h>
#include <util/messenger.h>
#include <util/string.h>
#include <servers/inputserver/protocol.h>

namespace os
{
#if 0
}	// Fool Emacs auto-indent
#endif

/* One shortcut, as GlobalShortcuts::List() returns it */
struct GlobalShortcutInfo
{
	String	cChord;		/* as the input server writes it, e.g. "CTRL+ALT+T" */
	String	cLabel;		/* what it does */
	proc_id	hOwner;		/* the process it belongs to */
	port_id	hPort;		/* where its message goes */
	int32	nCode;		/* the message's code */
};

class GlobalShortcuts
{
public:
	/* Send nCode to hPort when cChord is pressed.  0, or: -EINVAL (not a
	   chord), -EBUSY (another process has it), -ESRCH (no such port),
	   -ENOSYS (the shortcuts filter isn't enabled), or < 0 when there is no
	   input server.  Registering a chord you already have changes its target,
	   code and label.  With pcChord, the chord as the input server writes it. */
	static status_t Register( const String& cChord, port_id hPort, int32 nCode,
							  const String& cLabel = "", String* pcChord = NULL )
	{
		Message cReq( IS_REGISTER_SHORTCUT );
		Message cReply;
		cReq.AddString( INPUTSERVER_SHORTCUT, cChord );
		cReq.AddInt32( INPUTSERVER_SHORTCUT_PORT, hPort );
		cReq.AddInt32( INPUTSERVER_SHORTCUT_CODE, nCode );
		cReq.AddString( INPUTSERVER_SHORTCUT_LABEL, cLabel );
		status_t nError = _Send( &cReq, &cReply );
		if( pcChord != NULL )
			cReply.FindString( INPUTSERVER_SHORTCUT, pcChord );
		return nError;
	}

	/* The same, to a looper (an os::Application or os::Window) */
	static status_t Register( const String& cChord, const Looper* pcTarget, int32 nCode,
							  const String& cLabel = "", String* pcChord = NULL )
	{
		return Register( cChord, pcTarget->GetMsgPort(), nCode, cLabel, pcChord );
	}

	/* Give the chord up.  hPort: any port of the owning process (the one it
	   was registered with will do).  -ENOENT: not registered; -EPERM: it
	   belongs to another process. */
	static status_t Unregister( const String& cChord, port_id hPort )
	{
		Message cReq( IS_UNREGISTER_SHORTCUT );
		Message cReply;
		cReq.AddString( INPUTSERVER_SHORTCUT, cChord );
		cReq.AddInt32( INPUTSERVER_SHORTCUT_PORT, hPort );
		return _Send( &cReq, &cReply );
	}

	static status_t Unregister( const String& cChord, const Looper* pcTarget )
	{
		return Unregister( cChord, pcTarget->GetMsgPort() );
	}

	/* Give up every shortcut of the process that owns hPort.  Not needed at
	   exit: the input server drops them when the process is gone. */
	static status_t UnregisterAll( port_id hPort )
	{
		Message cReq( IS_UNREGISTER_SHORTCUTS );
		Message cReply;
		cReq.AddInt32( INPUTSERVER_SHORTCUT_PORT, hPort );
		return _Send( &cReq, &cReply );
	}

	/* Every global shortcut, of every process */
	static status_t List( std::vector<GlobalShortcutInfo>* pcList )
	{
		Message cReq( IS_GET_SHORTCUTS );
		Message cReply;
		status_t nError = _Send( &cReq, &cReply );
		if( nError < 0 )
			return nError;

		pcList->clear();
		GlobalShortcutInfo sInfo;
		for( int i = 0; cReply.FindString( INPUTSERVER_SHORTCUT, &sInfo.cChord, i ) == 0; i++ ) {
			int64 nOwner = -1;
			sInfo.cLabel = "";
			cReply.FindString( INPUTSERVER_SHORTCUT_LABEL, &sInfo.cLabel, i );
			cReply.FindInt64( INPUTSERVER_SHORTCUT_OWNER, &nOwner, i );
			cReply.FindInt32( INPUTSERVER_SHORTCUT_PORT, &sInfo.hPort, i );
			cReply.FindInt32( INPUTSERVER_SHORTCUT_CODE, &sInfo.nCode, i );
			sInfo.hOwner = nOwner;
			pcList->push_back( sInfo );
		}
		return 0;
	}

private:
	static status_t _Send( Message* pcReq, Message* pcReply )
	{
		port_id hPort = find_port( INPUTSERVER_PORT_NAME );
		if( hPort < 0 )
			return hPort;
		status_t nError = Messenger( hPort ).SendMessage( pcReq, pcReply );
		if( nError < 0 )
			return nError;
		int32 nResult = -EIO;
		pcReply->FindInt32( "error", &nResult );
		return nResult;
	}
};

}

#endif /* __F_INPUTSERVER_GLOBALSHORTCUTS_H__ */
