/* Forced into every GLib source file (-include, cmake/ports/30-cairo.cmake):
 * what the toolchain's headers, made from an older tree, don't declare yet.
 *
 * - pthread_cond_timedwait_relative_np(): libpthread has it
 *   (system/libs/libpthread/cond.c), and system/sys/include/syllable/
 *   pthread.h declares it, but the toolchain's copy of pthread.h predates it.
 *   GLib's GCond needs it or pthread_condattr_setclock().
 * - O_CLOEXEC: glibc 2.7 hasn't it.  0, so those descriptors stay open
 *   across exec().
 * - IPV6_TCLASS: glibc 2.7's <netinet/in.h> hasn't it (Linux's value; the
 *   network stack has no IPv6, so setting it fails). */

#ifndef GLIB_SYLLABLE_H
#define GLIB_SYLLABLE_H

#include <pthread.h>
#include <time.h>

int pthread_cond_timedwait_relative_np(pthread_cond_t *, pthread_mutex_t *, const struct timespec *);

#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif

#ifndef IPV6_TCLASS
#define IPV6_TCLASS 67
#endif

#endif
