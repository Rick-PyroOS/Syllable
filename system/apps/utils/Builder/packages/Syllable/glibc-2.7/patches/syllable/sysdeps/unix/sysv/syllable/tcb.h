/* Native TLS: the thread control block (TCB) of a TLS-mode thread.
   This file is part of the GNU C Library (Syllable add-on).

   The GNU C Library is free software; you can redistribute it and/or
   modify it under the terms of the GNU Lesser General Public
   License as published by the Free Software Foundation; either
   version 2.1 of the License, or (at your option) any later version.  */

#ifndef _SYLLABLE_TCB_H
#define _SYLLABLE_TCB_H 1

#include <syllable/tld.h>

/* A process is in TLS mode when the kernel found a PT_TLS segment in the
   program or a library loaded at exec (Process_s::pr_bTLSMode).  Then the C
   library gives every thread it starts a TCB and points %gs at it with
   set_thread_area().  Everything else keeps the kernel's TLD at %gs
   (<syllable/tld.h>), exactly as before.

   The TCB is the thread pointer (TP) of the i386 ELF TLS ABI (variant II):
   the static TLS blocks of the program and of the libraries loaded at exec
   lie below it, and %gs:0 holds the TP itself.  Above the TP it is a copy
   of the old TLD, so the fields old code reads with %gs stay where they
   were; only the thread id moves off offset 0:

     TP+0     TCB_SELF        the TP (old TLD: thread id)
     TP+4     TLD_PRID        process id
     TP+8     TLD_ERRNO_ADDR  address of errno
     TP+12    TLD_ERRNO       errno while it is not a __thread variable
     TP+16    TLD_BASE        the TP (old TLD: the TLD's own address)
     TP+20    TCB_THID        thread id
     TP+24    TCB_DTV         dynamic thread vector (libraries loaded later)
     TP+512   TLD_LIBC        the C library's slots (bits/libc-tsd.h)
     TP+1024  TLD_USER        alloc_tld() slots, up to TLD_SIZE

   %gs:0 == %gs:16 tells the two layouts apart: in the old TLD offset 0 is a
   thread id and offset 16 an address.  A TLS-mode thread that has no TCB yet
   still sees its old TLD (the kernel's default %gs base), so that test is
   right for every thread at every moment.

   The TCB and the static blocks live at the top of the thread's own stack
   (alloca in a frame that never returns: __libc_start_main and
   __thread_start), so the kernel frees them with the stack.  The C
   library's spawn_thread() makes the stack that much bigger.  */

#define TCB_SELF	0
#define TCB_THID	20
#define TCB_DTV		24
#define TCB_SIZE	TLD_SIZE

#ifndef __ASSEMBLER__

/* True if %gs points at a TCB (not at the old TLD).  */
static inline int
__tcb_active (void)
{
  unsigned int self, base;
  __asm__ __volatile__ ("movl %%gs:0,%0\n\tmovl %%gs:16,%1"
			: "=r" (self), "=r" (base));
  return self == base;
}

/* The offset of the thread id in the current %gs layout.  */
static inline int
__tcb_thid_offset (void)
{
  return __tcb_active () ? TCB_THID : TLD_THID;
}

/* Static TLS: how many bytes the caller must alloca for this thread's TCB
   and static TLS blocks (0: not a TLS-mode process, nothing to do).  */
extern unsigned int __libc_tls_alloc_size (void) attribute_hidden;

/* Build the TCB and the static TLS blocks in MEM (__libc_tls_alloc_size()
   bytes) and point %gs at it.  MEM must outlive the thread.  */
extern void __libc_tls_setup (void *mem) attribute_hidden;

/* Read the static TLS layout from the kernel; once, in the main thread,
   before anything else.  Returns __libc_tls_alloc_size().  */
extern unsigned int __libc_tls_init (void) attribute_hidden;

/* Free what ___tls_get_addr allocated for the calling thread (its DTV and
   the blocks of libraries loaded after exec); at thread exit.  */
extern void __libc_tls_thread_free (void) attribute_hidden;

/* Around unload_library(LIB): TREE (TCB_MAX_MODULES bytes) notes LIB and
   the libraries it needs; afterwards, the blocks of those that are gone
   are stale in every thread.  */
#define TCB_MAX_MODULES	256
extern void __libc_tls_unload_begin (int lib, unsigned char *tree)
     attribute_hidden;
extern void __libc_tls_unload_end (unsigned char *tree) attribute_hidden;

#endif /* !__ASSEMBLER__ */

#endif /* tcb.h */
