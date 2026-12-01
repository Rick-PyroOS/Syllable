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
```

To run them, put the programs and libtlstest.so in /boot/tls-tests. Run each
one with DLL_PATH=/boot/tls-tests:/system/libraries. Each prints PASS or FAIL
lines and exits non-zero if any check fails.
