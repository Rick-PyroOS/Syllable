
/*
 *  The AtheOS application server
 *  Copyright (C) 1999 - 2000  Kurt Skauen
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

/*
 *  The qualifier keys' state, as the input server reports it with each key
 *  event (InputNode::EventLoop()).  The input server does the keymap, dead
 *  keys and key repeat; the appserver used to as well, for its own keyboard
 *  driver, which is gone.
 */

#include <atheos/types.h>
#include <gui/guidefines.h>

#include "keyboard.h"

static uint32 g_nQual = 0;

void SetQualifierState( uint32 nQual )
{
	g_nQual = nQual & ~( os::QUAL_REPEAT | os::QUAL_DEADKEY );
}

uint32 GetQualifiers()
{
	return ( g_nQual );
}
