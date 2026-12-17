# user_example_server: the template for a user server

A **user server** is a libserver server that runs once per logged-in user,
as that user, for as long as they're logged in (Section 2.15 of
`docs/init-server-design-2026-11-08.md`). notification_server and
assistant_server are meant to be user servers. This one is the smallest
working example, and the per-user plumbing it needs.

## What makes a server per-user

One constructor argument:

```cpp
class MyServer : public os::Server            // or os::GuiServer
{
public:
    MyServer() : os::Server( "my_server", os::Server::PER_USER ) {}
};
SERVER_MAIN( MyServer )
```

| | System server | User server (`PER_USER`) |
|---|---|---|
| Port | `l:<name>` | `l:<name>:<uid>` (uid it runs as) |
| Config | `/system/config/<name>` | `$HOME/Settings/<name>` |
| Second copy | port silently private | exits 1: "already taken" |
| `IsUnderInit()` | `INIT_SERVICE` set | also `INIT_SERVICE_PID` == its pid |
| Service file | `/system/config/services/` | `/system/config/session/` |
| CMake | `syllable_server( ... SERVICE x.service )` | add `SESSION` |

The `IsUnderInit()` rule matters: everything the desktop session starts
inherits the desktop's `INIT_SERVICE`, and without the pid check a user server
would send `M_SERVER_READY` to loginserver claiming to be the desktop.

## Clients

```cpp
// My own user's server: l:my_server:<getuid()>
os::ServerLink cLink( "my_server", "my_server", os::ServerLink::PER_USER );
cLink.SendRequest( &cReq, &cReply, &cReason );

// A root system server reaching one user's server (notifying them, say)
os::ServerLink cLink( "my_server", "my_server", os::ServerLink::PER_USER, nUid );
cLink.SetUid( nOtherUid );   // or retarget later
```

When the port isn't there, `Connect()` on a per-user link asks loginserver
about the session service, as a system link asks init: it waits while the
server is starting, and fails with -ENOENT when that user isn't logged in or
has no such service, or -ECONNREFUSED when it has stopped or failed.
`WatchRestarts()` still returns -ENOSYS (loginserver doesn't take
`INIT_WATCH` yet).

## Trying it in QEMU

loginserver starts it at every login, as the user who logged in, and stops
it at logout. From a Terminal:

```
service session                  # you, and your session services: user_example ready
user_example whoami              # port l:user_example:<your uid>, config ~/Settings/user_example
user_example greet Rick          # hello, Rick
user_example set-greeting howdy  # saved in ~/Settings/user_example
user_example greet Rick          # howdy, Rick
/system/servers/user_example_server   # a second copy: exits 1, "already taken"
service session restart user_example  # loginserver restarts it (new pid)
```

To turn it off for one user, put `enabled = false` in
`~/Settings/Session/user_example` (read at the next login).

Two users at once: as root (`su`), start another copy by hand. It gets
`l:user_example:0` and doesn't clash with yours. Root can then reach either:

```
user_example --uid 0 whoami
user_example --uid 1000 greet    # the other user's server, their greeting
user_example --uid 1000 quit
```

## Still missing

- The session services as init sub-services (`session/<name>`) in
  `service list` and the Services app (`service session` lists them for
  now).
- `INIT_WATCH` on loginserver, for `WatchRestarts()` on a per-user link.
- A way for root servers to find the active session's uid: ask
  `INIT_GET_SESSION` (or loginserver's `LOGIN_GET_SESSION`).
