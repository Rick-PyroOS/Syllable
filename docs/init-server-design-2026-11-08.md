# Init server: remaining work

Design written 2026-11-08; pruned 2026-12-06 to the work that is still open.
The audit of the old boot and the design of the parts that are built
(init_server, service files, boot targets, lifecycle, the dependency graph,
the message protocol, libserver, logging, shutdown) are in git history
before this change. The code is in `system/sys/servers/init`,
`system/sys/servers/syslog` and `system/sys/include/servers/libserver`.

## Known bugs from M3 to M5

- dlogin's login window crashes in `getenv` on an appserver restart.
- A mediaserver restart sometimes hangs until the 15 s ready timeout.
- Voyeur shows KEY_DOWN events with key 0.
- Log reading isn't restricted by uid.
- inetd never starts because start.sh looks in the wrong path (left for M6b).
- inputserver isn't on `GuiServer` yet and doesn't load user settings at
  login yet.

## Plan

Each step boots in QEMU with `sb run` and passes the existing boot test, which reads the serial log. Init prints `PYRO-INIT:` markers for the test to check: services started, ready, restarted, stopped.

Done: M0 to M5 (boot fixes, init_server with service files, monitoring and restart, the protocol, `os::ServiceManager`, the `service` command and libserver, shutdown through init, syslogserver and log pipes), and the first stage of M7 (the Services app's list, live updates, buttons, details and log). They landed in #82 (3eb1d7b9).

Remaining, in the order Rick agreed on 2026-11-30:

1. **M5b, control policy.** The `control` key and the refusals for `system` services, the confirmations in `service` and the app, and the immediate restart after an unexpected signal. Then the kernel's sender stamp (Section 2.12, item 5), which turns on the per-user checks.
2. **M6a, loginserver** (moved forward on 2026-11-30, so that M8 can follow it). *Built 2026-12-15 on `feat/loginserver`, on top of the per-user spike, waiting for QEMU testing: `system/sys/servers/loginserver`, libserver's `os::Supervisor` (init's supervision code, moved), `INIT_SESSION_ENDING`. Not done yet: Desktop and Dock as separate session services (the desktop still starts the Dock), the `session/<name>` sub-services in init, inputserver loading the user's settings (it isn't a `server_core` service yet), and `INIT_WATCH` on loginserver.* Split from dlogin: loginserver owns authentication, `BecomeUser()` and the session record that dlogin sends init today (`INIT_SET_SESSION`, from M4); dlogin becomes its login window. It supervises session services with libserver's supervision code, starting with Desktop and Dock (Section 2.14), sends `M_SERVER_LOAD/SAVE_USER_CONFIG` at login and logout, and takes over ending the session from init at shutdown. This is also where inputserver starts loading the user's settings at login (Section 2.10), resending them when inputserver restarts mid-session. ClientList and ServerLink reconnects get their first real users here.
3. **M8, user servers** (straight after M6a). `PER_USER` ports in libserver, `SESSION` in the CMake helper, and session service files from `~/Settings/Session/`, supervised by loginserver. assistant_server is the first: move `ProviderThread` and the providers out of the Assistant app.
4. **M6b, the remaining new servers, one at a time.** unixserver (replacing `unix-legacy`, with init.d support and the four shipped tasks turned into init.d scripts), inputserver fully onto `GuiServer`, clipboardserver, then waiterserver. Each is built on libserver (`SERVER_MAIN`, a service file), which removes its `while(1)`. The media server and registrar move fully onto libserver here too.
   **M7, the Services app.** It can go alongside any of the above, because it only needs the protocol and `os::ServiceManager`. The list, live updates, buttons, details and log are done (2026-11-29); still to do are the Dependencies tab, the full Settings editor and the Dock indicator.
5. **M9, notification_server.** A user server on libserver: `NOTIFY` and the other spec messages, popups, `notify-send`, `os::NotificationManager`, then the OSD messages, history, the Dock plugin and Do Not Disturb. Test: `notify-send` from `sb execute` in QEMU, checking the `NOTIFY_CLOSED` reasons and the action messages.
6. **M10, translator server.** Replaced by `translator-library-and-server-design-2026-12-06.md`: a `translator_server` that owns the plugin registry while each app loads the one plugin it needs in its own process.
7. **M11 and later, input hardware and Bluetooth** (Section 2.19, after inputserver exists): xHCI and an evdev-compatible input node, libevdev and mtdev, libinput inside inputserver, a PS/2 touchpad driver, gestures, then Haiku's Bluetooth stack (bluetoothserver, the Kit, preferences, pairing through notification_server), then Bluetooth HID.

## Design of the remaining parts

## 2.10 The servers still to build

| # | Server | Exists? | Base | Requires | Ready | Notes |
|---|---|---|---|---|---|---|
| 5 | loginserver | No; today's dlogin does it | `Server` (logic) plus dlogin as its UI client | appserver, registrar | `message` | Owns authentication, sessions and `BecomeUser()`. Broadcasts `M_SYSTEM_LOGIN`, sends `M_SERVER_LOAD/SAVE_USER_CONFIG` to the other servers, and handles logout (`M_SYSTEM_SHUTDOWN` with action 0). dlogin becomes the login window only |
| 6 | clipboardserver | No; inside the appserver today (`DR_SET_CLIPBOARD_DATA`, `server/server.cpp:932`, event `os/System/ClipboardHasChanged`, `:211`) | `Server` | appserver (for the event bus only) | `message` | `os::Clipboard` talks to the appserver port today (`libsyllable/util/clipboard.cpp:49-50`). Point it at `l:clipboard_server`, and keep the appserver code as a fallback until it works |
| 7 | waiterserver | Screensaver waiter on `origin/feat/waiters` | `GuiServer` | appserver, wants inputserver | `message` | Gets idle time from the appserver (`AR_GET_IDLE_TIME` reply, `server/sapplication.cpp:567`), or from inputserver once that's the source of events. Drop the `while(1)` in its `main.cpp` |
| 8 | unixserver | No; it's what `start.sh` does after dlogin | `Server` | wants syslogserver | `message` | See below |

**unixserver** owns all Unix daemons and init.d scripting (Rick confirmed the scope on 2026-11-08). Init stays Syllable-shaped and knows nothing about shell scripts. Everything POSIX goes through unixserver, which init sees as one service. unixserver:
- does the Unix setup `start.sh` does now: the `/applications` and `/documentation` symlinks, `/etc/profile`'s environment, emptying `$TEMP`, `network-start.sh` and dhcpc;
- runs **init.d scripts** from `/etc/init.d/`, the usual SysV way: each script takes `start`, `stop`, `restart` and `status`. Order comes from LSB-style headers in the script (`# Provides:`, `# Required-Start:`, `# Required-Stop:`, `# Default-Start:`), so ported packages' own init.d scripts work mostly unchanged. A script whose header is missing runs after the ones that have one, in name order. Each call has a timeout, and the output goes to syslogserver tagged with the script name;
- treats the existing `tasks/setup/` and `tasks/start/` scripts (`/system/index`, `/resources/index`) as start-only init.d scripts, so packages that ship them keep working. The four shipped ones (cupsd, gdbserver, sb-agent, sshd) become real init.d scripts with `stop` and `status`;
- supervises the daemons those scripts start. Where a daemon can run in the foreground (`sshd -D`, `cupsd -f`, gdbserver, sb-agent), unixserver runs it as its own child and restarts it with the same policy init uses. Where it can only fork into the background, unixserver tracks its pidfile and checks it with `status`;
- reports each script and daemon to init as a sub-service (`unix/sshd`, `unix/cupsd`), so `service list`, `service restart unix/sshd` and the `INIT_SERVICE_CHANGED` notifications cover them too. init forwards those requests to unixserver's port, `l:unix_server`;
- on `M_SERVER_QUIT`, runs every script's `stop` in reverse order before it exits, so the Unix daemons shut down cleanly as part of 2.11's ordered shutdown;
- replaces the `/system/config/sshd`-style "on" and "off" files with enabled and disabled scripts (`service enable unix/sshd`), with the old files read once and migrated.

Moving `Network --detect` out of the boot path (it becomes a notification after login) also takes it off the boot's critical path.

**The registrar** stays as its own server (Rick confirmed this on 2026-11-08). It's the ninth service: it `requires` appserver, and loginserver depends on it because loading the registrar's per-user database is a login step. Its changes are the same as the media server's: drop the `while(1)` in `main()`, send `M_SERVER_READY` (until then, `ready = port:l:registrar`), save every logged-in user's database on `M_SERVER_QUIT`, and use `os/System/ProcessHasQuit` in place of the appserver's forwarded `-1` message.

**inputserver loads the user's settings at login** (Rick, 2026-11-29; the approach is from the thread "Apply user settings at login in input server", 2026-11-28). Under init, inputserver starts as root at boot with a fixed system file, `/system/config/input_server`, for the login screen. At login it switches to `~/Settings/input_server/`, applies the values and sends them to the appserver before the desktop draws. At logout it switches back. The message is libserver's `M_SERVER_LOAD_USER_CONFIG` / `M_SERVER_SAVE_USER_CONFIG` (fields uid, gid, user, home), which is the same thing as the `IS_USER_LOGIN` / `IS_USER_LOGOUT` pair proposed in that thread. It goes in `os::Server`, so every server gets the same hook. Until loginserver exists, dlogin sends it synchronously from `BecomeUser()` (after `fork()`, before `waitpid()`), and later loginserver does. Two points that init adds:

- **Restarts mid-session.** If init restarts inputserver while someone is logged in, the new process comes up with the login-screen settings. So the sender (dlogin, later loginserver) watches inputserver through `INIT_WATCH` and sends `M_SERVER_LOAD_USER_CONFIG` again each time it reaches READY. That's the same reconnect pattern libserver clients use (Section 2.8).
- **File ownership.** inputserver runs as root, so it chowns the user's settings file to the stored uid after every save.

## 2.12 Kernel changes

1. Reset `g_hDisplayServerPort` to -1 when that port is deleted, so new `Application`s wait for the next appserver. Until then, init does it by calling `set_app_server_port(-1)` (Section 2.5).
2. Send the process-death `-1` message with a timeout, not `INFINITE_TIMEOUT` (`fork.c:171`), so a hung appserver can't stop processes from exiting.
3. Later: only init (or root) may call `set_app_server_port()`.
4. Later: let any process ask for a death notification for another process on a port of its choice (a general version of the appserver's `-1` message). libserver's `ClientList` would use it in place of `ProcessHasQuit` and polling.
5. Stamp each queued message with the sender's process id, uid and gid, and return them to the receiver (`get_msg_sender()`), so servers can check who is asking (Section 2.18).
6. **Found by the 2026-11-29 spike:** signals go to one thread. `kill(pid, SIGKILL)` only ends the main thread, so a multi-threaded server whose main thread exits (or is killed) leaves its other threads running. A signal's default terminating action, and SIGKILL in particular, should end the whole process, as POSIX says.
7. **Found by the same spike:** `waitpid()` doesn't report a multi-threaded child once all its threads are gone (`kernel/kernel/schedule.c`, `fork.c`), so init never learns that it exited. Until 6 and 7 are fixed, init puts each service in its own process group, kills the group, and checks with `kill(pid, 0)` and `kill(-pid, 0)` whether a service has vanished.

None of these block the first milestone.

## 2.13 Services app: what's left

The list, live updates, the Start/Stop/Restart/Enable/Disable buttons, the
Details tab and the Log pane are done (`system/apps/utils/Preferences/Services`).
Still to do:

- **Dependencies tab:** what a service requires and wants, and what depends
  on it, so you can see what a restart will take down (needs an
  `INIT_GET_DEPENDENCIES` request: `requires`[], `wants`[], `required_by`[]).
- **Settings tab:** a form for the service file's `key = value` fields with a
  raw text view, saving to the local override (needs `INIT_GET_SERVICE_FILE`
  and `INIT_RELOAD` returning `error_line` and `error_text`).
- **Dock indicator (optional):** a Dock plugin that shows nothing while all is
  well and a red mark when a service has `failed`; clicking it opens Services.
- **Access:** once the kernel's sender stamp exists (2.12 item 5), refuse
  start, stop, enable and edit requests from non-root users.

## 2.14 dlogin, Desktop and Dock: session components, not system servers

Proposed on 2026-11-08, in answer to Rick's question about whether these should be servers.

**Recommendation:** none of the three should be an init service. Desktop and Dock should be **session services**, supervised by loginserver with the same machinery. dlogin should be loginserver's login window.

Why they aren't system servers:
- Init services are system-wide. They start at boot, run as a fixed user, and live until shutdown. Desktop and Dock exist only while someone is logged in, must run as that user, and must stop at logout.
- dlogin today does two jobs: it's the login window, and it's the session manager (it forks `/system/programs/desktop` as the user and waits for it, `apps/utils/dlogin/commonfuncs.cpp:120-150`). The session-manager half is what loginserver takes over (Section 2.10). The window that's left is a UI, not a server.
- Desktop starts the Dock itself (`apps/desktop/desktop/desktop.cpp:265-269`) and then the user's startup programs (`:283-287`). Nothing restarts either one if it crashes.

How it would work:
1. Init supervises **loginserver**, which is a normal init service (requires appserver and registrar).
2. loginserver shows **dlogin** as its login window. dlogin is a normal app that sends the user name and password to loginserver and shows the result. If dlogin crashes, loginserver starts it again.
3. On login, loginserver starts the **session services** as the user, in order, from service files in the same `key = value` format: `/system/config/session/` for the system's, and `~/Settings/Session/` for the user's own additions and overrides. The defaults would be:
   - `desktop`: restart always;
   - `dock`: requires desktop, restart always;
   - the user's startup programs: restart never. These are the ones Desktop runs today.
4. loginserver uses libserver's supervision code (the same reaper, backoff and restart limits init uses), so there's one implementation. Desktop no longer forks the Dock.
5. On logout, loginserver stops the session services in reverse order with `M_SERVER_QUIT` and then `SIGTERM`, sends `M_SERVER_SAVE_USER_CONFIG` to the system servers, and shows dlogin again.
6. Desktop and Dock get the libserver handshake through `GuiServer` (Ready, Quit and SaveState) but keep running as apps. They lose the special cases in `CloseWindows()` (`server/server.cpp:1043-1054`), because loginserver now decides the order at logout.
7. loginserver reports the session services to init as sub-services, as unixserver does, under `session/desktop` and `session/dock`. They show up in the Services app (Section 2.13) and the `service` command, so restarting a stuck Dock is `service restart session/dock`.

The result is three tiers with the same file format, the same messages and the same supervision code: init for system servers, unixserver for Unix daemons and init.d scripts, and loginserver for each user's session.

## 2.15 User servers (assistant_server and others)

Rick asked on 2026-11-08 about user-specific servers, such as a server for the assistant. Yes: the session tier in 2.14 is where they go. A **user server** is a session service that is also a real libserver server: it has a port, a protocol and clients, and it runs as the logged-in user for as long as they're logged in.

What makes it different from a system server:

| | System server | User server |
|---|---|---|
| Supervised by | init | loginserver |
| Service file | `/system/config/services/` | `/system/config/session/` (shipped) or `~/Settings/Session/` (the user's own) |
| Runs as | its `user` field, root today | the logged-in user |
| Lives | boot to shutdown | login to logout |
| Port | `l:<name>` | `l:<name>:<uid>` |
| Config | `/system/config/<name>` | `~/Settings/<name>` |
| In the Services app | under its name | under `session/<name>` |

**Port names carry the user.** Port names are system-wide, and a second `make_port_public()` with the same name fails with `-EEXIST` (`kernel/kernel/msgport.c:590-595`). Only one user has the desktop at a time, but another user can be logged in over ssh, so two users' servers must not clash. libserver handles this: a server built with `os::Server( "assistant_server", os::Server::PER_USER )` publishes `l:assistant_server:<uid>`, and `ServerLink` looks up the caller's own uid's port by default. Neither side writes the suffix.

**Build:** `syllable_server( assistant_server ... SESSION )` installs the service file in `/system/config/session/` rather than `/system/config/services/`.

**Example: assistant_server.** The assistant (`system/apps/desktop/assistant`, see `docs/assistant-plugins.md`) already has the right split inside one process. `ProviderThread` is an `os::Looper` that owns every provider plugin and talks only through messages. The UI (the hotkey, `MainWindow` and `TopView`) is a separate thread that sends queries and gets results back. So:
- **assistant_server** is `ProviderThread` and the providers, moved into a libserver `Server` (no GUI needed) on `l:assistant_server:<uid>`. Its protocol is the query, result, launch and cache messages that `messages.h` already has. It loads the providers once at login, keeps their caches and node monitors running in the background, and writes its caches on `M_SERVER_QUIT`.
- **The Assistant app** keeps the hotkey and the popup window, and talks to the server through an `AssistantManager` built on `ServerLink`. It opens instantly because the index is already warm.
- **Other programs can ask it too.** The Dock, FileBrowser or a command-line `assistant query` tool can use the same `AssistantManager`.
- If a provider plugin crashes, it takes down assistant_server and not the window, and loginserver restarts the server.
- Its service file:

```
# /system/config/session/assistant_server
description = Search and launch providers for the Assistant
exec        = /system/servers/assistant_server
requires    = registrar
ready       = message
restart     = always
```

Other user servers that would fit the same pattern later: a per-user notification server, a per-user settings or keyring server, and per-user sync or indexing services.

## 2.16 notification_server, and where the OSD goes

Rick asked on 2026-11-08 for a notification server that follows the freedesktop.org **Desktop Notifications Specification** (version 1.3, August 2024), **without D-Bus**. The spec's *schema* is used exactly: its methods, arguments, hints, capabilities, close reasons and markup. The *transport* is Syllable messages on a port. D-Bus isn't ported (CUPS is built with `--disable-dbus`, `cmake/ports/40-cups.cmake:39`), and it isn't needed.

### Where it runs

notification_server is a **user server** (Section 2.15). It's supervised by loginserver, runs as the logged-in user, and has the port `l:notification_server:<uid>`. Notifications belong to whoever is at the screen, and their history and settings live in `~/Settings/notifications`.

System servers running as root (init, unixserver, mediaserver and the rest) also need to notify, for example "service X failed" or "disk almost full". They don't know which user is at the screen, so libserver's `NotificationManager` asks loginserver for the active session and sends to that user's server. If no one is logged in, the notification goes to syslogserver only.

It's built on `os::GuiServer`, because it draws its own popup windows.

### The spec mapped to messages

The four D-Bus methods become request codes and the three signals become messages to watchers. Field names and types are the spec's, with `os::Message` types standing in for D-Bus ones.

| Spec | Message | Fields (spec name → Message type) | Reply |
|---|---|---|---|
| `Notify` | `NOTIFY` | `app_name` String, `replaces_id` int32 (0 = new), `app_icon` String, `summary` String, `body` String, `actions` String[] (key, label, key, label, ...), `hints` Message (below), `expire_timeout` int32 | `id` int32 |
| `CloseNotification` | `NOTIFY_CLOSE` | `id` int32 | none |
| `GetCapabilities` | `NOTIFY_GET_CAPABILITIES` | none | `capability` String[] |
| `GetServerInformation` | `NOTIFY_GET_SERVER_INFO` | none | `name` "notification_server", `vendor` "Syllable", `version`, `spec_version` "1.3" |
| signal `NotificationClosed` | `NOTIFY_CLOSED` | `id`, `reason` int32: 1 expired, 2 dismissed by the user, 3 closed by `NOTIFY_CLOSE`, 4 undefined | (sent) |
| signal `ActionInvoked` | `NOTIFY_ACTION_INVOKED` | `id`, `action_key` String | (sent) |
| signal `ActivationToken` | `NOTIFY_ACTIVATION_TOKEN` | `id`, `activation_token` String | (sent) |

How the signals reach the sender: D-Bus broadcasts them. Here, `NOTIFY` carries the sender's reply port (`Messenger` already does this), and notification_server sends the three messages only to that port. A program such as a notification history Dock plugin can also register with `NOTIFY_WATCH` to get every notification's events, the way `INIT_WATCH` works.

`expire_timeout` follows the spec: -1 means the server's default, 0 means never expire, and anything higher is milliseconds.

**Hints** are a nested `os::Message` keyed by the spec's names:
- `urgency` int8 (0 low, 1 normal, 2 critical);
- `category` String;
- `desktop-entry` String. On Syllable this is the application's MIME name, such as `application/x-vnd.syllable-Webster`, and the registrar supplies its icon;
- `image-data` as a nested Message with `width`, `height`, `rowstride`, `has_alpha`, `bits_per_sample`, `channels` and `data` (raw bytes), the spec's `(iiibiiay)`;
- `image-path` String;
- `sound-file`, `sound-name` String, `suppress-sound` bool. The sound is played through mediaserver;
- `resident`, `transient`, `action-icons` bool;
- `x`, `y` int32.

It also reads the deprecated `image_data` and `image_path` names. Unknown hints are kept and ignored, as the spec requires.

**Capabilities** it reports: `actions`, `body`, `body-markup`, `body-hyperlinks`, `body-images`, `icon-static`, `persistence`, `sound`, `action-icons`, plus `x-syllable-osd` for the OSD below. Body markup is the spec's subset: `<b>`, `<i>`, `<u>`, `<a href>` and `<img src alt>`. Anything else is shown as plain text.

**Categories** are the spec's list (`device.added`, `email.arrived`, `im.received`, `network.connected`, `transfer.complete` and the others), plus Syllable ones under `x-syllable.*`, such as `x-syllable.service.failed`.

### Client side

- `os::NotificationManager`, built on `ServerLink`, so it finds the server and reconnects after a restart:

  ```cpp
  os::Notification cNote( "Webster", "Download finished", "<b>file.zip</b> is in Downloads" );
  cNote.SetCategory( "transfer.complete" );
  cNote.AddAction( "open", "Open" );
  cNote.SetTarget( pcMyHandler );   // gets NOTIFY_ACTION_INVOKED and NOTIFY_CLOSED
  uint32 nId = os::NotificationManager::Get()->Notify( cNote );
  ```

- A `notify-send` command with the same options as the freedesktop one (`-u`, `-t`, `-i`, `-c`, `-a`, `-h`, `-A`), so scripts and ported software's shell hooks work.
- Later, if ported GTK software wants `libnotify`, a small `libnotify` whose functions send these messages instead of D-Bus. The schema is the same, so the mapping is one to one.

### What the server does with them

- Shows popups in a corner stack (top-right by default; configurable), honouring `x` and `y`, `urgency` (critical ones don't expire unless the sender says so), `replaces_id`, `resident` and `transient`.
- Keeps a history of non-transient notifications in `~/Settings/notifications`, shown by a Dock plugin (a bell with a count) that also has Do Not Disturb.
- Holds popups back while the screensaver is running or a full-screen app has focus, asking waiterserver and the appserver, and shows them afterwards. Critical ones always show.
- Per-application settings (allow, mute, no popups) in a new preferences page, keyed by `desktop-entry` or `app_name`.

### The OSD: same server, separate API

**Recommendation: put the OSD in notification_server, but give it its own messages and not `NOTIFY`.**

By the OSD I mean the short centred overlay shown for volume, brightness, Caps Lock, Num Lock, keyboard layout, display mode changes and similar. The spec has no OSD; GNOME and KDE both draw theirs outside the notification service.

Why the same process:
- Both are small, always-on-top, non-focus-taking popup windows with the same theme, fonts and screen placement logic. Two processes would mean two copies of that, and the two would fight over the same screen space.
- Both have to know about the screensaver and full-screen apps.
- It's one fewer server for loginserver to start in every session.

Why a separate API:
- OSDs aren't notifications. They replace themselves in place on every key press, they disappear in about a second, they have no actions, and they must never go into the history or count toward Do Not Disturb.
- Old notify-osd-style hacks (sending volume through `Notify` with a private hint) are what that separation avoids. A clean API also means the OSD can move into its own server later without changing any caller.

The OSD messages:

| Message | Fields | Meaning |
|---|---|---|
| `OSD_SHOW` | `kind` String (`volume`, `brightness`, `capslock`, `numlock`, `keymap`, `display`, or `x-...`), `icon` String, `label` String, optional `level` float (0 to 1, draws a bar), optional `muted` bool | Shows, or updates in place if one of the same `kind` is up |
| `OSD_HIDE` | `kind` | Hides it early |

`os::OSD::Show( "volume", 0.65f )` wraps it in libsyllable.

Who sends them: mediaserver for volume and mute, inputserver for Caps Lock, Num Lock and layout changes (once input moves there, Section 2.10), and the appserver for display mode changes. The keyboard work in `keyboard/numlock-super-key-2026-11-03.md` is where the Caps Lock and Num Lock ones would hook in.

The OSD is per user like notifications, and it's drawn by whichever session has the screen. There's one more case: the login screen has no session, so notification_server isn't running. loginserver runs a session-less instance of notification_server for the login screen, OSD only, so Caps Lock still shows while you type your password.

## 2.17 translation_server

Superseded by `translator-library-and-server-design-2026-12-06.md`.

## 2.18 Who may stop a service

There are two ways to stop a service: asking init (`INIT_STOP_SERVICE` from the `service` command, the Services app, or any program), and sending a signal directly (`kill`). The design handles both.

### 1. A control policy in each service file

A new key, `control`, says who may stop, restart or disable the service through init:

| `control` | Who may stop, restart or disable it through init | Used for |
|---|---|---|
| `system` | **No one.** Init only stops it at shutdown, or when a dependency it `requires` stops. Requests are refused with `EPERM`, even from root | init itself, syslogserver, appserver, translation_server, registrar, loginserver |
| `admin` | root (and later an `admin` group) | inputserver, mediaserver, clipboardserver, waiterserver, notification_server, unixserver and its daemons |
| `user` | root, or the user the service runs as | user servers and session services (assistant_server, Desktop, Dock) |

The default is `admin`. `restart` requests are allowed one level more freely than `stop`: restarting the appserver is an emergency tool, so root may ask for it even though it's `system`, but nobody may simply turn it off.

- **Editing the policy needs root** and goes through the override file in `/system/config/services/local/`. A `system` service can't be disabled with `INIT_DISABLE_SERVICE`. That needs editing the file and `INIT_RELOAD`, so it can't happen by accident.
- **The rescue target ignores the policy.** Booting with `bootmode=rescue` gives a shell where `service stop --force` works on everything, for the case where a broken service has to be turned off.
- **Refused requests are logged** at `notice`, with the sender, so attempts are visible.

### 2. Confirmation for the dangerous but allowed cases

The Services app and the `service` command ask before:
- stopping anything others `require`, listing what will stop with it. On the command line that's `service stop mediaserver --with-dependents`; without the flag the request is refused with the list;
- restarting the appserver or loginserver (which ends the session);
- stopping a service marked `critical`.

### 3. Signals: init brings it back

`kill -9` doesn't go through init. The kernel's signal check is the POSIX one: the sender's real or effective uid must match the target's real or saved uid, or the sender must be root (`kernel/kernel/psignals.c:820-833`). Today that stops nothing, because everything runs as root.

So the answer for signals is supervision, not prevention: a `system` or `admin` service that dies from a signal it didn't ask for is restarted by init straight away, without the restart backoff, and logged at `warning` with the signal number. A user can't kill other users' services once services run as their own users (Section 1.3, item 12): `user` services run as the user, system servers as root or their own service users, and the kernel check already blocks the rest.

### 4. The missing piece: knowing who sent a request

For init to check the policy, it has to know who's asking. **Today it can't:** a kernel message is just a code, a size and the data (`kernel/kernel/msgport.c:259-269`). Nothing records the sending process. A uid in the message body could be faked by anyone.

So this needs one more kernel change (Section 2.12, item 5): when a message is queued, the kernel stamps it with the sender's process id, uid and gid, and a new `get_msg_sender()` (or extra out-parameters on `get_msg_x()`) returns them to the receiver. libsyllable's `Message` gets `GetSenderProcess()` and `GetSenderUID()`. Every server benefits, not just init: syslogserver tags records reliably, notification_server knows which app sent a notification, and the registrar knows which user is asking.

Until that change is in, init applies `control = system` (refuse) for everyone and treats every other request as if it came from root, which matches today's root-by-default system. The policy keys and the checks are in place from the start, so turning them on is one kernel change and no service changes.

## 2.19 Bluetooth (from Haiku), libinput, and gestures

Rick asked on 2026-11-08 for three additions: a port of Haiku's Bluetooth service, libinput, and gesture support. "libinput" here means the freedesktop.org library (version 1.31 at the time of writing) that Wayland compositors and X use for touchpads, tablets and gestures. All three end up feeding inputserver, so they're one section.

### What the tree has today (checked 2026-11-08)

- USB host drivers for UHCI, OHCI and EHCI (`kernel/drivers/hcd/`), but **no xHCI** (USB 3), so on most current machines USB devices only work behind a USB 2 controller or in USB 2 mode.
- `kernel/drivers/input/usb_hid` and `usb_mouse`, and appserver input plugins for `keyboard`, `ps2mouse` (it detected IMPS/2 in QEMU), `sermouse`, `usbkeyboard` and `usbmouse` (`appserver/drivers/input/`).
- **No touchpad driver.** The PS/2 mouse driver handles relative mice only, with no Synaptics, ALPS or Elantech absolute mode, and there's no I²C-HID or HID multitouch.
- **No `epoll` or `timerfd`** in the headers. libinput needs both (below).
- No Bluetooth at all.

### Bluetooth: porting Haiku's stack

**What Haiku has.** Haiku's stack is in five parts: an L2CAP protocol module with a socket interface (`network/protocols/l2cap`), two HCI kernel modules (one for global data such as connection handles and L2CAP channels, one for frames), the `h2generic` USB transport driver, `bluetooth_server` (`src/servers/bluetooth`), which owns the local devices and forwards Kit calls to them, and the Bluetooth Kit (`libbluetooth`, a C++ API modelled on JSR-82: `LocalDevice`, `RemoteDevice`, `DiscoveryAgent`, `DiscoveryListener`) plus a preferences app. It's MIT licensed, so it can go into Syllable.

**What it doesn't have.** Haiku's own docs say no profile is implemented on top of L2CAP yet, and Haiku's 2026 GSoC proposals list the gaps: modern HCI event and command handling, persistent link-key storage, an SDP client, and the HID profile with an input_server add-on for Bluetooth keyboards and mice. **So porting Haiku gets discovery, pairing and L2CAP, not working Bluetooth keyboards, mice or audio.** HID is work we'd write ourselves (or take from Haiku if their GSoC work lands first).

**How it maps onto Syllable.** The user-space half maps almost one to one: Haiku's `BApplication`, `BLooper`, `BMessage` and `BMessenger` are the BeOS ancestors of Syllable's `os::Application`, `os::Looper`, `os::Message` and `os::Messenger`. The kernel half is a rewrite against Syllable's driver, USB and network interfaces, since Haiku's module API and net stack are different.

| Haiku part | Syllable equivalent | Work |
|---|---|---|
| `h2generic` USB driver | `kernel/drivers/bluetooth/h2generic` on Syllable's USB bus manager | Rewrite of the USB glue, the HCI framing logic ports |
| HCI modules | A `bluetooth` kernel module, or folded into the driver | Rewrite of the module API, logic ports |
| L2CAP protocol module | An `AF_BLUETOOTH` socket family in `kernel/kernel/net/` | The hardest part. Syllable's socket layer has no plug-in protocol families like Haiku's, so it needs a small registration hook first |
| `bluetooth_server` (a `BApplication`) | **bluetoothserver**, a libserver `os::Server` (it needs no GUI) on `l:bluetooth_server` | Port. Its device and command handling move from `BMessage` to `os::Message` |
| Bluetooth Kit (`libbluetooth`) | `libbluetooth` in Syllable's namespace, with a `BluetoothManager` on `ServerLink` | Port, mostly mechanical |
| Bluetooth preferences | `/applications/preferences/Bluetooth` | Port the logic, redo the layout with libsyllable layout classes |

**How it fits the init design:**
- bluetoothserver is a **system server**: `requires` nothing but the kernel driver, `wants` syslogserver, `control = admin`. Nothing else waits for it, and it's `enabled = false` until a controller is found (init can start it when the driver's device node appears, using a `ready`-like `start_when = node:/dev/bluetooth/...` key).
- **Link keys** (pairings) are system-wide, in `/system/config/bluetooth/`, so a Bluetooth keyboard works at the login screen.
- **Pairing requests** (PIN or "confirm this code") go to the user through notification_server with actions (Section 2.16), and to the Bluetooth preferences app if it's open. At the login screen, loginserver's session-less notification instance shows them.
- **HID** devices become input devices for **inputserver**: a `bluetooth_hid` device add-on that gets the HID reports from bluetoothserver (or straight from an L2CAP HID channel) and runs them through the same HID report parser as `usb_hid`. So a Bluetooth mouse is treated exactly like a USB one, and libinput (below) sees it too.
- **Audio** (A2DP, HFP) would go to mediaserver as an output and input device later. That needs SDP, AVDTP and an SBC codec, and is a project of its own.

### libinput

**Where it goes.** libinput belongs **inside inputserver**, as the layer between raw device events and the events inputserver sends to the appserver. It does the parts that are hard to get right and that Syllable doesn't have: touchpad tapping, two-finger and edge scrolling, palm and thumb detection, disable-while-typing, pointer acceleration profiles, middle-button emulation, tablet tools, and the gesture recognition below.

**What it needs, and how to provide it on Syllable.** libinput is written for Linux. FreeBSD's port shows what a non-Linux system has to supply: it links `libevdev`, `libmtdev`, `libudev-devd` (a libudev replacement) and `libepoll-shim`.
1. **evdev devices.** libinput reads Linux `struct input_event` records and `EVIOCG*` ioctls from `/dev/input/event*` nodes, through libevdev. The cleanest route is for Syllable's input drivers (`usb_hid`, the touchpad driver, the Bluetooth HID add-on) to also offer an **evdev-compatible node**: the same event records and the subset of ioctls libevdev uses. libevdev and mtdev then port almost unchanged. The alternative, a translation layer from Syllable's input-node events to evdev in user space, loses multitouch detail, so I'd do the kernel interface.
2. **No udev.** libinput's *path* backend (`libinput_path_create_context()` plus `libinput_path_add_device()`) needs no udev: inputserver adds devices itself as their nodes appear. It still links libudev symbols, so a stub library or a build patch is needed, as FreeBSD's `libudev-devd` does.
3. **epoll and timerfd.** libinput hands its caller an epoll descriptor and uses `timerfd` for tap and scroll timers. Neither exists here. `epoll-shim` (from FreeBSD) emulates both, but on kqueue. For Syllable, either write a small shim on `select()` and a timer thread, or patch libinput's event-loop file to use `poll()` and its own timers. The patch is smaller and easier to keep, so I'd start there.
4. **Build.** libinput uses Meson and needs a modern C compiler: build it with GCC 9.5 (installed alongside 4.1.2) and a CMake port file in `cmake/ports/`, as the other ports are.
5. **Devices to feed it.** A **touchpad driver** has to exist first: Synaptics and Elantech PS/2 absolute mode, and later I²C-HID (most laptops since 2015 use I²C, which also needs an I²C bus manager). USB HID multitouch devices (Windows Precision touchpads on USB, touchscreens) come through `usb_hid` once it understands the multitouch usages. **xHCI** matters here too, for any newer machine.

**Settings.** The libinput options (tap to click, natural scrolling, acceleration profile and speed, disable while typing, click method) go in the Mouse preferences, which become Mouse and Touchpad. They're stored by inputserver in `/system/config/inputserver` and per user in `~/Settings/inputserver`, loaded through libserver's `M_SERVER_LOAD_USER_CONFIG` at login.

### Gestures

**Recognition** comes from libinput for touchpads: swipes and pinches with three or more fingers, and holds. Touchscreen gestures come later, from inputserver's own recogniser on top of libinput's touch events.

**Delivery** goes through inputserver to the appserver, which decides where each one goes, because only it knows the window tree (appserver review, Section 3.3):

| Message | Fields |
|---|---|
| `M_GESTURE_SWIPE` | `_phase` (begin, update, end, cancel), `_fingers`, `_delta`, `_delta_unaccel` (Points, since the last update), `_scr_pos` |
| `M_GESTURE_PINCH` | `_phase`, `_fingers`, `_scale` (1.0 at the start), `_angle` (degrees since the last update), `_delta`, `_delta_unaccel`, `_scr_pos` |
| `M_GESTURE_HOLD` | `_phase`, `_fingers`, `_scr_pos` |

The names follow the other input messages (`_scr_pos`, `_button`, `_qualifiers`). There's no separate time field: `InputNode::EnqueueEvent()` already stamps every input event with `_timestamp`. The app-side API built on these (`on_swipe_*`, `on_pinch_*` lambda handlers) is in `lambda-event-handlers.md` section 13.

- **System gestures first.** The appserver checks a gesture-binding table before giving the gesture to a window, the way it handles hotkeys (`AppServer::SendKeyCode()`, `server/server.cpp:297-437`). Defaults: three-finger swipe left or right switches virtual desktop (the appserver already has virtual desktops), and a three-finger swipe up opens a window overview once there is one. Bindings are `os::Event`s, like key shortcuts, so a Dock plugin or the Assistant can bind one. The table lives in the Mouse and Touchpad preferences.
- **Then the focused window.** `os::View` gets a new `virtual void GestureReceived( const os::GestureEvent& )`, in the reserved slot `__VW_reserved4__` so the vtable layout doesn't change. Lambda handlers registered with `on_swipe`, `on_pinch` and the others run first, and the virtual runs unless one of them accepts the event. The default does nothing, except that a two-finger pinch with Ctrl held is turned into the same zoom shortcut apps already use, so old apps get some benefit. Webster, AView and the file browser would handle pinch to zoom directly.
- **Scrolling stays scrolling.** Two-finger scrolling is not a gesture: libinput sends it as scroll events, and inputserver turns those into the wheel messages views already get (with fractional deltas for smooth scrolling as a later step).

### Order and milestones

These depend on inputserver existing (`feat/input-server` building, Section 2.10), so they come after M6:
1. **xHCI and the evdev-compatible node** for `usb_hid` (kernel), then libevdev and mtdev ports.
2. **libinput** in inputserver, with a USB mouse and the QEMU `usb-tablet` first, then the event-loop patch, then the settings.
3. **A PS/2 touchpad driver** (Synaptics absolute mode), which QEMU can't emulate, so it's tested on real hardware. QEMU's `virtio-multitouch` device may be usable for multitouch testing if it can be driven through a virtio input driver.
4. **Gestures:** the messages, the appserver binding table, `View::GestureReceived()` and the lambda handlers.
5. **Bluetooth:** the kernel transport and HCI, the `AF_BLUETOOTH` hook and L2CAP, then bluetoothserver, the Kit and the preferences app, then pairing through notification_server. In QEMU this needs a USB Bluetooth dongle passed through with `usb-host`, which works on a Linux host and is awkward on macOS, so expect to test on real hardware or a Linux box.
6. **Bluetooth HID:** SDP, the HID profile, and inputserver's `bluetooth_hid` add-on.

### Testing with Rick's Magic Trackpad

QEMU on the Mac can't emulate a touchpad, but Rick has an external Apple Magic Trackpad, which gives two ways to test. Neither has been tried yet.

1. **USB passthrough.** Plugged in with its cable, the trackpad is a USB HID device (Apple's vendor id `0x05ac`; the product id depends on the model, so read it from System Information), and QEMU can hand it to Syllable with `-device usb-host,vendorid=0x05ac,productid=0x....` on an EHCI controller. On macOS this is the shaky part: macOS's own HID driver holds the device, QEMU needs root, and detaching a HID device from macOS often fails. The trackpad also stops working for the Mac while Syllable has it. Worth one try; on a Linux host it's reliable.
2. **A host-side forwarder (recommended for day-to-day work).** A small Mac program reads the trackpad's raw finger data (through macOS's private `MultitouchSupport` framework, which tools such as BetterTouchTool use) and sends each frame's finger positions, sizes and pressure to Syllable over a forwarded port, the way `sb run` already forwards ports for sshd, gdbserver and sb-agent. On the Syllable side, a small `virtual_touchpad` kernel driver turns those frames into the same evdev-compatible multitouch events a real touchpad driver would produce. libinput then sees an ordinary touchpad. This works on the Mac with no root, the Mac keeps its trackpad, and it can become an `sb run --touchpad` option.

**For the trackpad to work as real hardware**, either over USB or later over Bluetooth, Syllable needs a driver for it, because it doesn't use the standard HID multitouch format. It has to be switched into multitouch mode with a feature report, and then it sends Apple's own report layout. Linux's `hid-magicmouse` driver does both, and as GPL code it can be ported into Syllable's kernel. libinput already has device quirks for Apple trackpads.

Sources for the Haiku and libinput facts: [Haiku's Bluetooth overview](https://git.haiku-os.org/haiku.git/tree/docs/develop/busses/bluetooth/overview.rst?h=master), [the 2026 GSoC Bluetooth and HID proposal thread](https://discuss.haiku-os.org/t/gsoc-2026-modernizing-bluetooth-stack-and-adding-hid-profile-3rd-offering/18924), [FreeBSD's libinput port](https://cgit.freebsd.org/ports/plain/x11/libinput/Makefile), and [the "libinput without udev" discussion](https://lists.freedesktop.org/archives/wayland-devel/2014-December/018814.html).

---

## Decisions

- **Registrar:** stays as its own server (2026-11-08).
- **unixserver:** owns all Unix daemons and init.d scripting (2026-11-08).
- **Service files:** plain `key = value` text for now (2026-11-08).
- **libserver:** one base library all servers are built on (2026-11-08, Section 2.8).
- **Services app:** a UI to manage all the servers (2026-11-08, Section 2.13).
- **User servers:** per-user servers such as assistant_server, supervised by loginserver (2026-11-08, Section 2.15).
- **notification_server:** follows the freedesktop Desktop Notifications Specification's schema over Syllable messages, no D-Bus (2026-11-08, Section 2.16).
- **OSD:** proposed as part of notification_server with its own messages (Section 2.16). Waiting for Rick's call.
- **translation_server:** all translators move to their own server, images first, other format types later (2026-11-08, Section 2.17).
- **Stop protection:** a `control` policy per service, enforced by init, with the kernel's sender stamp to identify callers (Section 2.18).
- **Bluetooth, libinput and gestures:** port Haiku's Bluetooth stack as bluetoothserver, put freedesktop libinput inside inputserver, add gestures through inputserver and the appserver (2026-11-08, Section 2.19).
- **dlogin, Desktop and Dock:** proposed as session components, not system servers (Section 2.14). Waiting for Rick's call.
