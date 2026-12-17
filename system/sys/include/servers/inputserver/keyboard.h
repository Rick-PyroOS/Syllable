/*
 *  The input server - 2009 - Dee Sharpe <demetrioussharpe@netscape.net>
 *
 *  The AtheOS application server
 *  Copyright (C) 1999  Kurt Skauen
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */
 
#ifndef __INPUTSERVER_KEYBOARD_H_
#define __INPUTSERVER_KEYBOARD_H_
 
#include <stdio.h>
 
#include <servers/inputserver/keymap.h>
#include <util/appserverconfig.h>
#include <util/locker.h>
#include <util/string.h>

extern keymap g_sDefaultKeyMap;
extern keymap* g_psKeymap;
extern os::Gate g_cKeymapGate;
 
namespace os
{
 
keymap* load_keymap( FILE* hFile );
 
uint32	GetQualifiers();
int		convert_key_code( char* pzDst, int nRawKey, uint32 nQual, int *nDeadKeyState );
bool	SetKeymap( String& cKeymapPath );

/* Key translation and repeat (keyboard.cpp) */
class Message;
void		SetKeyRepeatTiming( bigtime_t nDelay, bigtime_t nRepeat );	/* ms, like InputServerSettings */
/* Lock state (KLOCK_*) at startup, from the keymap's InitialLocks */
void		SetInitialLocks( uint32 nLocks );
void		TranslateKeyEvent( Message* pcEvent );
Message*	PollKeyRepeat( void );
/* Stop repeating nKeyCode (a raw key, bit 7 clear) if it is the key being
   repeated: a filter swallowed its key-down */
void		CancelKeyRepeat( int nKeyCode );
 
} // namespace os
 
#endif	// __INPUTSERVER_KEYBOARD_H_
 
 
 
