/*
 *  Host stand-in for <atheos/types.h>: only the types init's logic
 *  (service_state.h), libserver's ServerCore and libsyllable's ServiceInfo
 *  use, so the unit tests build with the host's own
 *  headers.  The real ones (system/sys/include/syllable) would shadow the
 *  host's libc headers (pthread.h, types.h).
 */
#ifndef __F_INIT_TESTS_STUB_ATHEOS_TYPES_H__
#define __F_INIT_TESTS_STUB_ATHEOS_TYPES_H__

typedef long long bigtime_t;
typedef long long int64;
typedef int port_id;
typedef int thread_id;
typedef int proc_id;
typedef int int32;
typedef unsigned int uint32;
typedef int status_t;

#endif
