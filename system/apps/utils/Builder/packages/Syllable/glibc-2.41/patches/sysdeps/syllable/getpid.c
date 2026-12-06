/* getpid.  Syllable (Pyro) version.
   This file is part of the GNU C Library.

   The GNU C Library is free software; you can redistribute it and/or
   modify it under the terms of the GNU Lesser General Public
   License as published by the Free Software Foundation; either
   version 2.1 of the License, or (at your option) any later version.  */

#include <unistd.h>
#include <sysdep.h>

/* The process id is the id of its main thread.  get_thread_id(NULL)
   answers for the calling thread, so it is right only in the main thread.
   Phase 1: good enough for a single thread; the htl port caches the main
   thread's id at startup and after fork.  */
pid_t
__getpid (void)
{
  return INTERNAL_SYSCALL (get_thread_id, 1, NULL);
}
libc_hidden_def (__getpid)
weak_alias (__getpid, getpid)
libc_hidden_weak (getpid)
