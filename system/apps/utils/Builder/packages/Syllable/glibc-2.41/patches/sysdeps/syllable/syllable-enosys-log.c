/* Log a call to a syscall this port does not have yet.
   This file is part of the GNU C Library.

   The GNU C Library is free software; you can redistribute it and/or
   modify it under the terms of the GNU Lesser General Public
   License as published by the Free Software Foundation; either
   version 2.1 of the License, or (at your option) any later version.  */

#include <errno.h>
#include <sysdep.h>

static const char *const names[SYLLABLE_ENOSYS_COUNT + 1] =
{
#include <enosys-names.h>
};

/* Once per call name and process: "glibc-2.41: link() not implemented
   (ENOSYS)" in the kernel log, through DebugPrint (the kernel formats).
   The list of these calls is the kernel backlog (SYSCALL-AUDIT.md).  */
long int
__attribute__ ((__regparm__ (1)))
attribute_hidden
__syllable_enosys_log (int index)
{
  static unsigned char logged[SYLLABLE_ENOSYS_COUNT + 1];
  if (index > 0 && index <= SYLLABLE_ENOSYS_COUNT && !logged[index])
    {
      const char *args[1] = { names[index] };
      logged[index] = 1;
      INTERNAL_SYSCALL (DebugPrint, 2,
			"glibc-2.41: %s() not implemented (ENOSYS)\n", args);
    }
  return -ENOSYS;
}
