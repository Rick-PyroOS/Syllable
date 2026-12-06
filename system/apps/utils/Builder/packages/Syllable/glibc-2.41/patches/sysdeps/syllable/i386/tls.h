/* Definitions for thread-local data handling.  Syllable (Pyro)/i386 version.
   Copyright (C) 2002-2025 Free Software Foundation, Inc.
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

/* From the Hurd's sysdeps/mach/hurd/i386/tls.h, with the Mach GDT/LDT
   calls replaced by the kernel's set_thread_area syscall.

   The kernel (feat/kernel-tls) puts a process in TLS mode when its image
   or a library loaded at exec has a PT_TLS segment, which a libc.so.3
   process always has (errno is a __thread variable).  set_thread_area(tcb)
   then points %gs at TCB with a flat 4 GB segment, so the i386 ELF TLS ABI
   (variant II: static TLS blocks below the thread pointer, %gs:0 = the
   thread pointer itself) works as on Linux and the Hurd.

   TCB layout: the first 52 bytes are the i386 Linux/Hurd ones, so that
   GCC's %gs:0x14 stack guard and libgcc's %gs:0x30 split-stack slot keep
   their meaning.  The Syllable fields follow.  The old TLD offsets of the
   glibc 2.7 port (<syllable/tld.h>: pid at 4, errno at 12, ...) are not
   kept: a libc.so.3 process never runs libc.so.2 code, which is what read
   them (one libc per process).  */

#ifndef _I386_TLS_H
#define _I386_TLS_H

#define TLS_TCB_AT_TP	1
#define TLS_DTV_AT_TP	0

/* Alignment requirement for the TCB; a cache line, as on the Hurd (segment
   bases not on a cache line are slow on some CPUs).  */
#define TCB_ALIGNMENT		64

#ifndef __ASSEMBLER__
# include <stddef.h>
# include <stdint.h>
# include <stdbool.h>
# include <sysdep.h>
# include <dl-dtv.h>
# include <atomic.h>
# include <lowlevellock.h>

/* Type of the TCB.  */
typedef struct
{
  void *tcb;			/* Points to this structure.  */
  dtv_t *dtv;			/* Vector of pointers to TLS data.  */
  void *self;			/* htl: this thread's struct __pthread.  */
  int multiple_threads;
  uintptr_t sysinfo;
  uintptr_t stack_guard;
  uintptr_t pointer_guard;
  int gscope_flag;
  unsigned int feature_1;
  /* Reservation of some values for the TM ABI.  */
  void *__private_tm[3];
  /* GCC split stack support.  */
  void *__private_ss;
  void *__glibc_padding1;

  /* Syllable.  Keep these fields last, so offsets of fields above stay
     compatible with the i386 Linux and Hurd versions.  */
  int thread_id;		/* Kernel thread id (get_thread_id).  */

  /* Used by the exception handling implementation in the dynamic loader.  */
  struct rtld_catch *rtld_catch;
} tcbhead_t;

/* GCC generates %gs:0x14 to access the stack guard.  */
_Static_assert (offsetof (tcbhead_t, stack_guard) == 0x14,
                "stack guard offset");
/* libgcc uses %gs:0x30 to access the split stack pointer.  */
_Static_assert (offsetof (tcbhead_t, __private_ss) == 0x30,
                "split stack pointer offset");

/* This is the size of the initial TCB.  */
# define TLS_INIT_TCB_SIZE sizeof (tcbhead_t)

/* This is the size of the TCB.  */
# define TLS_TCB_SIZE TLS_INIT_TCB_SIZE

/* Install the dtv pointer.  The pointer passed is to the element with
   index -1 which contain the length.  */
# define INSTALL_DTV(descr, dtvp) \
  ((tcbhead_t *) (descr))->dtv = (dtvp) + 1

/* Return dtv of given thread descriptor.  */
# define GET_DTV(descr) \
  (((tcbhead_t *) (descr))->dtv)

/* Point %gs at TCB (set_thread_area, kernel syscall 228).  This runs
   before errno can be used, so it must not touch errno.  */
static inline bool __attribute__ ((unused))
_syllable_tls_init (tcbhead_t *tcb)
{
  long int ret;
  tcb->tcb = tcb;
  ret = INTERNAL_SYSCALL (set_thread_area, 1, tcb);
  if (INTERNAL_SYSCALL_ERROR_P (ret))
    return false;
  tcb->thread_id = INTERNAL_SYSCALL (get_thread_id, 1, NULL);
  return true;
}

# define TLS_INIT_TP(descr) _syllable_tls_init ((tcbhead_t *) (descr))

/* Before TLS_INIT_TP, %gs points at the kernel's TLD (whose offset 0 is the
   thread id, not a self pointer).  */
# define __LIBC_NO_TLS() 0

# define THREAD_SELF							      \
  (*(tcbhead_t * __seg_gs *) offsetof (tcbhead_t, tcb))
# define THREAD_GETMEM(descr, member)					      \
  (*(__typeof (descr->member) __seg_gs *) offsetof (tcbhead_t, member))
# define THREAD_GETMEM_NC(descr, member, idx)				      \
  (*(__typeof (descr->member[0]) __seg_gs *)				      \
   (offsetof (tcbhead_t, member) + (idx) * sizeof (descr->member[0])))
# define THREAD_SETMEM(descr, member, value)				      \
  (*(__typeof (descr->member) __seg_gs *) offsetof (tcbhead_t, member) = value)
# define THREAD_SETMEM_NC(descr, member, idx, value)			      \
  (*(__typeof (descr->member[0]) __seg_gs *)				      \
   (offsetof (tcbhead_t, member) + (idx) * sizeof (descr->member[0])) = value)

/* Return the dtv of the calling thread.  */
# define THREAD_DTV() THREAD_GETMEM (THREAD_SELF, dtv)

/* Set the stack guard field in TCB head.  */
#define THREAD_SET_STACK_GUARD(value) \
  THREAD_SETMEM (THREAD_SELF, stack_guard, value)
#define THREAD_COPY_STACK_GUARD(descr) \
  ((descr)->stack_guard							      \
   = THREAD_GETMEM (THREAD_SELF, stack_guard))

/* Set the pointer guard field in the TCB head.  */
#define THREAD_SET_POINTER_GUARD(value) \
  THREAD_SETMEM (THREAD_SELF, pointer_guard, value)
#define THREAD_COPY_POINTER_GUARD(descr) \
  ((descr)->pointer_guard						      \
   = THREAD_GETMEM (THREAD_SELF, pointer_guard))

/* Global scope switch support.  */
# define THREAD_GSCOPE_FLAG_UNUSED 0
# define THREAD_GSCOPE_FLAG_USED   1
# define THREAD_GSCOPE_FLAG_WAIT   2

# define THREAD_GSCOPE_SET_FLAG() \
  THREAD_SETMEM (THREAD_SELF, gscope_flag, THREAD_GSCOPE_FLAG_USED)

# define THREAD_GSCOPE_RESET_FLAG() \
  ({                                                                         \
    int __flag;                                                              \
    asm volatile ("xchgl %0, %%gs:%P1"                                       \
                  : "=r" (__flag)                                            \
                  : "i" (offsetof (tcbhead_t, gscope_flag)),                 \
                    "0" (THREAD_GSCOPE_FLAG_UNUSED));                        \
    if (__flag == THREAD_GSCOPE_FLAG_WAIT)                                   \
      lll_wake (THREAD_SELF->gscope_flag, LLL_PRIVATE);                      \
  })

#endif	/* !__ASSEMBLER__ */

#endif	/* i386/tls.h */
