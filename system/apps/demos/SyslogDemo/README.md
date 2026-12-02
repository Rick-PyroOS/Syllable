# SyslogDemo: logging to the system log

A small application that shows how a Syllable program writes to the
system log, and how to read what it wrote. Pick a level, type a line, and
press **Log with ServerLog** or **Log with syslog()**; the window says
where the line went and how to look at it.

```
SyslogDemo                  the window (Demos menu: /applications/Demos/SyslogDemo)
SyslogDemo --send TEXT      the window, logging TEXT through ServerLog at once
SyslogDemo --selftest [ID]  no window: one line per level each way, then exit
```

The code is meant to be read: `main.cpp` (the tag, `--selftest`),
`demo_window.cpp` (the two buttons), `syslog_c.c` (plain C).

## The system log

`syslogserver` (a service init starts first and stops last) writes
every line it gets to

| File | What is in it |
|---|---|
| `/var/log/system.log` | everything |
| `/var/log/services/<tag>.log` | one file per tag |
| `/var/log/kernel.log` | the kernel's lines (`/var/log/kernel` links to it) |

Each is rotated at 1 MB, keeping 5 old copies (`system.log.1` is the
newest); `/system/config/syslogserver` sets that.

A line looks like this:

```
2026-11-30 19:02:11.512 app/syslogdemo[312]? notice: Hello from SyslogDemo [uid=100 button=1]
^ time (local)          ^ tag          ^ pid ^ level  ^ text                ^ uid (when not 0) and fields
```

The levels are syslog's eight, worst first: `emerg`, `alert`, `crit`,
`err`, `warning`, `notice`, `info`, `debug` (0 to 7). syslogserver
`sync()`s the disk after a `crit` line or worse.

### Tags, and the files they map to

The tag says who a line is from, and picks its file:

| Tag | File |
|---|---|
| `mediaserver` | `/var/log/services/mediaserver.log` |
| `app/syslogdemo` | `/var/log/services/app/syslogdemo.log` |
| `unix/sshd` | `/var/log/services/unix/sshd.log` |
| `kernel` | `/var/log/kernel.log` |

A `/` in a tag is a folder. Each part keeps letters, digits, `.`, `-`, `_`
and `@`; anything else becomes `_`, so a tag can't write outside
`/var/log/services`.

The conventions:

- **A service init runs** is tagged with its service name (`mediaserver`,
  `example`), whichever way it logs.
- **Applications**: `app/<name>`, the program's name in lower case
  (`app/syslogdemo`). `os::ServerLog` uses that by default; a program can
  set its own with `ServerLog::SetTag()`, and a C program with
  `openlog()`'s ident.
- **The user's session services** (the desktop, the Dock, once
  loginserver starts them): `session/<name>`, with the user's uid.
- **Unix daemons** started by unixserver's scripts: `unix/<script>`.

### The `?` mark

```
2026-11-30 19:02:11.512 app/syslogdemo[312]? notice: Hello from SyslogDemo
2026-11-30 19:02:12.004 example[296] warning: low on widgets
```

A line has `?` after its pid when nothing but the sender vouches for its
tag and pid. Anyone can send syslogserver a message saying "I am
mediaserver, pid 23", and Syllable's kernel doesn't yet say who sent a
message (design doc Section 2.12 item 5). So syslogserver checks what it
can: init tells it which services run with which pids, and a line whose
tag is a service *with that pid* is shown plain. Lines init read from a
service's own stdout and stderr are init's word, so they are plain too.
Everything else, every application's line included, gets `?`. That's
expected: it doesn't mean anything went wrong, only that the tag is the
program's own claim, so a `?` line saying it is `mediaserver` is not to be
believed.

## Three ways to log

### 1. os::ServerLog (C++)

```cpp
#include <servers/libserver/serverlog.h>

os::ServerLog::SetTag( "app/syslogdemo" );            // optional: the default is app/<program name>
os::ServerLog::Log( SYSLOG_WARNING, "can't open %s: %s", pzPath, strerror( errno ) );

os::Message cFields;                                  // extra named fields (strings)
cFields.AddString( "device", "/dev/audio/hda" );
os::ServerLog::LogFields( SYSLOG_ERR, &cFields, "no audio device" );

int nWhere = os::ServerLog::Write( SYSLOG_INFO, "as it is" );   // 0: syslogserver, 1: stderr
```

One message to syslogserver per call, with the level, tag, pid, uid,
time, text and fields. It never waits: when syslogserver isn't running
(or is too busy to take it), the line goes to stderr instead
(`app/syslogdemo: warning: text`, or `<4>text` from a service, which keeps
the level through init's pipe). The window's status line says so.

In this tree: `LIBS libserver libsyllable` in `CMakeLists.txt`. libserver
is a static library that isn't installed for programs built on Syllable
itself yet; those use `syslog()`.

### 2. syslog() (C, or any ported Unix program)

```c
#include <syslog.h>

openlog( "app/syslogdemo-c", LOG_PID, LOG_USER );    // the ident is the tag
syslog( LOG_NOTICE, "%s", pzText );
syslog( LOG_ERR, "can't open %s: %m", pzPath );      // %m: strerror( errno )
setlogmask( LOG_UPTO( LOG_INFO ) );                  // leave out debug lines
closelog();
```

Link with libsyslog before libc: `LIBS libsyslog` here, or `-lsyslog`
(`/system/development/libraries/libsyslog.a`) on Syllable. glibc's own
`syslog()` writes to `/dev/log`, a socket Syllable doesn't have, so its
lines go nowhere; libsyslog's sends them to syslogserver. A ported daemon
needs no source change, only `-lsyslog`. Facilities (`LOG_USER`,
`LOG_DAEMON`, ...) and `LOG_PID` are accepted and ignored: the tag says
who, and the pid is always in the line. With no `openlog()`, the tag is
the program's name.

### 3. stdout and stderr (services init runs)

init reads every service's stdout and stderr through pipes, so a service
needs no code at all to log:

```c
printf( "listening on port %d\n", nPort );           // info
fprintf( stderr, "no config, using defaults\n" );    // warning
printf( "<3>can't bind port %d\n", nPort );          // err: <N> at the start sets the level
```

Those lines are tagged with the service name and the pid init started it
with, and have no `?`: init saw them come out of the service. `<0>` to
`<7>` are the levels (emerg to debug), as the kernel's printk and systemd
use them. A service file's `log =` says where they go: `syslog` (the
default), `none`, or `file:PATH`.

This is only for services. An application's stdout goes wherever it was
started: a terminal, or, for one started from the desktop, dlogin's pipe,
where it is logged under `dlogin`'s tag. That's why applications use
ServerLog or `syslog()` for their own lines.

## Reading the log

```
log                                 all of system.log
log -n 20 -f                        the last 20 lines, then follow it
log --tag app/syslogdemo            one tag
log --tag app/                      every tag under app/
log --level warning --since 10m     warning and worse, the last ten minutes
log -n 100 --all                    the last 100, the rotated copies too
cat /var/log/services/app/syslogdemo.log

service log mediaserver [-n N] [-f] a service's lines, from init's buffer
service log init                    init's own lines
```

The **Services** app (Preferences) shows the log of the service selected,
live. `log --since` takes `30s`, `10m`, `1h`, `2d`, `HH:MM[:SS]` or
`YYYY-MM-DD [HH:MM[:SS]]`.

## Tested

`sb init-test` runs `SyslogDemo --selftest ID` and checks that each
level's ServerLog and `syslog()` line is in `system.log` and the tag's own
file, at its level, with `?`; that the `%m` line has the error and the
masked line isn't there; and that the default tag is `app/syslogdemo`
even though the program inherits init_test's `INIT_SERVICE`. It also opens
the window with `--send`, checks the line, and saves a screenshot.
