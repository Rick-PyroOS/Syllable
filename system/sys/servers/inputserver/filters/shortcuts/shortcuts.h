/*
 *  The Syllable input server
 *  shortcuts.h - global (system-wide) keyboard shortcuts
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#ifndef _SHORTCUTS_FILTER_H
#define _SHORTCUTS_FILTER_H

#include <vector>

#include <syllable/types.h>
#include <util/string.h>

#include <servers/inputserver/inputserverfilter.h>
#include <servers/inputserver/protocol.h>

/* A key chord: qualifiers plus one key, given either as the character the key
 * makes without qualifiers (layout independent: "T" is wherever the keymap
 * puts T) or as a raw key code (F1, PrintScreen, keys with no character). */
struct ShortcutChord
{
	uint32	nQualifiers;	/* QUAL_*: QUAL_CTRL means either Ctrl, QUAL_LCTRL the left one */
	int		nRawKey;		/* raw key code (0x01-0x7f), or -1 when nChar is the key */
	uint32	nChar;			/* upper-case Unicode of the key's character, when nRawKey is -1 */

	bool operator==( const ShortcutChord& c ) const
	{
		return nQualifiers == c.nQualifiers && nRawKey == c.nRawKey && nChar == c.nChar;
	}
};

/* One registered shortcut */
struct ShortcutEntry
{
	ShortcutChord	sChord;
	os::String		cChord;		/* the chord as ShortcutsFilter writes it, e.g. "CTRL+ALT+T" */
	os::String		cLabel;		/* what it does, for a preferences list */
	port_id			hPort;		/* where the message goes */
	proc_id			hOwner;		/* the port's owner when it was registered: owns the shortcut */
	int32			nCode;		/* code of the message sent */
};

/* The "shortcuts" filter: holds the table of global shortcuts.  A key-down
 * that matches one (qualifiers matched exactly, by side only when the side was
 * given) is swallowed, with its key-up, and a message goes to the owner's port.
 * Shortcuts are registered with the IS_*_SHORTCUT* requests (protocol.h; the
 * client is os::GlobalShortcuts in <servers/inputserver/globalshortcuts.h>).
 * Filter() and HandleRequest() never run at once: the input server holds its
 * event queue lock around both. */
class ShortcutsFilter : public os::InputServerFilter
{
public:
	ShortcutsFilter( void );
	~ShortcutsFilter();

	os::MessageFilterResult	Filter( os::Message* pcMessage, os::MessageList& tOutList );
	status_t				HandleRequest( os::Message* pcRequest, os::Message* pcReply );
	status_t				InitCheck( void );

	/* "SUPER+T" -> chord; also writes it back in a set form ("super+t" ->
	   "SUPER+T").  Returns false when it isn't a chord. */
	static bool				ParseChord( const os::String& cText, ShortcutChord* psChord, os::String* pcCanonical );

private:
	status_t				Register( os::Message* pcRequest, os::Message* pcReply );
	status_t				Unregister( os::Message* pcRequest, os::Message* pcReply );
	status_t				UnregisterAll( os::Message* pcRequest, os::Message* pcReply );
	status_t				List( os::Message* pcReply );

	bool					IsOwnerAlive( const ShortcutEntry& sEntry ) const;
	void					DropDeadOwners( void );
	void					Deliver( const ShortcutEntry& sEntry, int32 nRawKey, int32 nQual );

	std::vector<ShortcutEntry>	m_cEntries;
	bool						m_abSwallowed[128];	/* raw keys whose key-down we ate: eat the key-up too */
};

#endif	// _SHORTCUTS_FILTER_H
