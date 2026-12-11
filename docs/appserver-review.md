# Syllable appserver review: what's left

The review was written in Nov 2026 against `main` (b16c2936). It was pruned on
6 Dec 2026 to the work that is still open on `cairo`. The full review (how
occlusion, the registrar, decorators and cursors work) is in git history
before this change.

Path shorthands:
- `server/` = `system/sys/servers/appserver/server/`
- `decorators/` = `system/sys/servers/appserver/drivers/decorators/`
- `registrar/` = `system/sys/servers/registrar/`

## Done since the review

Removed from this doc: the input server and the appserver bridge (#82), the
Num Lock and Super key work, the QEMU video driver (`drivers/video/bochs`),
system-memory backbuffers for every driver, compositing with antialiased
and translucent window edges, shaped windows in mode B, the `os::Region`
shape API and `Window::SetCornerRadius()`, modal windows (`WND_MODAL`,
328a7033), themed SVG cursors with named cursor ids inside the server
(f48fc2a1), SVG title bar buttons in the Pyro decorator (c5e64de3), and the
dead `keyb_thread`.

## 1. Bugs found by reading

Items 2, 3, 4 (`0700`), 6 and 7 (the sprite loop) were checked on 6 Dec and are still there; the rest weren't rechecked.

1. **`WND_FRONTMOST` and `WND_SEND_WINDOWS_CHANGED` do nothing.** They are
   defined in `gui/window.h` but have no server code.
2. **Per-desktop backdrops aren't stored.** `set_desktop_config()` ignores
   `cBackDropPath` (`server/desktop.cpp`), so `get_desktop_config()` always
   returns an empty path.
3. **`DR_SET_DESKTOP` can crash the appserver** during a window drag or a
   titlebar click. A 2006 comment admits this (`server/server.cpp`, the
   `DR_SET_DESKTOP` case). The Dock and the switcher use this path.
4. **Registrar:**
   - `Login()` has no `return` after its error reply, and it carries on with
     missing fields (`registrar/registrar.cpp`, `Registrar::Login`).
   - `mkdir( zPath, 700 )` is decimal, so it should be `0700` (`:117`).
   - `ProcessKilled()` loops over `m_cUsers` and `m_cClients` while
     `Logout()` erases from them.
   - The database saves only on logout, so a crash loses changes.
5. **Screenshot code isn't built.** `screenshot.cpp` isn't in `SOURCES`.
   Print Screen only posts `os/System/PrintKeyWasHit`; the Dock's Camera
   plugin acts on it. The replacement is `capture-service-design-2026-12-02.md`.
6. **`SrvBitmap` allocates with `calloc()` but frees with `delete[]`**
   (`server/bitmap.cpp:74`, `:94`). Every system-memory backbuffer now takes
   this path.
7. **Cursors:**
   - The four hardware cursor methods in `server/ddriver.h` (`SetCursorBitmap`,
     `MouseOn`, `MouseOff`, `SetMousePos`) aren't virtual, so no driver's
     hardware cursor has ever run.
   - `SrvSprite::MoveBy()` loops forever when sprites are hidden:
     `for( uint i = s_cInstances.size() - 1; i >= 0; --i )`
     (`server/sprite.cpp:487`). Change it to `int i`.
   - `MPTR_CMAP8` turns values above 3 transparent. Either document it as
     2-bit or map through the real palette.
   - `MouseOff()` calls the base `MouseOn()` in the unbuilt Radeon and Mach64
     cursor code. Fix it if those drivers are revived.

## 2. Cursors: the rest of the upgrade

The theme cursors and the named ids exist inside the server
(`server/cursors.h`). Still to do:

1. **Named cursors for apps.** `Application::PushCursor( cursor_id )`, sent as
   `WR_PUSH_CURSOR` with an `"id"` field and no image, so `TextView`,
   `Splitter` and apps stop shipping bitmaps. Keep the image form for custom
   cursors and raise its 64×64 limit (`server/sapplication.cpp:1106`) to 256.
2. **Per-view cursors.** `View::SetCursor( cursor_id )` /
   `SetCursor( const Bitmap*, hotspot )`, stored on the server `Layer`. When
   the mouse moves, the server picks the cursor of the deepest layer under the
   pointer (the same walk that produces `MOUSE_ENTERED`/`EXITED`). This
   removes the push/pop leaks and the global cross-app stack. Keep
   `PushCursor()` as an override for drags and busy states.
3. **Cursor size and HiDPI.** A "Cursor size" setting in `AppserverConfig`
   and `prefs/Mouse`; rasterise the SVG at `nominal size × scale ×
   cursor_size`, and scale the hot spot with it.
4. **Animated cursors.** Frames plus delays, driven from a cursor timer on the
   input thread. The users are `CURSOR_WAIT` and a progress cursor; later,
   show it automatically over a window whose app hasn't answered for about
   2 seconds.
5. **Hardware cursors (per driver, later).** After the virtual fix above, add
   `virtual bool CanShowHWCursor( const ServerCursor&, int w, int h )`, and
   use it only where the hardware handles ARGB (VMware's alpha cursor,
   Radeon's ARGB cursor). Fall back to the sprite above the hardware limit.
   QEMU's `bochs-display` has no hardware cursor, so the sprite stays the
   default there.

## 3. Shake to enlarge (macOS "shake mouse pointer to locate")

Not started. It belongs in the appserver: it owns the sprite, and the
detector wants screen-space motion after acceleration.

**Detection.** A `ShakeDetector` fed from the `M_MOUSE_MOVED` path with the
accelerated delta and the timestamp:
- Keep the last ~600 ms of `(time, dx, dy)` in a ring buffer.
- Count reversals on the dominant axis, ignoring strokes under ~40 device px
  (scaled by the HiDPI factor).
- Shaking = at least 4 reversals within 600 ms, path length / net
  displacement > 4, and average speed above about 1500 px/s.
- Don't trigger while a button is held, so drags and text selection are safe.
- Output: a target scale, stepping up with each extra reversal, capped at
  about 4×.

**Drawing.** Keep the source cursor unscaled and add
`DisplayDriver::SetCursorScale( float )`, which re-rasterises the theme SVG
at the new size (no blocky stretching now that cursors are SVG) and scales
the hot spot so the tip stays put. Cache each step (every 0.25×). Run the
animation on the input thread under `g_cLayerGate.Close()`: grow with an
ease-out over ~150 ms, hold while shaking plus ~400 ms, shrink with an
ease-in-out over ~400 ms, and snap back on a button press.

**Settings.** `cursor_shake_to_locate` (bool, default on) in
`AppserverConfig`, carried in `DR_GET/SET_MOUSE_CFG`, with a checkbox in
`prefs/Mouse`.

## 4. Decorators

- **Title bar app icon.** The server stores the window icon
  (`SrvWindow::GetIcon()`, set by `WR_SET_ICON`). Add
  `virtual void SetIcon( SrvBitmap* )` to `WindowDecorator`, call it from
  `WR_SET_ICON` and `ReplaceDecorator()`, redraw the frame, and bump
  `WNDDECORATOR_APIVERSION` to 8 (all decorators must be rebuilt).
- **The other decorators** (Winter, Blue, amiga and the rest) still use
  compiled-in pixmaps. Port the ones worth keeping
  to theme SVGs the way the Pyro decorator does, or drop them.
- **Isolate decorators.** They run in the server and any bug kills the GUI.

## 5. Bigger directions

- **Shadows and animation** on top of the compositor (a shadow is a wider
  blended ring around the window).
- **Visibility messages.** Telling apps they're fully covered would save work
  in video and animation.
- **Move the registrar to `os::Event`** and remove the name-matching lists in
  `CloseWindows()`.
- **Fonts.** A font *management* service (install, enable, metadata, then
  `DR_RESCAN_FONTS`) with rendering kept in the appserver. A full split with a
  shared-memory glyph cache is only worth it to isolate FreeType crashes. The
  `cairo` branch has two text paths (Pango/fontconfig and `FontServer`), so a
  font service has to cover both.
- **Window management, clipboard and capture** move out of the appserver as
  services: see `window-manager-service-design-2026-12-02.md`,
  `clipboard-service-design-2026-12-02.md` and
  `capture-service-design-2026-12-02.md`.
