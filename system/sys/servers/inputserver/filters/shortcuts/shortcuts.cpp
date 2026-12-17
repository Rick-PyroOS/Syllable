/*
 *  The Syllable input server
 *  shortcuts.cpp - global (system-wide) keyboard shortcuts
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 *
 *  Global shortcuts are the ones that work whatever window has the focus
 *  (Super+T opens a terminal, say).  An application's own shortcuts stay with
 *  the application.  A process registers a chord with IS_REGISTER_SHORTCUT,
 *  naming a port and a message code; when the chord is pressed this filter
 *  eats the key-down and its key-up (no window sees them) and sends that
 *  message to the port.  The port's owning process owns the shortcut: only it
 *  can unregister it, and nobody else can take the chord while it lives.
 *  When the owner exits its port goes away, and its shortcuts are dropped the
 *  next time the table is used (a key matches, or any request comes in).
 */

#include <posix/errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <wctype.h>

#include <syllable/types.h>
#include <syllable/kernel.h>
#include <atheos/msgport.h>
#include <atheos/time.h>

#include <gui/guidefines.h>
#include <util/message.h>
#include <util/messenger.h>
#include <util/string.h>

#include <servers/inputserver/protocol.h>

#include "shortcuts.h"

using namespace os;

/* Keys named in chords, by raw key code (the table in server/keyboard.cpp) */
static const struct { const char* pzName; int nRawKey; } g_asNamedKeys[] = {
	{ "ESC", 0x01 }, { "ESCAPE", 0x01 },
	{ "F1", 0x02 }, { "F2", 0x03 }, { "F3", 0x04 }, { "F4", 0x05 }, { "F5", 0x06 }, { "F6", 0x07 },
	{ "F7", 0x08 }, { "F8", 0x09 }, { "F9", 0x0a }, { "F10", 0x0b }, { "F11", 0x0c }, { "F12", 0x0d },
	{ "PRINTSCREEN", 0x0e }, { "SCROLLLOCK", 0x0f }, { "PAUSE", 0x10 },
	{ "BACKSPACE", 0x1e }, { "INSERT", 0x1f }, { "HOME", 0x20 }, { "PAGEUP", 0x21 },
	{ "TAB", 0x26 }, { "DELETE", 0x34 }, { "END", 0x35 }, { "PAGEDOWN", 0x36 },
	{ "ENTER", 0x47 }, { "SPACE", 0x5e }, { "UP", 0x57 }, { "LEFT", 0x61 }, { "DOWN", 0x62 },
	{ "RIGHT", 0x63 }, { "MENU", 0x68 }, { "KPENTER", 0x5b },
};

/* Qualifier words, in the order ParseChord() writes them back */
static const struct { const char* pzName; uint32 nQual; } g_asQualifiers[] = {
	{ "CTRL", QUAL_CTRL }, { "LCTRL", QUAL_LCTRL }, { "RCTRL", QUAL_RCTRL },
	{ "ALT", QUAL_ALT }, { "LALT", QUAL_LALT }, { "RALT", QUAL_RALT },
	{ "SHIFT", QUAL_SHIFT }, { "LSHIFT", QUAL_LSHIFT }, { "RSHIFT", QUAL_RSHIFT },
	{ "SUPER", QUAL_SUPER }, { "LSUPER", QUAL_LSUPER }, { "RSUPER", QUAL_RSUPER },
	{ "WIN", QUAL_SUPER }, { "LWIN", QUAL_LSUPER }, { "RWIN", QUAL_RSUPER },
};

/* The qualifier groups: within one, "either side" is both bits */
static const uint32 g_anQualGroups[] = { QUAL_CTRL, QUAL_ALT, QUAL_SHIFT, QUAL_SUPER };

#define ARRAY_SIZE( a ) ( sizeof( a ) / sizeof( ( a )[0] ) )

/* First character of a UTF-8 string as Unicode; 0 if empty or not one char */
static uint32 DecodeSingleUtf8( const char* pz )
{
	const unsigned char* p = (const unsigned char*)pz;
	uint32 nChar;
	int nMore;

	if( p[0] == 0 )
		return 0;
	if( p[0] < 0x80 ) { nChar = p[0]; nMore = 0; }
	else if( ( p[0] & 0xe0 ) == 0xc0 ) { nChar = p[0] & 0x1f; nMore = 1; }
	else if( ( p[0] & 0xf0 ) == 0xe0 ) { nChar = p[0] & 0x0f; nMore = 2; }
	else if( ( p[0] & 0xf8 ) == 0xf0 ) { nChar = p[0] & 0x07; nMore = 3; }
	else return 0;

	for( int i = 1; i <= nMore; i++ ) {
		if( ( p[i] & 0xc0 ) != 0x80 )
			return 0;
		nChar = ( nChar << 6 ) | ( p[i] & 0x3f );
	}
	return p[nMore + 1] == 0 ? nChar : 0;
}

static String EncodeUtf8( uint32 nChar )
{
	char z[5];
	if( nChar < 0x80 ) { z[0] = nChar; z[1] = 0; }
	else if( nChar < 0x800 ) { z[0] = 0xc0 | ( nChar >> 6 ); z[1] = 0x80 | ( nChar & 0x3f ); z[2] = 0; }
	else if( nChar < 0x10000 ) { z[0] = 0xe0 | ( nChar >> 12 ); z[1] = 0x80 | ( ( nChar >> 6 ) & 0x3f );
		z[2] = 0x80 | ( nChar & 0x3f ); z[3] = 0; }
	else { z[0] = 0xf0 | ( nChar >> 18 ); z[1] = 0x80 | ( ( nChar >> 12 ) & 0x3f );
		z[2] = 0x80 | ( ( nChar >> 6 ) & 0x3f ); z[3] = 0x80 | ( nChar & 0x3f ); z[4] = 0; }
	return String( z );
}

/* Do the event's qualifiers match the chord's?  Per group: none in the chord
 * means none pressed; one side means that side pressed; both means either. */
static bool QualifiersMatch( uint32 nChord, uint32 nEvent )
{
	for( uint i = 0; i < ARRAY_SIZE( g_anQualGroups ); i++ ) {
		uint32 nGroup = g_anQualGroups[i];
		uint32 nWant = nChord & nGroup;
		uint32 nHave = nEvent & nGroup;
		if( nWant == 0 ? nHave != 0 : ( nHave & nWant ) == 0 )
			return false;
	}
	return true;
}

bool ShortcutsFilter::ParseChord( const String& cText, ShortcutChord* psChord, String* pcCanonical )
{
	std::vector<String> cParts;
	String cPart;
	const char* pz = cText.c_str();
	size_t nLen = strlen( pz );

	/* Split at '+'; a '+' at the end (or "++") is the key itself */
	for( size_t i = 0; i < nLen; i++ ) {
		if( pz[i] == '+' && cPart != "" ) {
			cParts.push_back( cPart );
			cPart = "";
		} else if( pz[i] != ' ' || cPart != "" )
			cPart += pz[i];
	}
	if( cPart == "" )
		return false;
	cParts.push_back( cPart );

	ShortcutChord sChord;
	sChord.nQualifiers = 0;
	sChord.nRawKey = -1;
	sChord.nChar = 0;

	for( uint i = 0; i + 1 < cParts.size(); i++ ) {
		bool bFound = false;
		for( uint j = 0; j < ARRAY_SIZE( g_asQualifiers ); j++ ) {
			if( strcasecmp( cParts[i].c_str(), g_asQualifiers[j].pzName ) == 0 ) {
				sChord.nQualifiers |= g_asQualifiers[j].nQual;
				bFound = true;
				break;
			}
		}
		if( !bFound )
			return false;
	}

	/* The key: a name, a raw code ("RAW:0x2b") or one character */
	const char* pzKey = cParts.back().c_str();
	for( uint j = 0; j < ARRAY_SIZE( g_asNamedKeys ) && sChord.nRawKey < 0; j++ )
		if( strcasecmp( pzKey, g_asNamedKeys[j].pzName ) == 0 )
			sChord.nRawKey = g_asNamedKeys[j].nRawKey;
	if( sChord.nRawKey < 0 && strncasecmp( pzKey, "RAW:", 4 ) == 0 ) {
		char* pzEnd = NULL;
		long nRaw = strtol( pzKey + 4, &pzEnd, 0 );
		if( pzEnd == pzKey + 4 || *pzEnd != 0 || nRaw <= 0 || nRaw > 0x7f )
			return false;
		sChord.nRawKey = nRaw;
	}
	if( sChord.nRawKey < 0 ) {
		sChord.nChar = towupper( DecodeSingleUtf8( pzKey ) );
		if( sChord.nChar == 0 )
			return false;
		/* A character with no qualifier but Shift would take typing away */
		if( ( sChord.nQualifiers & ~QUAL_SHIFT ) == 0 )
			return false;
	}

	if( pcCanonical != NULL ) {
		String cOut;
		for( uint g = 0; g < ARRAY_SIZE( g_anQualGroups ); g++ ) {
			uint32 nBits = sChord.nQualifiers & g_anQualGroups[g];
			if( nBits == 0 )
				continue;
			/* The first word of the group with exactly these bits */
			for( uint j = 0; j < ARRAY_SIZE( g_asQualifiers ); j++ ) {
				if( g_asQualifiers[j].nQual == nBits ) {
					cOut += String( g_asQualifiers[j].pzName ) + "+";
					break;
				}
			}
		}
		if( sChord.nRawKey >= 0 ) {
			String cName;
			for( uint j = 0; j < ARRAY_SIZE( g_asNamedKeys ); j++ ) {
				if( g_asNamedKeys[j].nRawKey == sChord.nRawKey ) {
					cName = g_asNamedKeys[j].pzName;
					break;
				}
			}
			if( cName == "" )
				cName.Format( "RAW:0x%02x", sChord.nRawKey );
			cOut += cName;
		} else
			cOut += EncodeUtf8( sChord.nChar );
		*pcCanonical = cOut;
	}

	*psChord = sChord;
	return true;
}

ShortcutsFilter::ShortcutsFilter( void )
{
	memset( m_abSwallowed, 0, sizeof( m_abSwallowed ) );
}

ShortcutsFilter::~ShortcutsFilter()
{
}

status_t ShortcutsFilter::InitCheck( void )
{
	return EOK;
}

/* Is the process that registered it still there?  Its port is deleted when
   it exits; a port id used again by another process has another owner. */
bool ShortcutsFilter::IsOwnerAlive( const ShortcutEntry& sEntry ) const
{
	port_info sInfo;
	return get_port_info( sEntry.hPort, &sInfo ) >= 0 && sInfo.pi_owner == sEntry.hOwner;
}

void ShortcutsFilter::DropDeadOwners( void )
{
	for( uint i = 0; i < m_cEntries.size(); ) {
		if( IsOwnerAlive( m_cEntries[i] ) )
			i++;
		else
			m_cEntries.erase( m_cEntries.begin() + i );
	}
}

/* Send the shortcut's message.  Never waits: this is the pipeline thread, and
   send_msg() blocks while a port is full, so a full port loses the message. */
void ShortcutsFilter::Deliver( const ShortcutEntry& sEntry, int32 nRawKey, int32 nQual )
{
	port_info sInfo;
	if( get_port_info( sEntry.hPort, &sInfo ) < 0 || sInfo.pi_cur_count >= sInfo.pi_max_count ) {
		dbprintf( "inputserver shortcuts: %s: port %d is full, not sent\n", sEntry.cChord.c_str(), sEntry.hPort );
		return;
	}

	Message cMsg( sEntry.nCode );
	cMsg.AddString( INPUTSERVER_SHORTCUT, sEntry.cChord );
	cMsg.AddString( INPUTSERVER_SHORTCUT_LABEL, sEntry.cLabel );
	cMsg.AddInt32( "_raw_key", nRawKey );
	cMsg.AddInt32( "_qualifiers", nQual );
	cMsg.AddInt64( INPUTSERVER_EVENT_TIMESTAMP, get_system_time() );
	Messenger( sEntry.hPort ).SendMessage( &cMsg );
}

MessageFilterResult ShortcutsFilter::Filter( Message* pcMessage, MessageList& tOutList )
{
	int nCode = pcMessage->GetCode();
	if( nCode != M_KEY_DOWN && nCode != M_KEY_UP )
		return MF_DISPATCH_MESSAGE;

	int32 nRaw = 0;
	int32 nQual = 0;
	if( pcMessage->FindInt32( "_raw_key", &nRaw ) != EOK )
		return MF_DISPATCH_MESSAGE;		// not translated: nothing to match on
	pcMessage->FindInt32( "_qualifiers", &nQual );

	int nKey = nRaw & 0x7f;
	bool bDown = nCode == M_KEY_DOWN && ( nRaw & 0x80 ) == 0;

	if( !bDown ) {
		/* The key-up of a key-down we ate: no window saw it go down */
		if( m_abSwallowed[nKey] ) {
			m_abSwallowed[nKey] = false;
			return MF_DISCARD_MESSAGE;
		}
		return MF_DISPATCH_MESSAGE;
	}

	/* Repeats come from the input server's repeat thread, which doesn't go
	   through the filters; and the input server stops a key's repeat when
	   its key-down is eaten.  This is only in case one gets here. */
	if( nQual & QUAL_REPEAT )
		return m_abSwallowed[nKey] ? MF_DISCARD_MESSAGE : MF_DISPATCH_MESSAGE;

	if( m_cEntries.empty() )
		return MF_DISPATCH_MESSAGE;

	/* The key's character without qualifiers ("t" for T), from the keymap */
	uint32 nChar = 0;
	const char* pzRaw = NULL;
	if( pcMessage->FindString( "_raw_string", &pzRaw ) == EOK && pzRaw != NULL )
		nChar = towupper( DecodeSingleUtf8( pzRaw ) );

	for( uint i = 0; i < m_cEntries.size(); ) {
		const ShortcutEntry& sEntry = m_cEntries[i];
		bool bKey = sEntry.sChord.nRawKey >= 0 ? sEntry.sChord.nRawKey == nKey
											   : ( nChar != 0 && sEntry.sChord.nChar == nChar );
		if( !bKey || !QualifiersMatch( sEntry.sChord.nQualifiers, nQual ) ) {
			i++;
			continue;
		}
		if( !IsOwnerAlive( sEntry ) ) {
			/* Its owner exited: forget it, and let the key through */
			m_cEntries.erase( m_cEntries.begin() + i );
			continue;
		}
		Deliver( sEntry, nRaw, nQual );
		m_abSwallowed[nKey] = true;
		return MF_DISCARD_MESSAGE;
	}
	return MF_DISPATCH_MESSAGE;
}

status_t ShortcutsFilter::HandleRequest( Message* pcRequest, Message* pcReply )
{
	switch( pcRequest->GetCode() ) {
		case IS_REGISTER_SHORTCUT:		return Register( pcRequest, pcReply );
		case IS_UNREGISTER_SHORTCUT:	return Unregister( pcRequest, pcReply );
		case IS_UNREGISTER_SHORTCUTS:	return UnregisterAll( pcRequest, pcReply );
		case IS_GET_SHORTCUTS:			return List( pcReply );
		default:						return -ENOSYS;
	}
}

/* The owner is whoever owns the port the shortcut is sent to.
 * TODO: the kernel doesn't tell a receiver who sent a message, so a process
 * could name another's port; a real version wants the sender's identity. */
static status_t PortOwner( Message* pcRequest, port_id* phPort, proc_id* phOwner )
{
	int32 nPort = -1;
	port_info sInfo;
	if( pcRequest->FindInt32( INPUTSERVER_SHORTCUT_PORT, &nPort ) != EOK )
		return -EINVAL;
	if( get_port_info( nPort, &sInfo ) < 0 )
		return -ESRCH;
	*phPort = nPort;
	*phOwner = sInfo.pi_owner;
	return EOK;
}

status_t ShortcutsFilter::Register( Message* pcRequest, Message* pcReply )
{
	String cText;
	ShortcutEntry sNew;

	if( pcRequest->FindString( INPUTSERVER_SHORTCUT, &cText ) != EOK ||
		!ParseChord( cText, &sNew.sChord, &sNew.cChord ) )
		return -EINVAL;
	status_t nError = PortOwner( pcRequest, &sNew.hPort, &sNew.hOwner );
	if( nError < 0 )
		return nError;
	if( pcRequest->FindInt32( INPUTSERVER_SHORTCUT_CODE, &sNew.nCode ) != EOK )
		return -EINVAL;
	pcRequest->FindString( INPUTSERVER_SHORTCUT_LABEL, &sNew.cLabel );

	DropDeadOwners();
	pcReply->AddString( INPUTSERVER_SHORTCUT, sNew.cChord );

	for( uint i = 0; i < m_cEntries.size(); i++ ) {
		if( !( m_cEntries[i].sChord == sNew.sChord ) )
			continue;
		if( m_cEntries[i].hOwner != sNew.hOwner ) {
			pcReply->AddInt64( INPUTSERVER_SHORTCUT_OWNER, m_cEntries[i].hOwner );
			return -EBUSY;
		}
		m_cEntries[i] = sNew;		// the owner registering it again: new port, code or label
		return EOK;
	}
	/* TODO: overlapping chords ("SUPER+T" and "LSUPER+T") are both kept; the
	   first registered wins when both match. */
	m_cEntries.push_back( sNew );
	return EOK;
}

status_t ShortcutsFilter::Unregister( Message* pcRequest, Message* pcReply )
{
	String cText;
	ShortcutChord sChord;
	port_id hPort;
	proc_id hOwner;

	if( pcRequest->FindString( INPUTSERVER_SHORTCUT, &cText ) != EOK || !ParseChord( cText, &sChord, NULL ) )
		return -EINVAL;
	status_t nError = PortOwner( pcRequest, &hPort, &hOwner );
	if( nError < 0 )
		return nError;

	DropDeadOwners();
	for( uint i = 0; i < m_cEntries.size(); i++ ) {
		if( !( m_cEntries[i].sChord == sChord ) )
			continue;
		if( m_cEntries[i].hOwner != hOwner )
			return -EPERM;
		m_cEntries.erase( m_cEntries.begin() + i );
		return EOK;
	}
	return -ENOENT;
}

status_t ShortcutsFilter::UnregisterAll( Message* pcRequest, Message* pcReply )
{
	port_id hPort;
	proc_id hOwner;
	status_t nError = PortOwner( pcRequest, &hPort, &hOwner );
	if( nError < 0 )
		return nError;

	int32 nRemoved = 0;
	for( uint i = 0; i < m_cEntries.size(); ) {
		if( m_cEntries[i].hOwner == hOwner ) {
			m_cEntries.erase( m_cEntries.begin() + i );
			nRemoved++;
		} else
			i++;
	}
	DropDeadOwners();
	pcReply->AddInt32( "count", nRemoved );
	return EOK;
}

status_t ShortcutsFilter::List( Message* pcReply )
{
	DropDeadOwners();
	for( uint i = 0; i < m_cEntries.size(); i++ ) {
		const ShortcutEntry& sEntry = m_cEntries[i];
		pcReply->AddString( INPUTSERVER_SHORTCUT, sEntry.cChord );
		pcReply->AddString( INPUTSERVER_SHORTCUT_LABEL, sEntry.cLabel );
		pcReply->AddInt64( INPUTSERVER_SHORTCUT_OWNER, sEntry.hOwner );
		pcReply->AddInt32( INPUTSERVER_SHORTCUT_PORT, sEntry.hPort );
		pcReply->AddInt32( INPUTSERVER_SHORTCUT_CODE, sEntry.nCode );
	}
	return EOK;
}

extern "C" InputServerFilter* init_isf_addon()
{
	try {
		return new ShortcutsFilter();
	} catch( std::exception& cExc ) {
		return NULL;
	}
}
