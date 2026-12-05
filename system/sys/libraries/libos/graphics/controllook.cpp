/*  libos - the highlevel API library for Pyro
 *  Copyright (C) 2026 The Pyro developers
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 *
 *  This library is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Library General Public License for more details.
 *
 *  You should have received a copy of the GNU Library General Public
 *  License along with this library; if not, write to the Free
 *  Software Foundation, Inc., 59 Temple Place - Suite 330, Boston,
 *  MA 02111-1307, USA
 */

#include <graphics/controllook.h>
#include <graphics/defaultcontrollook.h>
#include <util/locker.h>

using namespace graphics;

// The look in use (NULL until the first Get() or SetLook()), and the
// default look, created once and kept for the life of the application.
static ControlLook*	s_pcLook = NULL;
static ControlLook*	s_pcDefaultLook = NULL;
static os::Locker	s_cLookLock( "control_look_lock" );

ControlLook::ControlLook()
{
}

ControlLook::~ControlLook()
{
}

ControlLook* ControlLook::Get()
{
	os::AutoLocker cLock( &s_cLookLock );

	if( s_pcLook == NULL )
	{
		if( s_pcDefaultLook == NULL )
			s_pcDefaultLook = new DefaultControlLook();
		s_pcLook = s_pcDefaultLook;
	}
	return( s_pcLook );
}

void ControlLook::SetLook( ControlLook* pcLook )
{
	os::AutoLocker cLock( &s_cLookLock );

	s_pcLook = pcLook;	// NULL: Get() goes back to the default look
}
