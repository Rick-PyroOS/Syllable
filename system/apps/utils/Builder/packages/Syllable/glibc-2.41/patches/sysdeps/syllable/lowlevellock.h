/* Low-level lock implementation.  Syllable (Pyro) version, from the Mach
   gsync-based one (mach/lowlevellock.h).
   Copyright (C) 1994-2025 Free Software Foundation, Inc.
   This file is part of the GNU C Library.

   The GNU C Library is free software; you can redistribute it and/or
   modify it under the terms of the GNU Lesser General Public
   License as published by the Free Software Foundation; either
   version 2.1 of the License, or (at your option) any later version.

   The GNU C Library is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
   Lesser General Public License for more details.

   You should have received a copy of the GNU Lesser General Public
   License along with the GNU C Library; if not, see
   <https://www.gnu.org/licenses/>.  */

#ifndef _SYLLABLE_LOWLEVELLOCK_H
#define _SYLLABLE_LOWLEVELLOCK_H   1

#include <atomic.h>
#include <sysdep.h>

/* Phase 1: the kernel has no wait/wake-on-address primitive yet (planned:
   addr_wait/addr_wake, like the Hurd's gsync and Linux's futex).  Until it
   has, a waiter gives up the CPU (do_schedule) and looks again; a wake is a
   no-op.  Correct, but it spins: fine for a single-threaded start, to be
   replaced in the threads phase.  */

#define LLL_LOCK_INITIALIZER   0
#define LLL_PRIVATE        0
#define LLL_SHARED         1

/* Wait on address PTR, while it still contains VAL.  */
#define __lll_wait(ptr, val, flags)   \
  ({   \
     if (*(volatile unsigned int *) (ptr) == (unsigned int) (val))   \
       INTERNAL_SYSCALL (do_schedule, 0);   \
     0;   \
   })
#define lll_wait(var, val, flags) \
  __lll_wait (&(var), val, flags)

/* Interruptible version.  */
#define __lll_wait_intr(ptr, val, flags) __lll_wait (ptr, val, flags)
#define lll_wait_intr(var, val, flags) \
  __lll_wait_intr ((&var), val, flags)

/* Wake one or more threads waiting on address PTR.  */
#define __lll_wake(ptr, flags) ((void) (ptr), (void) (flags), 0)
#define lll_wake(var, flags) \
  __lll_wake (&(var), flags)

/* Acquire the lock at PTR.  */
#define __lll_lock(ptr, flags)   \
  ({   \
     int *__iptr = (int *)(ptr);   \
     int __flags = (flags);   \
     if (*__iptr != 0   \
         || atomic_compare_and_exchange_bool_acq (__iptr, 1, 0) != 0)   \
       while (1)   \
         {   \
           if (atomic_exchange_acquire (__iptr, 2) == 0)   \
             break;   \
           __lll_wait (__iptr, 2, __flags);   \
         }   \
     (void)0;   \
   })
#define lll_lock(var, flags) \
  __lll_lock (&(var), flags)

/* Try to acquire the lock at PTR, without blocking.
   Evaluates to zero on success.  */
#define __lll_trylock(ptr)   \
  ({   \
     int *__iptr = (int *)(ptr);   \
     *__iptr == 0   \
       && atomic_compare_and_exchange_bool_acq (__iptr, 1, 0) == 0 ? 0 : -1;   \
   })
#define lll_trylock(var) \
  __lll_trylock (&(var))

/* Release the lock at PTR.  */
#define __lll_unlock(ptr, flags)   \
  ({   \
     int *__iptr = (int *)(ptr);   \
     if (atomic_exchange_release (__iptr, 0) == 2)   \
       __lll_wake (__iptr, (flags));   \
     (void)0;   \
   })
#define lll_unlock(var, flags) \
  __lll_unlock (&(var), flags)

#endif
