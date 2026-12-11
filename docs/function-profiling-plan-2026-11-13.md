# Pyro function profiling: what's left

Nov 13, 2026 · Rick. Pruned Dec 6, 2026 to the remaining work.

## Done

- **Interval timers fixed** (`psignals.c`): `ITIMER_PROF` sends `SIGPROF`,
  counts process CPU time, and the timer-list bugs are gone.
- **gprof works**: `sb profile` / `sb profile report`.
- **Kernel sampling profiler** (51d8c81c): `kernel/sampler.c`, syscall 228
  `sample_profile`, the `sample` tool in `systools`, and
  `sb profile samples` on the Mac (flat profile, per-thread split, gmon files,
  callgrind output for QCachegrind, folded stacks for `flamegraph.pl`).
- **Frame pointers** kept in userland with GCC 9.5 (`SYLLABLE_FRAME_POINTERS`,
  a49898e1).

How to use them: `Syllable-Build-System/docs/profiling.md`.

## Remaining

| Step | What | Where | Size |
| --- | --- | --- | --- |
| 1 | Sample every CPU, not just the boot CPU: hook the APIC timer tick on the other CPUs and keep a buffer per CPU | `sampler.c`, `smp.c` | about 100 |
| 2 | Walk the kernel's own frames for a sample taken in kernel mode, so kernel time has callers inside the kernel (the `trace_stack()` walk in `fault.c`) | `sampler.c` | about 80 |
| 3 | Optional off-CPU profiling: record the stack and wait time each time a thread blocks, for UIs that feel slow while the CPU is idle | `schedule.c`, same buffer and tool | about 150 |
| 4 | Test programs with known hot spots, single and multi-threaded, plus a GUI app run, to check the reports | `test/` | about 200 |
| Later | A `-finstrument-functions` hook library for exact timing of one function | new lib | small |

Known limit to keep in mind: hand-written assembly without a frame setup
(mainly libc's string routines) loses one frame in the call chain.
