# Window manager service: moving window management out of the appserver

2026-12-02. An evaluation and design, no code. It was read from the `cairo` branch with its uncommitted `servers/` and `libraries/` refactor (`system/sys/servers/appserver/server/`), and the source wasn't built. Companions, the other services that take work out of the appserver: [clipboard service](clipboard-service-design-2026-12-02.md) and [capture service](capture-service-design-2026-12-02.md).

**Summary:** window management splits cleanly into mechanism and policy.
- **Mechanism stays in the appserver:** layers, clipping, stacking, decorator drawing, input routing and executing a move or resize.
- **Policy moves to a `window_manager` service:** the Alt+Tab switcher, workspace switching, placement, minimize/restore, focus and raise rules, window hotkeys, and the new Exposé-style overview.
- **The appserver already has most of the hooks this needs:** per-window events, remote `WR_ACTIVATE` and `WR_MINIMIZE`, registered key events that override its built-in shortcuts, and per-window backbuffers.
- **What's missing:** a privileged control protocol, and a way to get window thumbnails out.
- **Don't** move decorators or interactive move and resize out of process. It would add a round trip to every frame of a drag, as X11 does, for no benefit.

## 1. What's in the appserver today

| Concern | Code | Size | Notes |
| --- | --- | --- | --- |
| Alt+Tab switcher | `winselect.cpp` (368), driven from `AppServer::SendKeyCode` (`server.cpp:389–445`) | about 450 | Draws window thumbnails from `Layer::m_pcBackbuffer` when a window has one (`winselect.cpp:223`). |
| Window hotkeys | `server.cpp:302–450` | about 150 | Ctrl+Alt+Del reboot, Alt+W close window, Alt+Q quit app, Ctrl+Alt+F-keys workspaces, Alt+Tab. **Registered key events are checked first** (`server.cpp:308–316`), so another program can already override them. |
| Workspaces ("desktops") | `desktop.cpp` (894): `set_desktop`, focus stack, `add/remove_window_to_desktop`, screen mode per desktop | about 900 | Mixes policy (which window gets focus after a switch) with mechanism (screen modes, layer lists). |
| Focus and raise | `swindow.cpp:528` `MakeFocus`, mouse-down focus and "popup selected windows" at `:1255–1290`, `set_active_window` | inline | Click-to-focus, raise on double-click or Ctrl+click, or always if the pref is set. |
| Minimize | `SrvWindow::SetMinimized`, `WR_MINIMIZE` (`swindow.cpp:1816`) | inline | Hides the window; the Dock shows it. |
| Window list for others | `SrvWindow::PostEvent` (`swindow.cpp:149`): an `os/Window/<id>` event with application, title, desktop mask, flags, visible, minimized and icon | – | The Dock lists windows from these, and sends `WR_ACTIVATE`/`WR_MINIMIZE` back. **This is already a remote window-management API**, just a small one. |
| Decorators and move/resize | `wndborder.cpp` (1079), `windowdecorator.cpp`, decorator add-ons | about 1500 | Hit testing, drag loops, size limits and alignment, synchronous with rendering. |
| Backbuffers | `toplayer.cpp:45–160`, `Layer::m_pcBackbuffer` | – | Per-window offscreen copies (Arno Klenke's work). This is what makes thumbnails of covered windows possible. |

## 2. Design

### 2.1 The split

| Stays in the appserver (mechanism) | Moves to `window_manager` (policy) |
| --- | --- |
| Layers, clipping, z-order list, rendering, backbuffers | **Overview (Exposé):** all windows scaled and arranged; click to pick; per workspace or all |
| Decorators (in-process add-ons) and their hit testing | **Alt+Tab switcher** (replaces `winselect.cpp`) |
| Interactive move and resize loops (`WndBorder::MouseMoved`) | **Window hotkeys:** close, quit app, workspaces, overview, snap, minimize, maximize |
| Input routing to the focused window | **Focus policy:** click-to-focus or focus-follows-mouse, raise-on-click, and what gets focus after close or minimize or a workspace switch |
| Executing focus, raise, lower, minimize, move, resize and set-workspace | **Placement** of new windows (cascade, centre, remember per app); **snapping and tiling** (halves, quarters, maximize-to-work-area) |
| A **fallback built-in policy** when no window manager is running (today's behaviour) | Minimize/restore and overview **animations** (drawn in the window manager's own window) |
| Screen modes per workspace | Hot corners, workspace overview, per-app rules |

**Why decorators and drags stay:** they run on every mouse move during a drag and must stay in step with clipping and repaint. Out of process (the X11 model), each frame of a drag becomes an IPC round trip plus a race with the app's repaint. The window manager instead gets *events* (move started and ended) and can *veto or adjust* the final frame (snapping) with one message at the end.

### 2.2 Protocol

The appserver accepts **one** window-manager connection. It's the server that sends `DR_WM_REGISTER` first, checked against its init service name, and a second registration is refused. It lives in `appserver/protocol.h`, next to the `DR_` messages.

**Window manager → appserver (commands):**
- `DR_WM_REGISTER {capabilities}`: from now on the appserver defers the listed policies (`switcher`, `hotkeys`, `focus`, `placement`, `minimize`) to the window manager. Anything not listed keeps the built-in behaviour.
- `DR_WM_ACTIVATE`, `DR_WM_RAISE`, `DR_WM_LOWER`, `DR_WM_MINIMIZE`, `DR_WM_RESTORE`, `DR_WM_CLOSE` (sends `M_QUIT`), all taking `{window}`.
- `DR_WM_SET_FRAME {window, frame}` (honours size limits and alignment); `DR_WM_SET_WORKSPACE {window, mask}`; `DR_WM_SWITCH_WORKSPACE {n}`.
- `DR_WM_GRAB_KEY {key, event}`: like `RegisterKeyEvent`, but owned by the window manager and dropped if it exits. This replaces the hard-coded shortcuts in `server.cpp`.
- `DR_WM_THUMBNAIL {window, area, size}`: the window's backbuffer scaled into a shared area. It also turns on `m_pcBackbuffer` for windows that don't have one while an overview is open, and can follow up with damage notices so the overview stays live.
- `DR_WM_WORK_AREA {rect}`: the maximize area (the Dock's edge). Today that's `set_desktop_max_window_frame`.

**Appserver → window manager (events, on its port):**
- `WM_WINDOW_ADDED` / `REMOVED` / `CHANGED`: the same fields as today's `os/Window/` event, plus frame, app id, workspace, and whether it's modal or a popup.
- `WM_FOCUS_CHANGED`, `WM_STACK_CHANGED`, `WM_WORKSPACE_CHANGED`.
- `WM_MOVE_STARTED` / `WM_MOVE_ENDED {window, frame}`: the reply to `ENDED` may carry an adjusted frame (snapping), with a 50 ms timeout. After that the frame stays as dropped.
- `WM_MAP_REQUEST {window, frame}`: a new window wants to show. The window manager answers with a frame and workspace (placement). Same 50 ms timeout, then the appserver shows it as requested.
- `WM_CLICK {window, qualifiers}`: for the focus policy. The appserver focuses and raises per the built-in rule unless the window manager registered `focus`; then it waits for the window manager's `ACTIVATE`/`RAISE`, with the same timeout and fallback.

**How the timeouts and fallback work:** every place the appserver waits on the window manager is bounded. If the window manager hangs or crashes, the appserver reverts to built-in policy for that action, logs it, and init restarts the window manager (`restart = always`). The desktop never locks up on a dead window manager.

### 2.3 The overview (Exposé)

1. **Open:** a hotkey (F3 or Super), a hot corner, or the Dock sends `WM_OVERVIEW`.
2. **Capture:** the window manager opens one full-screen, borderless, topmost window of its own. It asks `DR_WM_THUMBNAIL` for every window on the workspace, or all of them.
3. **Draw:** it lays them out (a grid that keeps aspect ratios, or "spread" from their real positions). It animates from real frames to the grid by drawing scaled bitmaps itself with cairo through libos. **No compositor needed:** all the motion happens inside its one window.
4. **Live updates:** damage notices refresh the thumbnails. Typing filters by title. Arrows and Enter pick a window, Escape cancels. Dragging a thumbnail onto a workspace strip moves the window there.
5. **Close:** the window manager sends `DR_WM_ACTIVATE` and closes its window. Backbuffers it forced on are released, so the memory cost lasts only while the overview is open.

**Cost:** a 1920×1080 RGB32 backbuffer is 8 MB per window, so 20 windows is 160 MB for as long as the overview is open. Thumbnails can be taken at a quarter size (`size` in `DR_WM_THUMBNAIL`), so the window manager holds about 0.5 MB per window, and the full backbuffers are freed right after the snapshot. Live refresh then only re-scales damaged areas.

The capture service (`capture-service-design-2026-12-02.md`) wants the same appserver pieces: window thumbnails from backbuffers, damage notices and excluded windows. Build them once as `DR_CAPTURE_*` / `DR_WM_THUMBNAIL` over one implementation.

### 2.4 Where things go

| Piece | Path |
| --- | --- |
| `window_manager` | `system/sys/servers/window_manager/`: an `os::GuiServer` on **libos**, with `window_manager.service` (`restart = always`, before the Dock) |
| Protocol | `include/os/appserver/protocol.h` (`DR_WM_*`) and `include/servers/window_manager/protocol.h` (`WM_*` events, and messages from the Dock or settings) |
| Settings | Preferences, as a "Windows" panel: focus policy, placement, snapping, hot corners, hotkeys. Per user, through `LoadUserConfig()`. |
| Removed from the appserver | `winselect.cpp`, the hotkey block in `server.cpp:318–450` (Ctrl+Alt+Del stays as an appserver failsafe), and placement and focus policy in `desktop.cpp`/`swindow.cpp`, which move behind the fallback |

### 2.5 Coordination with other work

- **Input server and shortcuts:** the "move appserver shortcuts to a filter" assessment (thread of 2026-11-29) overlaps with the hotkey part. A key grab can live in the input server as a filter, or in the appserver as `DR_WM_GRAB_KEY`. Pick one. My suggestion is to keep grabs in the appserver, because it knows which window has focus and can deliver grabs atomically with focus changes. The input server can stay device-level.
- **Dock:** it keeps using the `os/Window/` events, but its Activate and Minimize go through the window manager when one is running. That way placement and focus rules apply the same from the Dock, the switcher and the overview.
- **libos:** the window manager, the overview and the capture service all need libos, so the theme work-in-progress has to be fixed first.

## 3. Phases

| Phase | Work | Size | Depends on |
| --- | --- | --- | --- |
| 1 | Appserver: `DR_WM_*` commands, `WM_*` events, registration, timeouts and fallback; `window_manager` skeleton that takes over hotkeys and the Alt+Tab switcher; delete `winselect.cpp` | 2 to 3 weeks | libos builds |
| 2 | `DR_WM_THUMBNAIL` plus damage notices (shared with the capture service); the overview | 1 to 2 weeks | phase 1 |
| 3 | Placement, snapping and tiling, focus policies, hot corners, workspace overview, the Preferences panel | 2 weeks | phase 1 |

Phase 1 is where the appserver actually gets smaller (`winselect.cpp`, the hotkey block, focus and placement rules), which fits the pare-down.

## 4. Risks

- **Focus and stacking races:** the appserver must stay authoritative for the actual state, while the window manager only *requests* changes. Events carry a sequence number so the window manager can ignore stale ones.
- **Latency:** placement and snapping wait on the window manager, at most 50 ms, with the built-in behaviour as fallback. Focus-on-click must not wait visibly. The default is that the appserver focuses at once and the window manager can override afterwards.
- **Old binaries:** none of this changes the window API apps use (`os::Window`, `WR_*`). Only the Dock and Preferences change.
- **Security:** only the registered window manager may send `DR_WM_*`. The first sender wins, it's checked against init's service and team, and the registration is dropped when its port dies.
- **Memory:** overview thumbnails, covered in 2.3.

## 5. Open questions

- **"Exposé style" scope:** do you also want "show desktop" (move all windows aside) and app-only overview (one app's windows), or only the all-windows overview?
- **Focus-follows-mouse:** keep click-to-focus as the only default, or offer focus-follows-mouse as a setting?
- **Ctrl+Alt+Del:** should reboot stay a hard-coded appserver failsafe (my suggestion), or move too?
