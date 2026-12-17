/*
 *  Host stand-in for <atheos/msgport.h>: find_port(), which os::Supervisor
 *  uses for "ready = port:NAME".  test_supervisor.cpp defines it (a name
 *  the test has "made public").
 */
#ifndef __F_INIT_TESTS_STUB_ATHEOS_MSGPORT_H__
#define __F_INIT_TESTS_STUB_ATHEOS_MSGPORT_H__

#include <atheos/types.h>

port_id find_port( const char *pzName );

#endif
