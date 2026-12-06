#!/usr/bin/env python3
"""Generate sysdeps/syllable/syscalls.list and the ENOSYS stub tables of the
Syllable glibc 2.41 port from the kernel's own syscall headers.

Inputs
  <kernel-headers>/syllable/syscall.h       __NR_<name> numbers
  <kernel-headers>/syllable/syscalltable.h  names and argument counts
  <glibc>/sysdeps/unix{,/bsd,/inet}/syscalls.list   the wrappers glibc's
                                            generic Unix code expects
  syscalls.map                              this port's decisions (below)

Outputs (in --out, normally sysdeps/syllable)
  syscalls.list       wrappers + ENOSYS stub rows (make-syscalls.sh input)
  syllable-enosys.h   __NR_ENOSYS_<file> = -<index>: a negative "number"
                      makes DO_CALL (i386/sysdep.h) call __syllable_enosys,
                      which logs the call with dbprintf and fails with ENOSYS
  enosys-names.h      the names of those stubs, by index
  SYSCALL-AUDIT.md    the audit: stubbed calls (the kernel backlog), kernel
                      calls with no wrapper yet, wrappers to verify

syscalls.map lines (# comments):
  wrap <file> <caller> <kernel-call> <args> <strong> [weak...]
        a syscalls.list row; the kernel call must exist
  c <file> [note]       implemented by a C/asm file in sysdeps/syllable
  stub <file> [note]    an inherited row to fail with ENOSYS even though the
                        kernel has a call of that name (different ABI)
Every row inherited from sysdeps/unix* must be covered: either by the map,
or (automatically) by a stub when the kernel has no call of that name.  An
inherited row whose name the kernel does have, but which the map does not
mention, is an error: someone must decide whether the ABIs match.

With --check, nothing is written: exit 1 if the files in --out differ from
what would be generated (the kernel headers changed under the port).
"""
import argparse
import os
import re
import sys

INHERITED = ["sysdeps/unix/bsd/syscalls.list", "sysdeps/unix/inet/syscalls.list",
             "sysdeps/unix/syscalls.list"]


def read_kernel(hdr):
    nums = {}
    with open(os.path.join(hdr, "syllable", "syscall.h")) as f:
        for line in f:
            m = re.match(r"\s*#\s*define\s+__NR_(\w+)\s+(\d+)\b", line)
            if m:
                nums[m.group(1)] = int(m.group(2))
    table = {}
    with open(os.path.join(hdr, "syllable", "syscalltable.h")) as f:
        for m in re.finditer(r'\{\s*__NR_(\w+)\s*,\s*"([^"]*)"\s*,\s*(\w+)\s*,\s*(\d+)', f.read()):
            table[m.group(1)] = (m.group(3), int(m.group(4)))
    for meta in ("SysCallCount", "DeprecatedSysCallCount", "TrueSysCallCount"):
        nums.pop(meta, None)
    return nums, table


def read_list(path):
    rows = []
    if not os.path.exists(path):
        return rows
    with open(path) as f:
        for line in f:
            line = line.split("#", 1)[0].strip()
            if line:
                rows.append(line.split())
    return rows


def nargs(args):
    if args.isdigit():
        return int(args)
    # "Ci:ibU" -> 3: the letters after the colon are the arguments.
    return len(args.split(":", 1)[1]) if ":" in args else 0


def read_map(path):
    wrap, c, stub = {}, {}, {}
    with open(path) as f:
        for n, line in enumerate(f, 1):
            line = line.split("#", 1)[0].strip()
            if not line:
                continue
            w = line.split()
            kind = w[0]
            if kind == "wrap" and len(w) >= 6:
                wrap[w[1]] = w[1:]
            elif kind == "c" and len(w) >= 2:
                c[w[1]] = " ".join(w[2:])
            elif kind == "stub" and len(w) >= 2:
                stub[w[1]] = " ".join(w[2:])
            else:
                sys.exit("%s:%d: bad line: %s" % (path, n, line))
    return wrap, c, stub


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--kernel-headers", required=True)
    ap.add_argument("--glibc", required=True)
    ap.add_argument("--map", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--check", "--check-only", action="store_true", dest="check")
    a = ap.parse_args()

    nums, table = read_kernel(a.kernel_headers)
    wrap, cfiles, stubs = read_map(a.map)
    errors, warnings = [], []

    # Every wrapper must name a kernel call that exists, with a matching arity.
    for f, row in wrap.items():
        call = row[2]
        if call not in nums:
            errors.append("wrap %s: kernel has no __NR_%s" % (f, call))
            continue
        if call in table and nargs(row[3]) != table[call][1]:
            warnings.append("wrap %s: %s takes %d args in syscalltable.h, row says %d (%s)"
                            % (f, call, table[call][1], nargs(row[3]), row[3]))
    for f in cfiles:
        if not any(os.path.exists(os.path.join(a.out, d, f + ext))
                   for d in ("", "i386") for ext in (".c", ".S")):
            warnings.append("c %s: no %s.c/.S in sysdeps/syllable yet" % (f, f))

    # Walk the inherited rows: the first directory that lists a file wins,
    # as in make-syscalls.sh.
    seen, inherited = set(), []
    for rel in INHERITED:
        for row in read_list(os.path.join(a.glibc, rel)):
            if row[0] in seen:
                continue
            seen.add(row[0])
            inherited.append((rel, row))

    out_rows, stub_rows, auto_ok = [], [], []
    for f, row in sorted(wrap.items()):
        out_rows.append(row)
    for rel, row in inherited:
        f, caller, call, args = row[0], row[1], row[2], row[3]
        names = row[4:]
        if f in wrap or f in cfiles:
            continue
        if f in stubs:
            stub_rows.append((f, caller, args, names, stubs[f] or "different ABI"))
        elif call in nums:
            errors.append("inherited %s (%s, kernel call %s exists): add wrap, c or stub to syscalls.map"
                          % (f, rel, call))
        else:
            stub_rows.append((f, caller, args, names, "no kernel call"))
    for f in stubs:
        if f not in seen and f not in wrap:
            warnings.append("stub %s: not an inherited row (nothing to stub)" % f)

    if errors:
        for e in errors:
            print("gen-syscalls: error: " + e, file=sys.stderr)
        sys.exit(2)

    # Render.
    hdr = ("# Generated by tools/gen-syscalls.py from the kernel's <syllable/syscall.h>,\n"
           "# <syllable/syscalltable.h> and tools/syscalls.map.  Do not edit.\n")
    lst = [hdr, "\n# Wrappers.\n"]
    for row in out_rows:
        lst.append("\t".join(row) + "\n")
    lst.append("\n# No kernel call yet: ENOSYS stubs that log with dbprintf (SYSCALL-AUDIT.md).\n")
    for f, caller, args, names, why in stub_rows:
        lst.append("\t".join([f, caller, "ENOSYS_" + f, args] + names) + "\n")

    enh = [("/* Generated by tools/gen-syscalls.py.  Do not edit.\n"
            "   Negative syscall numbers: DO_CALL calls __syllable_enosys instead of\n"
            "   entering the kernel.  */\n"
            "#ifndef _SYLLABLE_ENOSYS_H\n#define _SYLLABLE_ENOSYS_H 1\n")]
    names_h = ["/* Generated by tools/gen-syscalls.py.  Do not edit.  */\n"]
    for i, (f, *_rest) in enumerate(stub_rows, 1):
        enh.append("#define __NR_ENOSYS_%s\t(-%d)\n" % (f, i))
        names_h.append('  [%d] = "%s",\n' % (i, f))
    enh.append("#define SYLLABLE_ENOSYS_COUNT\t%d\n#endif\n" % len(stub_rows))

    wrapped_calls = {row[2] for row in out_rows}
    unexposed = sorted(set(nums) - wrapped_calls)
    aud = ["# Syllable glibc 2.41: syscall audit\n\n",
           "Generated by `tools/gen-syscalls.py`. Do not edit.\n\n",
           "## Stubbed: glibc wants these, the kernel has no matching call (kernel backlog)\n\n",
           "Each fails with ENOSYS and logs `glibc-2.41: <name>() not implemented` with dbprintf.\n",
           "Generic glibc stubs (link warnings, no dbprintf) are listed separately by\n",
           "`tools/audit-stubs.sh` from the built libc.a.\n\n",
           "| glibc file | symbols | why |\n| --- | --- | --- |\n"]
    for f, caller, args, names, why in stub_rows:
        aud.append("| %s | %s | %s |\n" % (f, " ".join(names), why))
    aud.append("\n## Wrapped (kernel call = POSIX ABI)\n\n| glibc file | kernel call | args |\n| --- | --- | --- |\n")
    for row in out_rows:
        aud.append("| %s | %s (%d) | %s |\n" % (row[0], row[2], nums[row[2]], row[3]))
    aud.append("\n## In C (sysdeps/syllable)\n\n")
    for f, note in sorted(cfiles.items()):
        aud.append("- %s%s\n" % (f, (": " + note) if note else ""))
    aud.append("\n## Kernel calls with no syscalls.list wrapper\n\n"
               "Syllable extensions still to port (areas, ports, semaphores, images ...) and calls used\n"
               "only from C code.\n\n")
    aud.append(", ".join("%s (%d)" % (n, nums[n]) for n in sorted(unexposed, key=lambda n: nums[n])) + "\n")
    if warnings:
        aud.append("\n## Generator warnings\n\n")
        for w in warnings:
            aud.append("- %s\n" % w)

    files = {"syscalls.list": "".join(lst), "syllable-enosys.h": "".join(enh),
             "enosys-names.h": "".join(names_h), "SYSCALL-AUDIT.md": "".join(aud)}
    drift = False
    for name, text in files.items():
        p = os.path.join(a.out, name)
        old = open(p).read() if os.path.exists(p) else None
        if old == text:
            continue
        if a.check:
            print("gen-syscalls: %s is out of date" % p, file=sys.stderr)
            drift = True
        else:
            with open(p, "w") as fh:
                fh.write(text)
            print("gen-syscalls: wrote %s" % p)
    for w in warnings:
        print("gen-syscalls: warning: " + w, file=sys.stderr)
    print("gen-syscalls: %d wrappers, %d ENOSYS stubs, %d kernel calls unexposed"
          % (len(out_rows), len(stub_rows), len(unexposed)))
    sys.exit(1 if drift else 0)


if __name__ == "__main__":
    main()
