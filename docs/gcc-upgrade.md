# GCC Upgrade

Status, Dec 6, 2026: the first step, GCC 4.1.2 to GCC 9.5.0, is done. The
toolchain tools and the binutils 2.35 / GCC 9.5.0 ports are in (cf26164b), and
the kernel, libraries, servers and apps build and run with 9.5 on the `cairo`
branch (afd69626 and the commits after it). What is left is the second step.

This is still the 32-bit compiler only; there is no 64-bit target yet.

## Remaining: GCC 9.5 -> 15.2.0

- Port GCC 15.2.0 with the same configure options the 9.5 build uses:
  `--disable-bootstrap --enable-languages=c,c++ --with-arch=i586
  --enable-sjlj-exceptions --enable-shared --enable-threads
  --with-system-zlib --disable-libstdcxx-pch --disable-lto`.
- Carry the `syllable.h` fixes forward: no `TARGET_VERSION` (modern GCC
  headers must not contain executable code), and `TARGET_OS_CPP_BUILTINS`
  defining `__syllable__` and `__SYLLABLE__`.
- Fill in the `tmake_file` changes for the new target (not written up yet).
- Native TLS and `--enable-threads=posix` are planned together with glibc
  2.41; see `Syllable-Build-System/docs/gcc-tls-glibc-plan-2026-12-01.md`.
