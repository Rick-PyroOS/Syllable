GLIBC_PROVIDES dnl See aclocal.m4 in the top level source directory.
# Local configure fragment for sysdeps/syllable.

# The kernel loader (not ld.so) links every image; there is no rtld to make
# calls to hidden symbols in.
AC_DEFINE([NO_RTLD_HIDDEN])

# The kernel headers (<syllable/...>, <atheos/...>, <posix/...>) are needed
# by the port itself.
if test -n "$sysheaders"; then
  OLD_CPPFLAGS=$CPPFLAGS
  CPPFLAGS="$CPPFLAGS $SYSINCLUDES"
fi
AC_CACHE_CHECK(for the Syllable kernel headers, libc_cv_syllable_headers, [dnl
AC_PREPROC_IFELSE([AC_LANG_PROGRAM([[#include <syllable/syscall.h>
#ifndef __NR_set_thread_area
# error the kernel headers have no set_thread_area (need the TLS kernel)
#endif]], [[]])],
	       [libc_cv_syllable_headers=ok],
	       [libc_cv_syllable_headers=missing])])
if test "x$libc_cv_syllable_headers" != xok; then
  AC_MSG_ERROR([Syllable kernel headers with native TLS (set_thread_area) not found; pass --with-headers])
fi
if test -n "$sysheaders"; then
  CPPFLAGS=$OLD_CPPFLAGS
fi

# Installed library directory: the Syllable glibc tree, not lib64/lib.
test -n "$libc_cv_slibdir" || libc_cv_slibdir=${exec_prefix}/lib
