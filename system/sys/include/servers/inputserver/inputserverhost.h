/*
 *  The Syllable input server
 *	inputserverhost.h - the calls add-ons make into the input server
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
 */

#ifndef __INPUT_SERVER_HOST_H__
#define __INPUT_SERVER_HOST_H__

#include <atheos/types.h>

#include <util/message.h>

namespace os
{

class InputServerDevice;
class InputDeviceRef;

/* InputServerHost is what libinputserver's add-on base classes
 * (InputServerDevice, InputServerFilter, InputServerMethod) call to reach the
 * input server, so add-ons link against libinputserver rather than against
 * the server's own code. The input server implements it and registers itself
 * with SetHost() when it starts; GetHost() is NULL until then (and in any
 * program that is not the input server), and the add-on calls that need the
 * server return -ENOSYS. */
class InputServerHost
{
public:
	virtual ~InputServerHost() {}

	virtual status_t	EnqueueDeviceMessage( Message* pcMessage ) = 0;
	virtual status_t	EnqueueMethodMessage( Message* pcMessage ) = 0;

	virtual status_t	RegisterDevices( InputServerDevice* pcDevice ) = 0;
	virtual status_t	UnregisterDevices( InputServerDevice* pcDevice ) = 0;

	virtual status_t	StartMonitoringDevice( const char *zDevDir, InputDeviceRef *pcDevice = NULL ) = 0;
	virtual status_t	StopMonitoringDevice( const char *zDevDir, InputDeviceRef *pcDevice = NULL ) = 0;

	static InputServerHost*	GetHost( void );
	static void				SetHost( InputServerHost* pcHost );
};

}
#endif /* __INPUT_SERVER_HOST_H__ */
