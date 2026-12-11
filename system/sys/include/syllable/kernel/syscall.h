/*
 *  The AtheOS kernel
 *  Copyright (C) 1999 - 2000 Kurt Skauen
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
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */

#ifndef __F_KERNEL_SYSCALL_H__
#define __F_KERNEL_SYSCALL_H__

#ifdef __cplusplus
extern "C" {
#endif

#include <kernel/types.h>

/* This struct defines the way the registers are stored on the
   stack during a system call. */

typedef struct
{
    long 	ebx;
    long 	ecx;
    long 	edx;
    long 	esi;
    long	edi;
    long 	ebp;
    long 	eax;
    uint16	ds, __dsu;
    uint16	es, __esu;
    uint16	fs, __fsu;
    uint16	gs, __gsu;
    long 	orig_eax;
    long 	eip;
    uint16	cs, __csu;
    long 	eflags;
    long 	oldesp;
    uint16	oldss, __ssu;
} SysCallRegs_s;

/* syscall_regs( &nFirstArg ): the register frame a syscall handler (or a
 * handler called the same way from syscall.s) sits on.  Its first stack
 * argument is the frame's ebx slot, so the code used to write
 * "(SysCallRegs_s *) &nFirstArg".  GCC 9.5 then knows the pointer points at a
 * 4-byte parameter: writes to the other fields (eip, oldesp, eax...) are out
 * of bounds, and as stores to a parameter that dies at return it may drop
 * them.  The empty asm hides where the pointer came from, so every access goes
 * to the frame as it did with GCC 4.1.2. */
static inline SysCallRegs_s *syscall_regs( void *pFirstArg )
{
	__asm__( "" : "+r" ( pFirstArg ) : : "memory" );
	return ( ( SysCallRegs_s * ) pFirstArg );
}

void print_registers( SysCallRegs_s* psRegs );

int exit_from_sys_call( void );

#include <syllable/syscall.h>

#ifdef __cplusplus
}
#endif

#endif	/* __F_KERNEL_SYSCALL_H__ */
