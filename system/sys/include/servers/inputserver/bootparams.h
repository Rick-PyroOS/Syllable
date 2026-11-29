/*
 *  The input server
 *
 *  Kernel boot parameter shared by the appserver and the input server.
 *
 *  appserver_input_drivers=true  : the appserver loads its own input drivers
 *                                  (/system/drivers/appserver/input) and the
 *                                  input server does not run.
 *  anything else / not given     : keyboard and mouse come from the input server.
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */

#ifndef __F_INPUTSERVER_BOOTPARAMS_H__
#define __F_INPUTSERVER_BOOTPARAMS_H__

#include <string.h>
#include <strings.h>
#include <atheos/sysinfo.h>

static const char* const APPSERVER_INPUT_DRIVERS_ARG = "appserver_input_drivers";

/* True if the kernel was booted with appserver_input_drivers=true */
inline bool appserver_input_drivers_enabled()
{
	static system_info sSysInfo;	/* large; keep it off the stack */

	if( get_system_info( &sSysInfo ) != 0 )
		return false;

	const size_t nNameLen = strlen( APPSERVER_INPUT_DRIVERS_ARG );
	char zParams[sizeof( sSysInfo.zKernelBootParams )];

	strncpy( zParams, sSysInfo.zKernelBootParams, sizeof( zParams ) - 1 );
	zParams[sizeof( zParams ) - 1] = '\0';

	/* Boot parameters are space separated "name=value" pairs, as the kernel's get_bool_arg() reads them */
	char *pzSave = NULL;
	for( char *pzArg = strtok_r( zParams, " ", &pzSave ); pzArg != NULL; pzArg = strtok_r( NULL, " ", &pzSave ) )
	{
		if( strncmp( pzArg, APPSERVER_INPUT_DRIVERS_ARG, nNameLen ) == 0 && pzArg[nNameLen] == '=' )
			return ( strcasecmp( pzArg + nNameLen + 1, "true" ) == 0 );
	}
	return false;
}

#endif /* __F_INPUTSERVER_BOOTPARAMS_H__ */
