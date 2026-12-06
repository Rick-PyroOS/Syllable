/* longjmp with a stack check.  Syllable (Pyro)/i386 version.
   This file is part of the GNU C Library.

   The GNU C Library is free software; you can redistribute it and/or
   modify it under the terms of the GNU Lesser General Public
   License as published by the Free Software Foundation; either
   version 2.1 of the License, or (at your option) any later version.  */

/* Phase 1: no check yet (Linux's version asks sigaltstack whether the
   target is on the signal stack); a plain __longjmp under the checked
   name, for _FORTIFY_SOURCE code.  */
#define __longjmp ____longjmp_chk
#include <__longjmp.S>
