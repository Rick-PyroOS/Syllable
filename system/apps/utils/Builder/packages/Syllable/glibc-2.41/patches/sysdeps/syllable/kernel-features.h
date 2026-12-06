/* What the Syllable (Pyro) kernel has.  The port's glibc 2.41 code reads
   these instead of probing at run time.
   This file is part of the GNU C Library.

   The GNU C Library is free software; you can redistribute it and/or
   modify it under the terms of the GNU Lesser General Public
   License as published by the Free Software Foundation; either
   version 2.1 of the License, or (at your option) any later version.  */

#ifndef _SYLLABLE_KERNEL_FEATURES_H
#define _SYLLABLE_KERNEL_FEATURES_H 1

/* Native TLS: set_thread_area, get_thread_area, get_image_tls_info
   (kernel syscalls 228-230, branch feat/kernel-tls).  */
#define __ASSUME_SET_THREAD_AREA	1

#endif
