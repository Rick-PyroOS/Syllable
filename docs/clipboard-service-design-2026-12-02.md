# Clipboard service: moving the clipboard out of the appserver

2026-12-02. An evaluation and design, no code. It was read from the `cairo` branch with its uncommitted `servers/` and `libraries/` refactor (`system/sys/servers/appserver/server/`), and the source wasn't built. Companions, the other services that take work out of the appserver: [window manager service](window-manager-service-design-2026-12-02.md) and [capture service](capture-service-design-2026-12-02.md).

**Summary:** easy and low risk. The appserver's clipboard is a 74-line key/value store behind three messages. Only `os::Clipboard` in the shared libraries uses it, so it can move to a `clipboard_server` with no change to applications. Each copy keeps carrying any number of data types (one `os::Message` field per MIME type). The service adds atomic large copies, type listing, promised types, conversion through the translators, and a history.

## 1. What's in the appserver today

| Concern | Code | Size | Notes |
| --- | --- | --- | --- |
| Clipboard | `clipboard.cpp`/`.h`, `server.cpp:1000–1045`, `DR_CREATE_CLIPBOARD`/`DR_GET_CLIPBOARD_DATA`/`DR_SET_CLIPBOARD_DATA` (`appserver/protocol.h:45–47`, 32 KB fragments at `:459`) | 74 lines + about 50 in `server.cpp` | A `std::map<name, blob>`. It posts `os/System/ClipboardHasChanged`. Its own comment says fragmented writes aren't atomic. Nothing else in the appserver touches it. |

## 2. Design

**Design:**
- **Server:** `clipboard_server`, an `os::Server` (no GUI needed) at `system/sys/servers/clipboard/`, with `clipboard.service` (`ready = message`, `restart = on-failure`).
- **Protocol** (`include/servers/clipboard/protocol.h`):
  - `CLIP_SET {name, data}` and `CLIP_GET {name}`, where `data` is the flattened `os::Message` the libraries already build.
  - Large payloads go through a shared area (`create_area` plus a handle in the message) instead of 32 KB fragments. That removes the non-atomic write.
  - Each `SET` replaces the whole entry under a lock and bumps a sequence number.
  - `CLIP_GET` returns the sequence number too, so readers can cache.
- **Change event:** `os/System/ClipboardHasChanged` keeps its name (the clipboard server posts it through `os::Event`) and gains `name` and `sequence` fields.
- **Libraries:** `os::Clipboard` in **libsyllable and libos** (`util/clipboard.cpp`, identical in both) switches from `DR_*_CLIPBOARD` to an `os::ServerLink`. The public API doesn't change, so every existing binary picks it up through `libsyllable.so.8`.
- **Appserver:** keep `DR_*_CLIPBOARD` for one release as a thin forwarder, for anything that sends the raw messages; nothing in the tree does. Then delete `clipboard.cpp`.
- **New features this makes easy:**
  - per-user clipboards, cleared at logout (`SystemLogin()` and `LoadUserConfig()`);
  - an optional history ring for a clipboard-manager Dock plugin;
  - "owner" metadata (which app copied it);
  - survival across an appserver restart;
  - and later, lazy formats (an app offers `image/png` without rendering it until someone asks).

**Data types.** The clipboard isn't text-only today, and it stays that way:
- **One copy, many representations:** `os::Clipboard::GetData()` is an `os::Message`. One copy holds one field per MIME type, so a single copy can carry several representations at once, for example:
  - `text/plain`;
  - `text/html` or rich text;
  - `image/png` plus a raw `os::Bitmap`;
  - `text/uri-list` for files;
  - an application's own type, such as `application/x-pyro-markup`.
- **The server stores opaque messages.** It never looks inside, so any type works without changes to the server.
- **What the service adds on top:**
  - **Large payloads** (images, file lists) go through a shared area rather than 32 KB fragments, so a 50 MB image copy is one atomic write. There's a configurable size cap, 256 MB by default.
  - **Type listing without the data:** `CLIP_GET_TYPES {name}` returns the MIME types present. Paste menus can enable or disable entries without fetching a large image.
  - **Promised (lazy) types:** an app can `CLIP_SET` with some types marked "promised". On `CLIP_GET` of a promised type, the server asks the owning app for it (`CLIP_RENDER {type}`) and caches the reply. If the owner has exited, the promise is dropped. This saves an app that copies a large image from encoding PNG, TIFF and a bitmap up front.
  - **Conversion on read:** if a reader asks for `image/png` and only `image/jpeg` or a raw bitmap is present, the server can convert it through the translators (`os::Translator`). The same works for text encodings. It's opt-in per request (`convert = true`), so the default stays exact.
  - **Selection and drag and drop:** besides `clipboard`, named clipboards (`primary` for the X11-style selection, `drag` for drag and drop) use the same store and types.
  - **History:** the optional history (phase 2) keeps each entry's type list, and stores only the cheaper representations of large entries, such as a thumbnail instead of the full image.

**Effort:** about 3 to 5 days for the move, tests included. Type listing, promised types and conversion are about another week (phase 2). **Risk:** low. The only behaviour change is that copy and paste work while the appserver restarts.

## 3. Phases

| Phase | Work | Size | Depends on |
| --- | --- | --- | --- |
| 1 | `clipboard_server`, `os::Clipboard` over ServerLink in both libraries, appserver forwarder | 3 to 5 days | nothing |
| 2 | Type listing, promised types, translator conversion, `primary` and `drag` clipboards, history Dock plugin | 1 to 2 weeks | phase 1 |

Phase 1 can start now; it needs neither libos nor the window manager work.

## 4. Risks

- **Old binaries:** none. `os::Clipboard`'s API doesn't change, and the appserver forwards the old `DR_*_CLIPBOARD` messages for one release.
- **Appserver as event hub:** `os/System/ClipboardHasChanged` is still posted through the appserver's event system, so change notices pause while the appserver restarts. The data itself doesn't.
- **Promised types:** a paste that waits on the owning app is bounded by a timeout (500 ms), after which the type is reported missing.
