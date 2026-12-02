/*  libsyllable.so - the highlevel API library for Syllable
 *
 *  The system servers' debug switch (<servers/libserver/debug.h>): one word
 *  per process.  It lives here, not in libserver (a static library), so
 *  that a server and every add-on it loads, which all link libsyllable,
 *  see the same one.
 *
 *  This program is free software; you can redistribute it and/or
 *  modify it under the terms of version 2 of the GNU Library
 *  General Public License as published by the Free Software
 *  Foundation.
 */
#include <stdlib.h>
#include <atheos/sysinfo.h>
#include <servers/libserver/protocol.h>
#define __SERVER_DEBUG_NO_KDEBUG
#include <servers/libserver/debug.h>

/* -1: not decided yet */
static volatile int g_nServerDebug = -1;

/* The start value: SERVER_DEBUG (the service file's debug = true), or the
   service's name (INIT_SERVICE) in the kernel's debug= list */
static int decide()
{
	if( os::server_debug_value_on( getenv( SERVER_DEBUG_ENV ) ) )
		return 1;
	system_info *psInfo = (system_info *)malloc( sizeof( system_info ) );	/* large: off the stack */
	if( psInfo == NULL )
		return 0;
	int nOn = 0;
	if( get_system_info( psInfo ) == 0 )
	{
		psInfo->zKernelBootParams[sizeof( psInfo->zKernelBootParams ) - 1] = '\0';
		nOn = os::server_debug_arg_matches( psInfo->zKernelBootParams, getenv( INIT_SERVICE_ENV ) ) ? 1 : 0;
	}
	free( psInfo );
	return nOn;
}

volatile int *os::server_debug_word()
{
	if( g_nServerDebug < 0 )
	{
		int nOn = decide();
		/* Only if still undecided: a M_SERVER_SET_DEBUG may have set it meanwhile */
		__sync_bool_compare_and_swap( &g_nServerDebug, -1, nOn );
	}
	return &g_nServerDebug;
}
