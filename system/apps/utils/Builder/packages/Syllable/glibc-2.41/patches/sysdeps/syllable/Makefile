# Syllable (Pyro) sysdeps Makefile fragment.

ifeq ($(subdir),misc)
# ENOSYS stubs for syscalls the kernel does not have (syscalls.list rows
# with an ENOSYS_ name; see tools/gen-syscalls.py).
sysdep_routines += sysdep syllable-enosys syllable-enosys-log
endif

ifeq ($(subdir),csu)
ifneq (yes,$(build-shared))
# csu/Makefile has the grcrt1.o (profiling static-pie start file) rule only
# for shared builds; Phase 1 builds libc.a only.
$(objpfx)gr$(start-installed-name): $(objpfx)r$(start-installed-name) \
				    $(objpfx)gmon-start.o
	$(link-relocatable)
endif
endif
