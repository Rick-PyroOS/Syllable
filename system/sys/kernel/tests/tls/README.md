# Native TLS gate tests

Test programs for the kernel's native (ELF) thread-local storage: the
set_thread_area()/get_thread_area() syscalls, the per-thread %gs base, and the
ELF loader's PT_TLS layout and TLS relocations. They are not part of the image
build.

| Program | Compiler | Checks |
|---|---|---|
| tls_gs_old_test | normal GCC | A program without PT_TLS is refused set_thread_area(), and %gs:0 is still the TLD thread id. |
| tls_gs_test | normal GCC (an asm .tbss gives it PT_TLS) | Two threads read their own %gs:0 and %gs:-4 20000 times while yielding. Also covers a signal handler, fork(), and set_thread_area(NULL). |
| tls_static_test | GCC built with --enable-tls | The program's own __thread variables (.tdata, .tbss, 32-byte alignment), in two threads. |
| tls_static_le_test | the same, -ftls-model=local-exec | The same checks, through TPOFF32 text relocations. Executables are ET_DYN. |
| tls_shared_test + libtlstest.so | the same, library -fPIC | GD, LD and IE in a library (DTPMOD32, DTPOFF32, TPOFF), and the program's accesses to library variables. |
| tls_shared_ie_test | the same, -ftls-model=initial-exec | The program reaches the library's variables through TPOFF. |
| tls_libc_test | normal GCC (asm .tbss) | The C library's TCB: main thread and spawn_thread() threads each have one, thread id at %gs:20, getpid()/get_process_id(), per-thread errno and alloc_tld() slots, thread stacks, fork() from two threads. |
| tls_libc_static_test, tls_libc_shared_test | GCC with --enable-tls | tls_static_test and tls_shared_test built with tls_rt_libc.c: the C library's TCB and ___tls_get_addr, no runtime of their own. |
| tls_libc_dlopen_test + libtlsdyn.so | the same | A library loaded with load_library() after exec: blocks from ___tls_get_addr and the DTV, per thread, 64-byte alignment, a thread started before the load, unload and reload. |

With a C library that has native TLS (docs/native-tls-libc.md) every thread
already has a TCB before main(); tls_gs_test then checks it and puts it back
instead of NULL, and tls_gs_old_test says SKIP when the C library itself has
PT_TLS (then no process is in the old mode). The tls_rt.c tests are for a C
library without it; tls_rt_libc.c gives the same interface over the C
library's TCB.

tls_rt.c is a minimal, test-only TLS runtime. It reads the layout from
get_image_tls_info(), builds one thread's static blocks and TCB, calls
set_thread_area(), and provides ___tls_get_addr. The C library will do this
job later.

The test TCB is a copy of the thread's TLD with the self pointer at offset 0,
so the old C library's %gs:TLD_ERRNO_ADDR keeps working. The tests still call
nothing from the C library while their own TCB is installed, because %gs:0
(the thread id) has changed.

Building and booting them:

```bash
# normal GCC (syllable-toolchain-x86), from system/sys
i586-pc-syllable-gcc -O1 -I include/syllable -o tls_gs_test kernel/tests/tls/tls_gs_test.c

# GCC 9.5.0 configured with --enable-tls instead of --disable-tls
gcc-tls -O1 -fPIC -shared -o libtlstest.so libtlstest.c
gcc-tls -O1 -I include/syllable -o tls_shared_test tls_shared_test.c tls_rt.c -L. -ltlstest -Wl,--export-dynamic

# on the C library alone (link against a libc.so.2 with native TLS)
gcc-tls -O1 -I include/syllable -o tls_libc_shared_test tls_shared_test.c tls_rt_libc.c -L. -ltlstest -Wl,--export-dynamic
gcc-tls -O1 -fPIC -shared -o libtlsdyn.so libtlsdyn.c
gcc-tls -O1 -I include/syllable -o tls_libc_dlopen_test tls_libc_dlopen_test.c
```

To run them, put the programs and libtlstest.so in /boot/tls-tests. Run each
one with DLL_PATH=/boot/tls-tests:/system/libraries. Each prints PASS or FAIL
lines and exits non-zero if any check fails.
