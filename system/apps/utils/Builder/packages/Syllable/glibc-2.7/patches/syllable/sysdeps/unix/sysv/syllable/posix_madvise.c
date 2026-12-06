/* posix_madvise for Syllable.
   Copyright (C) 2007 Free Software Foundation, Inc.
   This file is part of the GNU C Library.

   The GNU C Library is free software; you can redistribute it and/or
   modify it under the terms of the GNU Lesser General Public
   License as published by the Free Software Foundation; either
   version 2.1 of the License, or (at your option) any later version.  */

#include <errno.h>
#include <sysdep.h>
#include <sys/mman.h>

/* The kernel's MADV_DONTNEED drops private pages, so they read back as zeros
   or from the file again; POSIX_MADV_DONTNEED must not change what memory
   holds, so it does nothing here (as on Linux).  The rest is madvise().
   Returns an error number, not -1 and errno (POSIX).  */
int
posix_madvise (void *addr, size_t len, int advice)
{
  int result;

  if (advice == POSIX_MADV_DONTNEED)
    return 0;

  result = INLINE_SYSCALL (madvise, 3, addr, len, advice);
  return result < 0 ? errno : 0;
}
