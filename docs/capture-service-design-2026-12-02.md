# Capture service: screenshots, screen recording and markup

2026-12-02. A design, no code. It was written against the `cairo` branch with its uncommitted `servers/` and `libraries/` refactor, and the source wasn't built. It's one of three services that take work out of the appserver; the others are the [clipboard service](clipboard-service-design-2026-12-02.md) and the [window manager service](window-manager-service-design-2026-12-02.md).

**Summary:** a new init-managed server, `capture_server`, owns every screen capture. It handles screenshots of the whole screen, a region or a window, and recordings of the same, all triggered by hotkeys or through an API. It hands images to a markup editor built on libos and cairo. The appserver gains a small capture protocol so the server can stop reading the framebuffer directly. The Dock's Camera plugin becomes a thin client. Recording needs an encoder, which Syllable doesn't have today, so recording lands after screenshots and markup.

## 1. What exists today

| Piece | Where | What it does |
| --- | --- | --- |
| Print key | `servers/appserver/server/server.cpp:218` | The appserver fires the `os/System/PrintKeyWasHit` event. It carries no qualifiers and no region. |
| Screenshots | `apps/desktop/dock_plugins/Camera/Camera.cpp:480–510` | Monitors that event. It maps the framebuffer (`os::Desktop::GetFrameBuffer()`), copies it into a `BitmapImage` and saves it through the PNG translator to `~/Pictures/Screenshot-….png`. Full screen only, with no cursor, region, window, clipboard or markup. |
| Appserver screenshot code | removed 2026-12-02 | Was dead code (`screenshot.cpp`). |
| Servers | `servers/example`, libserver | `os::Server` and `os::GuiServer`, `SERVER_MAIN()`, `.service` files, init restarts, `os::ServerLink` clients, `os::ServerLog`. |
| Hotkeys | `DR_REGISTER_KEY_EVNT` (`server.cpp:837`), `Application::RegisterKeyEvent()` | Binds a key combination to a named `os::Event`. |
| Windows | `swindow.cpp:139` | Each window is an `os/Window/<id>` event, which the Dock already lists. |
| Video | `sys/media`: `screen` output, an `ffmpeg` plugin | The ffmpeg plugin is written for a 2008 FFmpeg API and **isn't built** (`media/drivers/CMakeLists.txt`). There's no video encoder in the image, and nothing plays video files either. |
| Drawing | libos `graphics::` on cairo 1.18 (Step A) | Shapes, pens, fills, text layout and PDF/PS output: what a markup editor needs. |

## 2. Goals and non-goals

**Goals**
- Capture the whole screen, a region, a window or the active window. Options: a delay, cursor on or off, and the destination (file, clipboard, editor, or all of them).
- Record the same sources to a video file, with pause and resume, a visible indicator, and a hotkey to stop.
- Mark up screenshots: arrows, boxes, ellipses, lines, freehand, text, highlighter, blur or pixelate, numbered steps, crop. Edits stay editable after saving.
- Annotate live while recording, by drawing on screen.
- One service, so the Dock, hotkeys, apps and scripts all go the same way. Excluded windows are honoured everywhere.

**Not in the first version:** audio, webcam overlay, streaming, a video editor beyond trimming, and multiple monitors. The appserver drives one screen today; the protocol in section 5 leaves room for a screen id.

## 3. Architecture

```
 hotkeys ──► appserver ──os/Capture/* events──┐
                                              ▼
 Dock plugin ─┐                       ┌──────────────────────────────────┐
 Capture app ─┼── os::ServerLink ───► │ capture_server (os::GuiServer)   │
 `capture` CLI┘   (capture protocol)  │  - Screenshot pipeline           │
                                      │  - Recorder: grab → queue →      │
                                      │    encode → mux (threads)        │
                                      │  - Region picker and recording   │
                                      │    indicator (its own windows)   │
                                      └──────┬──────────────┬────────────┘
                                             │ DR_CAPTURE_* │ files, clipboard
                                             ▼              ▼
                                         appserver     ~/Pictures/Screenshots
                                                       ~/Videos/Recordings
                                                       Capture app (markup)
```

**Pieces and where they live**

| Piece | Path | Kind |
| --- | --- | --- |
| `capture_server` | `system/sys/servers/capture/` | `os::GuiServer` on **libos**, service file `capture.service`, `/system/servers/capture_server` |
| Protocol | `system/sys/include/servers/capture/protocol.h` | Message codes and field names, like `example_protocol.h` |
| Client helper | `system/sys/include/servers/capture/capture.h` + a static `libcapture` | `os::CaptureClient` wraps the `os::ServerLink` calls |
| Capture app | `system/apps/utils/Capture/` | Markup editor and capture panel (libos, cairo) |
| `capture` CLI | `system/apps/utils/Capture/cli/` | `capture screen|region|window [--delay N] [--clipboard] [-o FILE]`, `capture record …`, `capture stop` |
| Dock plugin | `apps/desktop/dock_plugins/Camera/` | Rewritten as a client: click for a screenshot, a menu for region, window or record, and a recording indicator |
| Appserver capture API | `servers/appserver/server/` | New `DR_CAPTURE_*` messages (section 5) |

**Why a server, not a library or a Dock plugin:**
- **Recording is long-running.** It needs its own threads and must survive the Dock restarting.
- **One owner for hotkeys, excluded windows and the "recording" indicator.**
- **Init supervision comes free.** Restart on failure, logging, and per-user config (`LoadUserConfig()` for the save folder, format and hotkeys).
- **libos is the right base.** The server draws its own UI (region picker, indicator, live annotation), so it's a GuiServer on libos and cairo, the same library the appserver moves to.

## 4. Service protocol

Clients use `os::ServerLink` to `l:capture_server`. Field names follow the `example_protocol.h` style.

| Message | Fields | Reply |
| --- | --- | --- |
| `CAPTURE_SCREENSHOT` | `source` (`screen`, `region`, `window`, `active_window`, `pick`), `rect`, `window` (`os/Window/…` id), `delay_ms`, `cursor` (bool), `dest` (bitmask: file, clipboard, editor), `path` (optional), `format` (`image/png`, `image/jpeg`) | `error`, `path`, `rect` |
| `CAPTURE_RECORD_START` | `source`, `rect`, `window`, `fps` (default 15), `scale` (1.0, 0.5), `cursor`, `clicks` (show clicks), `keys` (show keystrokes), `container`, `codec`, `quality`, `path` | `error`, `id` |
| `CAPTURE_RECORD_PAUSE` / `RESUME` / `STOP` | `id` | `error`, and `path` and `duration` on STOP |
| `CAPTURE_STATUS` | – | `recording` (bool), `id`, `elapsed`, `frames`, `dropped` |
| `CAPTURE_GET_CONFIG` / `SET_CONFIG` | the user's settings | – |
| `CAPTURE_STREAM_OPEN` / `CLOSE` | `source`, `fps`, `scale`, `format` (`rgb32`, `yuv420`) | `error`, `id`, a shared-area ring of frame slots (section 9: used by the `screencapture` media add-on) |

**Events** for the Dock and apps (`os::Event`, like the appserver's):
- `os/Capture/ScreenshotTaken` (`path`)
- `os/Capture/RecordingStarted` / `Paused` / `Stopped` (`id`, `path`)
- `os/Capture/Error`

**Hotkeys**, registered by the server at login with `RegisterKeyEvent()`. The server monitors the events and replaces the old Print-key event:

| Key | Action |
| --- | --- |
| Print | Whole screen to a file |
| Shift+Print | Region (the picker) |
| Alt+Print | Active window |
| Ctrl+Print | Into the editor |
| Ctrl+Shift+Print | Start or stop recording (region picker first) |
| Ctrl+Print while recording | Pause or resume |

The appserver keeps firing `os/System/PrintKeyWasHit` for compatibility until the Camera plugin is rewritten. After that it goes away.

## 5. Appserver capture API

**Why not keep reading the framebuffer from the client:** mapping VRAM from the client, as the Camera plugin does, works for one screenshot but is wrong for the rest:
- Reading video memory is slow, and slower still under QEMU.
- It catches half-drawn frames, because it isn't synchronized with rendering.
- It can't capture a window that's covered or off screen.
- It can't leave out excluded windows.
- It has no cursor.
- Recording needs to know what changed.

**New messages** (`appserver/protocol.h`):

| Message | What it does |
| --- | --- |
| `DR_CAPTURE_SCREEN` | `rect`, `cursor`, an `area_id` shared area from the client. The appserver locks the screen (`g_cLayerGate`), copies the rectangle from its own framebuffer into the area in a known format (`CS_RGB32`), composites the cursor sprite if asked, and blacks out excluded windows. Replies when the copy is consistent. |
| `DR_CAPTURE_WINDOW` | `window`, `area_id`, `frame` (bool: include the decorator). It renders from the window's own bitmap when it's off screen or covered (the layer's `SrvBitmap` for double-buffered windows); otherwise it's a screen copy of its frame. |
| `DR_CAPTURE_DAMAGE_START` / `STOP` | Subscribes a port to the dirty rectangles the appserver already computes when redrawing. They're batched once per frame interval, so the recorder copies only what changed. |
| `DR_CAPTURE_CURSOR` | Cursor position, hotspot and sprite, so recordings can draw a highlighted cursor and clicks. |

**Excluding windows:**
- **New flag:** `WND_NO_CAPTURE`, a window flag. Its contents come out as solid black in every capture.
- **Who sets it:**
  - libos and libsyllable's password `TextView`s set it on their window while focused;
  - the login window (dlogin);
  - the capture server's own picker and indicator windows, so they never appear in the output.

The work is small and local to `server.cpp`, `swindow.cpp`, `layer.cpp` and `ddriver.cpp` (copy routine). It fits Rick's plan to pare the appserver down, because the appserver gives out pixels and damage, and all policy (formats, files, UI) lives in the capture server.

## 6. Screenshots

The pipeline:
1. **Pick the source:** for a region, show the picker; for a window, offer the `os/Window/*` list or "click a window".
2. **Wait** for the delay (with a countdown in the indicator).
3. **Capture:** `DR_CAPTURE_SCREEN` or `DR_CAPTURE_WINDOW` into a shared area.
4. **Wrap:** turn it into an `os::BitmapImage`.
5. **Deliver** to each destination:
   - **File:** `BitmapImage::Save(file, "image/png")` through the PNG translator (libpng 1.6 since 2026-12-02), with `os::MimeType` and `os::CaptureTime` attributes, and the source window's title in `os::CaptureSource`.
   - **Clipboard:** an `os::Message` with the `image/png` bytes plus a raw bitmap, so both libos and libsyllable apps can paste it.
   - **Editor:** start or message the Capture app with the image.
6. **Announce:** fire `os/Capture/ScreenshotTaken` and play the shutter sound, if on.

**Region picker:** a borderless full-screen window showing a **frozen copy** of the screen, with the selection drawn over it. A frozen copy is used because the appserver has no translucent windows, so the picker can't be transparent over live content. The frozen image is also what gets saved, so there's no second capture.

**Defaults:**
- **Save folders:** `~/Pictures/Screenshots/` and `~/Videos/Recordings/`, created with `os::Directory::Create()`.
- **File names:** `Screenshot YYYY-MM-DD HH.MM.SS.png`.

## 7. Markup

**The Capture app** is a libos application whose canvas is a `graphics::GraphicsView` on cairo.

**Document model:** a base image plus an ordered list of annotations. Each annotation records:
- `type`: arrow, line, rect, ellipse, freehand, text, highlight, blur, pixelate, step-number or crop;
- geometry in image pixels;
- style: pen colour and width, fill, font, opacity;
- a z-order.

Everything is non-destructive, with unlimited undo and redo through a command stack.

**Saving:**
- **PNG:** the flattened image is the PNG. The annotation list is stored as JSON (`os::JSON`) in an `iTXt` chunk (`pyro:markup`), which libpng 1.6 supports. Other programs show the marked-up image, and opening it in Capture makes every annotation editable again. An `os::MarkupJSON` attribute holds a copy, for searching.
- **Other formats:** export to JPEG (flattened), PDF through cairo's PDF surface, and copy to the clipboard.

**Tools:**
- select and move; crop;
- arrow (straight, curved); line; rectangle and ellipse (outline, filled);
- freehand pen; highlighter (multiply blend);
- text, with a background box option;
- blur and pixelate regions, which are applied to the flattened output so the original pixels aren't in the saved file;
- numbered step badges;
- colour picker from the image.

**Blur and pixelate are privacy tools.** The pixels under them are destroyed in the saved PNG, and the `iTXt` keeps only the region, not the original pixels. The editor warns that the unblurred original exists only until the document is closed.

**Live annotation while recording:** a hotkey (Ctrl+Shift+A) turns on a full-screen drawing layer owned by the capture server, with pen, arrow, highlighter and clear. Because it's a real window on screen, it's recorded as it is. A second press, or Escape, hands input back to the desktop. The overlay is the one window in that mode that is *not* `WND_NO_CAPTURE`.

## 8. Recording

**Pipeline:** three threads in the server, with a bounded frame queue:
1. **Grabber:** wakes at `1/fps`, takes the damage rectangles since the last frame, and copies only those (`DR_CAPTURE_SCREEN` per rectangle, or one bounding box) into a persistent frame buffer. It stamps the frame with a monotonic time, and draws the cursor and click rings into it if asked.
2. **Encoder:** converts the frame to YUV 4:2:0 and encodes it.
3. **Muxer and writer:** writes packets to the container on disk. The file is flushed on pause and finalized on stop.

**When the encoder falls behind:** frames are dropped, never queued without limit. The count is reported in `CAPTURE_STATUS` and in the indicator.

**Expected cost:** a 1920×1080 frame is about 8 MB of RGB32. At 15 fps that's roughly 120 MB/s of copying for full-frame capture, which is why damage tracking matters. Static screens then cost almost nothing. The defaults are 15 fps and full scale, with 0.5× scale and region capture as the knobs for slow machines.

**Encoder: the real gap.** Pyro has no video encoder, and can't play video files either: the media server's ffmpeg plugin isn't built and targets a 2008 API. Options:

| Option | Gives | Cost | License |
| --- | --- | --- | --- |
| **A. Port current FFmpeg** (minimal configure: native encoders `ffv1`, `mjpeg`, `mpeg4`; decoders for playback; muxers `matroska`, `webm`, `mp4`, `avi`; no network) | Recording **and** playback, by rewriting `media/drivers/ffmpeg` against the modern API | Large port: GCC 9.5.0, Meson-free (its own configure), POSIX threads (mutexes and conditions only; can build `--disable-pthreads` first) | LGPL 2.1+ when built without GPL parts (no x264) |
| B. libvpx (VP8/VP9) + libwebm (muxer) | WebM recording only | Medium; VP8 encoding is CPU-heavy on old machines | BSD |
| C. MJPEG in AVI, using the libjpeg we already have | Recording only, playable elsewhere | Small, but large files | IJG/BSD |

**Recommendation: A.** It fixes recording and video playback together, and every other app benefits. Record as FFV1 or MJPEG in Matroska by default: cheap on the CPU, lossless or near it. Offer "Convert to WebM/MP4" afterwards (VP8 through libvpx once that's ported, or MPEG-4 Part 2 natively). Option C is the fallback if A slips.

**Recording indicator:**
- **Dock plugin:** the Camera plugin turns red with the elapsed time, and its menu has Pause, Stop and Annotate.
- **Region outline:** for a region recording, a thin outline window (`WND_NO_CAPTURE`) marks it.
- **Always visible:** the indicator can't be turned off while recording.

**After stopping:** the Capture app opens the recording with trim (start and end) and "Export as…". Cutting, joining and captions are later work.

## 9. The screen as a media capture device

The capture server also exposes the screen to the **media framework** (libmedia), as a capture device any media program can open: MediaConverter, a future screen-sharing or video-call app, or a streaming tool. They get the screen the same way they get a sound card's line-in, with no capture code of their own.

**The device:**
- **Add-on:** a libmedia add-on `screencapture` (`system/sys/media/drivers/screencapture/`), next to the existing `screen` *output*. Its `os::MediaInput` reports a new physical type `MEDIA_PHY_SCREEN_IN = 0x02000402`, next to `MEDIA_PHY_SCREEN_OUT` (`include/os/media/format.h:77`).
- **Identifiers:** `screen:0` (the whole screen), `screen:0/region?x,y,w,h`, `window:<os/Window id>`. `FileNameRequired()` is false. `GetConfigurationView()` returns a source picker (screen, region, window) and fps and scale controls.
- **One video stream:** `MEDIA_TYPE_VIDEO`, raw RGB32 or YUV 4:2:0 (whichever the reader asks for), with the frame size and rate. `ReadPacket()` returns one frame per packet, with its capture timestamp. `StreamBased()` is true.

**How it gets frames:**
- **Source:** the add-on is a client of the capture server, not of the appserver. It sends `CAPTURE_STREAM_OPEN {source, fps, scale, format}`. The server runs its grabber (section 8: damage tracking, cursor, excluded windows) and writes frames into a ring of shared-area slots.
- **Delivery:** the add-on reads a slot per `ReadPacket()` and frees it in `FreePacket()`.
- **Exclusive with recording:** only one grabber runs for a given source, so a recording and a media reader of the same source share frames.
- **Indicator:** the recording indicator is shown for media readers too, so the screen is never captured silently.

**Audio:** the same pattern gives a system-audio *loopback* input, `MEDIA_PHY_SOUNDCARD_LOOPBACK_IN`, from the media server's mixer. Recordings with sound, and any app that wants "what you hear", use it with the microphone's existing input.

**The recorder becomes a libmedia pipeline:** with the device in place, the capture server's recorder (section 8) can be built as a standard media stage: `screencapture` input → video codec → muxing output (the rewritten ffmpeg add-on), plus a loopback or mic input → audio codec. The capture server then only manages sessions, the UI and files. Other media apps can build the same pipeline themselves.

## 10. Configuration

Per user, through `LoadUserConfig()` / `SaveUserConfig()` (`~/Settings/Capture` as `os::Settings`, JSON):
- **Where and what:** save folders, file name pattern, image format, default destination(s);
- **Capture behaviour:** cursor on or off, shutter sound, delay presets;
- **Recording:** fps, scale, container and codec, show clicks and keys;
- **Hotkeys.**

## 11. Phases

1. **Service and screenshots**
   - `capture_server` with screen, region and window screenshots, the hotkeys, the clipboard, the `capture` CLI, and the Camera plugin as a client.
   - It still reads the framebuffer the old way, so it doesn't wait for phase 3.
   - Window capture uses screen coordinates from the window events.
2. **Markup editor:** the Capture app with the tools, PNG with `iTXt`, and export. Needs libos building, which means the theme work-in-progress fixed first.
3. **Appserver capture API:** `DR_CAPTURE_*`, `WND_NO_CAPTURE` (and its use for password fields and login), cursor and damage. Phase 1 switches to it.
4. **FFmpeg port and recording:** the port, the rewritten media plugin (playback), the recorder, the indicator and trim.
5. **Screen capture device:** the `screencapture` libmedia add-on, `CAPTURE_STREAM_OPEN`, and the recorder rebuilt as a libmedia stage. It needs phase 3 (damage and cursor) and phase 4's media add-on.
6. **Later:** live annotation, system-audio loopback and recording with sound, WebM/MP4 export through libvpx, more than one screen.

Phases 1 and 3 can overlap. Phase 4 is the long pole and can start as soon as anyone is free: it doesn't depend on the others.

## 12. Open questions

- **Owner of the shared areas:** server or client? The proposal is that the server makes one per capture and passes it to the appserver, which is the same pattern as `BitmapImage`'s shared bitmaps.
- **Screenshots before login:** should the capture server run before login, for login-screen screenshots? It's off by default, and when on, only to a system folder.
- **Old Print event:** keep `os/System/PrintKeyWasHit` permanently for third-party tools, or remove it once Camera is rewritten?
- **Recording format:** is FFV1 in Matroska acceptable as the default, given the file size, or should MJPEG be the default because more players handle it?
