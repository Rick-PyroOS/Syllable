# Profiling with gprof

Dec 4, 2026

gprof works on Pyro: `sb profile` picks the programs to build with `-pg`,
and after you've used them in `sb run`, `sb profile report` fetches their
profiles and runs gprof on each.

## What you get

- A flat profile: time spent in each function (sampled 1000 times a second of
  CPU time) and how often each was called.
- A call graph: each function's callers and callees, with counts and
  inclusive time.
- Every thread of the process is sampled, so window threads count (in the
  appserver, `SrvWindow` and `Layer` work shows up).
- Only the program itself is covered. Time spent in shared libraries
  (`libos`, `libsyllable`, libc, cairo) is not attributed to functions, and
  functions in them are not counted. To see inside libos or libsyllable, the
  kernel sampling profiler in `function-profiling-plan-2026-11-13.md` is the
  next step.

## The quick way: sb profile

```bash
sb profile
```

Pick the programs with Tab (several), then Enter. That configures the tree to
build them for gprof. Then:

```bash
sb image
```

```bash
sb run
```

Use the programs; what you do is what gets profiled. Quit each one normally,
since a program writes its profile when it exits. The appserver never exits,
so it needs nothing: the report asks it for its profile. Then:

```bash
sb profile report
```

That fetches every profile from the running Syllable into
`out/gprof/DATE-TIME/`, runs gprof on each picked program, prints the top of
each flat profile, and keeps the whole report as `PROGRAM.txt` there.
Options after `report` go to gprof (the default is `-b`, no explanations;
`-p` is the flat profile only, `-q` the call graph only). Profiles from
several runs of a program are added together.

Asking the appserver for its profile ends its profiling until the next boot.

To build nothing for profiling again:

```bash
sb profile off
```

## By hand

`sb profile` sets `SYLLABLE_PROFILE`, a list of CMake target names:

```bash
sb configure -DSYLLABLE_PROFILE="appserver;aterm"
```

Those targets get `-pg` and debug info, are not stripped, and are compiled
with `SYLLABLE_PROFILE` defined. Everything else builds as usual. The setting
stays in the build volume's CMake cache until it is cleared
(`-DSYLLABLE_PROFILE=`). A profiled program is slower, because every function
call goes through `mcount`.

Each profiled program writes `/tmp/gmon.TARGET.PID` when it exits
(`cmake/profile/gmon-prefix.c` sets `GMON_OUT_PREFIX` before `main()`).
Being killed by a signal writes nothing. The appserver writes
`/tmp/gmon.appserver.PID` on `SIGUSR2` to its main thread (the thread called
`appserver` in `ps`, not the process number).

To read one profile:

```bash
sb gprof /system/appserver gmon.appserver.38 -b
```

The first argument is the program's path on the boot volume (read from the
build volume, where it is unstripped) or a file on the Mac
(`out/compiled/...`). The second is the profile file.

## How it works

- The toolchain already had what gprof needs: GCC's `-pg`, glibc 2.7's
  `gcrt1.o`, `mcount`, `profil()` and `_mcleanup()`, and the cross
  `i586-pc-syllable-gprof`.
- `profil()` asks for `SIGPROF` every tick of process CPU time
  (`setitimer(ITIMER_PROF)`), and its handler counts the interrupted PC.
  The kernel's interval timers (`psignals.c`) were rewritten for this:
  - `ITIMER_PROF` used to send `SIGTRAP` and compared a wall-clock deadline
    with CPU time, so it never fired.
  - It now counts the CPU time of the whole process. Each timer tick that
    interrupts a thread of the process uses up one tick, and the signal goes
    to that thread.
  - Signal handlers are per thread on Syllable, and a new thread starts with
    none, so a thread without a `SIGPROF` handler is given the owner's
    handler first. Without that, the signal would kill it.
  - Values and intervals are rounded up to the 1 ms tick, and the rounded
    interval is reported back. glibc's `__profile_frequency()` relies on
    that read-back to get the 1000 Hz sample rate.
  - Two list bugs were fixed too: removing the first timer emptied the whole
    list, and an expired timer was used after it was freed.
- Samples are taken on the boot CPU's timer only, so on an SMP machine work
  on the other CPUs is not sampled.
