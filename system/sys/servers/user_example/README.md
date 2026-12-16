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
inherits dlogin's `INIT_SERVICE`, and without the pid check a user server
would send `M_SERVER_READY` to init claiming to be dlogin.

## Clients

```cpp
// My own user's server: l:my_server:<getuid()>
os::ServerLink cLink( "my_server", "my_server", os::ServerLink::PER_USER );
cLink.SendRequest( &cReq, &cReply, &cReason );

// A root system server reaching one user's server (notifying them, say)
os::ServerLink cLink( "my_server", "my_server", os::ServerLink::PER_USER, nUid );
cLink.SetUid( nOtherUid );   // or retarget later
```

`Connect()` on a per-user link fails at once with -ENOENT if the port isn't
there (nobody supervises user servers yet, so there's nobody to ask whether
it is starting), and `WatchRestarts()` returns -ENOSYS. Both change when
loginserver exists.

## Trying it in QEMU

Nothing starts user servers yet (that's loginserver, M6a), so start it by
hand, as the user, from a Terminal:

```
/system/servers/user_example_server &
user_example whoami              # port l:user_example:<your uid>, config ~/Settings/user_example
user_example greet Rick          # hello, Rick
user_example set-greeting howdy  # saved in ~/Settings/user_example
user_example greet Rick          # howdy, Rick
/system/servers/user_example_server   # a second copy: exits 1, "already taken"
```

Two users at once: as root (`su`), start another copy. It gets
`l:user_example:0` and doesn't clash with yours. Root can then reach either:

```
user_example --uid 0 whoami
user_example --uid 1000 greet    # the other user's server, their greeting
user_example --uid 1000 quit
```

## Still missing (M6a and the rest of M8)

- loginserver, to start `/system/config/session/*` and
  `~/Settings/Session/*` as the user at login and stop them at logout,
  using init's supervision code moved into libserver.
- The session services as init sub-services (`session/<name>`) in
  `service list` and the Services app.
- A way for root servers to find the active session's uid (until
  loginserver: `INIT_GET_SESSION`).
- `M_SERVER_LOAD_USER_CONFIG` at login (dlogin's `BecomeUser()` stopgap).
