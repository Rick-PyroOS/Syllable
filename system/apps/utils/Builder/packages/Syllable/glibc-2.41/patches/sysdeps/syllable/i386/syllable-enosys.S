/* Entry for the syscalls this port stubs (tools/gen-syscalls.py).
   This file is part of the GNU C Library.

   The GNU C Library is free software; you can redistribute it and/or
   modify it under the terms of the GNU Lesser General Public
   License as published by the Free Software Foundation; either
   version 2.1 of the License, or (at your option) any later version.  */

#include <sysdep.h>

/* DO_CALL calls this instead of int $0x80 when the syscall number is
   negative (no kernel call yet).  In: %eax = -index into the generated name
   table.  Out: %eax = -ENOSYS.  Every other register is kept, as the kernel
   would: PUSHARGS_1 keeps %ebx in %edx across the call.  */
	.text
ENTRY (__syllable_enosys)
	pushl %ecx
	cfi_adjust_cfa_offset (4)
	pushl %edx
	cfi_adjust_cfa_offset (4)
	negl %eax
	call __syllable_enosys_log	/* regparm (1): index in %eax.  */
	popl %edx
	cfi_adjust_cfa_offset (-4)
	popl %ecx
	cfi_adjust_cfa_offset (-4)
	ret
END (__syllable_enosys)
