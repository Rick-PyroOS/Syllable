/* Check inherited file descriptors for sanity at startup.
   Syllable (Pyro) version.
   This file is part of the GNU C Library.

   The GNU C Library is free software; you can redistribute it and/or
   modify it under the terms of the GNU Lesser General Public
   License as published by the Free Software Foundation; either
   version 2.1 of the License, or (at your option) any later version.  */

/* As csu/check_fds.c, but without its st_rdev check: Syllable's device
   file system has no fixed major/minor numbers for /dev/null and
   /dev/full.  For set-user-ID programs only.  */

#include <errno.h>
#include <fcntl.h>
#include <paths.h>
#include <unistd.h>
#include <abort-instr.h>
#ifndef ABORT_INSTRUCTION
# define ABORT_INSTRUCTION
#endif
#include <not-cancel.h>

static void
check_one_fd (int fd, int mode)
{
  if (__builtin_expect (__fcntl64_nocancel (fd, F_GETFD), 0) == -1
      && errno == EBADF)
    {
      /* Open /dev/null so that the program we are about to start does not
	 accidentally use this descriptor.  The lowest free descriptor is
	 FD (stdin, stdout and stderr are checked in that order).  */
      int nullfd = __open_nocancel (_PATH_DEVNULL, mode, 0);
      if (__glibc_unlikely (nullfd != fd))
	while (1)
	  ABORT_INSTRUCTION;
    }
}

void
__libc_check_standard_fds (void)
{
  check_one_fd (STDIN_FILENO, O_WRONLY | O_NOFOLLOW);
  check_one_fd (STDOUT_FILENO, O_RDONLY | O_NOFOLLOW);
  check_one_fd (STDERR_FILENO, O_RDONLY | O_NOFOLLOW);
}
