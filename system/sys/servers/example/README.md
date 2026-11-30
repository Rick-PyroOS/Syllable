# example_server: the template for a new server

A complete, minimal Syllable server on libserver, and the starting point
for a new one. It runs only in test images (`sb init-test` puts it and its
service file there); nothing installs it into a normal image.

## What libserver does for it

`os::Server` (`<servers/libserver/server.h>`) is an `os::Looper` whose
messages go to `os::ServerCore` (`<servers/libserver/servercore.h>`) first,
so the server has no code of its own for:

| Message | What happens |
|---|---|
| `M_SERVER_PING` | replied to at once |
| `M_SERVER_QUIT` | `SaveState()`, exit 0 |
| `M_SERVER_RESTART` | `SaveState()`, exit 75 (init starts it again at once); not under init: exit 0 |
| `M_SERVER_LOAD_DEFAULT_CONFIG` / `SAVE_DEFAULT_CONFIG` | reread / write `/system/config/<name>` (or `--config FILE`), then `ConfigLoaded()` |
| `M_SERVER_LOAD_USER_CONFIG` / `SAVE_USER_CONFIG` | `"uid"`, `"gid"`, `"user"`, `"home"` -> `LoadUserConfig()` / `SaveUserConfig()` |
| `M_SYSTEM_LOGIN` / `M_SYSTEM_SHUTDOWN` | `SystemLogin()` / `SystemShutdown()` |

`SERVER_MAIN( ExampleServer )` is `main()`: it reads the config file,
calls `Init()`, makes the port (`l:example_server`) public, tells init the
server is ready (`M_SERVER_READY`), and runs it. An exception or an
`Init()` error exits 1, and init restarts the server as its service file
says. `--standalone` runs it without init.

A server that needs the appserver (windows, events) derives from
`os::GuiServer` (`<servers/libserver/guiserver.h>`) instead: the same, on
an `os::Application` that the appserver leaves alone when a user logs out.

## Its own parts

- `example_protocol.h`: its messages (ECHO, COUNT, STATUS, SET, LOG). Clients
  talk to it through an `os::ServerLink` (libsyllable,
  `<util/serverlink.h>`), which finds it, times out instead of hanging,
  and follows it when init restarts it.
- `Init()`, `SaveState()`: the ECHO count survives a restart in its state
  file.
- LOG: a line in the system log with `os::ServerLog`
  (`<servers/libserver/serverlog.h>`): `ServerLog::Log( SYSLOG_WARNING,
  "...", ... )` sends it to syslogserver with its level, tag (the service
  name) and extra fields, and falls back to stderr when syslogserver isn't
  up. A plain `printf()` reaches the log too (init reads every service's
  stdout and stderr), at info, and stderr at warning.
- `example.service`: its init service file
  (`/system/config/services/example`).
- `CMakeLists.txt`: `syllable_server( example_server SOURCES ... SERVICE
  example.service TEST_ONLY )`. A real server drops `TEST_ONLY`, and is
  then installed in `/system/servers` with its service file.

## A new server from it

1. Copy this folder to `system/sys/servers/<name>` and add it to
   `system/sys/servers/CMakeLists.txt`.
2. Rename the class, the server name (its port is `l:<name>`), the protocol
   header (put it in `system/sys/include/servers/<name>/` for clients) and
   the service file (`requires`, `wants`, `restart` as it needs).
3. Drop `TEST_ONLY`.

The init tests (`system/sys/servers/init/tests/image/init_test.cpp`)
exercise it: ready, ping, QUIT and the state file, RESTART, the user
config hooks, reloading the config, `--standalone`, and ServerLog.
