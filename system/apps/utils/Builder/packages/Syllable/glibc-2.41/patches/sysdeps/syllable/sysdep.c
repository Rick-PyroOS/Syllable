/* Set errno from a failed syscall.  Syllable (Pyro) version.
   This file is part of the GNU C Library.

   The GNU C Library is free software; you can redistribute it and/or
   modify it under the terms of the GNU Lesser General Public
   License as published by the Free Software Foundation; either
   version 2.1 of the License, or (at your option) any later version.  */

#include <errno.h>
#include <sysdep.h>

/* The syscall wrappers (syscall-template.S) jump here with the kernel's
   -errno in %eax.  */
int
__attribute__ ((__regparm__ (1)))
__syscall_error (int err_no)
{
  __set_errno (-err_no);
  return -1;
}
