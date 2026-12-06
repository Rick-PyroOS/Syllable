# Native TLS in the C library (glibc 2.7, libc.so.2)

Dec 3, 2026 · phase 3 of `Syllable-Build-System/docs/gcc-tls-glibc-plan-2026-12-01.md`

The kernel side (phases 1-2: `set_thread_area()`, the flat `%gs` of a TLS-mode
process, the ELF loader's PT_TLS layout and TLS relocations) is described in
`system/sys/kernel/kernel/docs/native_tls.dox`. This page is the C library's
side: the glibc 2.7 port (`system/apps/utils/Builder/packages/Syllable/glibc-2.7`,
the `syllable` add-on) now builds each thread's TCB and TLS blocks itself, and
is built `--with-__thread`.

## What changes for programs

- `libc.so.2` has a PT_TLS segment of its own (errno, h_errno, the resolver
  state), so **every process that uses it is in the kernel's TLS mode**. It
  needs a kernel with `set_thread_area()` (syscall 228).
- `__thread` / `thread_local` work in programs and libraries built with a
  compiler that has native TLS: the program's own variables, libraries loaded
  at exec (static TLS) and libraries loaded later with `load_library()`
  (dynamic TLS through `___tls_get_addr`).
- Old binaries keep working: they reach errno through `__errno_location()`,
  and the fields old code reads through `%gs` stay where they were.
- New exports (GLIBC_2.3 node): `___tls_get_addr`, `__tls_get_addr`,
  `set_thread_area`, `get_thread_area`, `get_image_tls_info`.

## The TCB

`%gs` points at the thread control block, the thread pointer (TP) of the i386
TLS ABI (variant II). The static TLS blocks lie below it; above it is a copy of
the old 16 KB TLD, so only the thread id moves:

| Offset | Old TLD | TCB |
| --- | --- | --- |
| 0 | thread id | the TP (self pointer) |
| 4 | process id | process id |
| 8 | errno address | address of the `__thread` errno |
| 12 | errno | (unused once errno is `__thread`) |
| 16 | the TLD's own address | the TP |
| 20 | - | thread id |
| 24 | - | DTV (libraries loaded after exec) |
| 512 | C library slots (`bits/libc-tsd.h`) | same |
| 1024..16K | `alloc_tld()` slots | same |

`%gs:0 == %gs:16` tells the layouts apart, per thread and at every moment
(`tcb.h`, `__tcb_active()`); `get_thread_id()` and `fork()` use it to find the
thread id.

## Where it is built

- `libc-start.c`: `__libc_start_main` calls `__libc_tls_init()` first
  (`set_thread_area(NULL)` succeeds only in a TLS-mode process; then it walks
  the image tree from image 0 with `get_image_info()` and reads each image's
  layout with `get_image_tls_info()`), and builds the main thread's TCB with
  `alloca()` in its own frame, which never returns. This is before any
  constructor: the C library runs them itself (`__init_main_image`).
- `spawn_thread.c`: `__spawn_thread` adds the TCB + static TLS size to the
  stack it asks for (0 becomes the kernel's 128 KB default, less than 32 KB
  becomes 32 KB first), and `__thread_start` builds the thread's TCB at the
  top of that stack before anything else. The kernel frees it with the stack.
- `syllable-tls.c`: the layout, `__libc_tls_setup()`, `___tls_get_addr` /
  `__tls_get_addr`, the DTV, and freeing at thread exit. Nothing there touches
  errno before the TCB is in place.

## Libraries loaded after exec

They get a module id but no static block. `___tls_get_addr` for such a module
allocates the thread's block on first use (`memalign`, the `.tdata` copy and a
zeroed `.tbss`) and keeps it in the thread's DTV (257 entries, `calloc`ed on
the first dynamic access, at TCB+24). `exit_thread()` frees the DTV and its
blocks. `unload_library()` notes the image tree of the library before the
system call and bumps a per-module generation for each image that is gone
afterwards, so a module id given to the next library starts from fresh blocks.

## Limits

- A thread that is not started through the C library's `spawn_thread()` (a
  raw `spawn_thread` system call) has no TCB, and the C library's `__thread`
  errno does not work in it.
- `fork()` from any thread keeps the TCB (it is on the copied stack).
- Pre-existing, not changed: `get_tld_addr()` adds `4 * nHandle` to the base
  (`int *` arithmetic in `tld.c`).

## Tests

`system/sys/kernel/tests/tls/` (README there): `tls_libc_test` (TCB, ids,
errno, `alloc_tld` slots, stacks, fork, with the normal compiler) and the
phase 2 tests rebuilt on the C library alone (`tls_rt_libc.c` instead of
`tls_rt.c`) plus `tls_libc_dlopen_test` (a library loaded with
`load_library()`), with a GCC configured `--enable-tls`.
