# Progress

## Phase 0: Repository audit, toolchain and risk decisions ✅ COMPLETE (2026-12-12)

Verified at `b703193`. Evidence in `TESTING.md`. Summary: VS 2026 / MSVC 14.52, Qt 6.12.1 `msvc2022_64`,
vcpkg baseline `db20020a`, presets `windows-debug` and `windows-release`, ADR-001 to ADR-008.

Owner actions: Qt installed to `H:\Qt` with `Qt6_ROOT` set; VS configure restored GoogleTest.

---

## Phase 1: Application shell and core foundations ✅ COMPLETE (2026-12-12), 2 manual checks pending

- **Environment:** as Phase 0, plus spdlog 1.17.0 and fmt 12.2.1 (owner reconfigured both presets in VS).
- **Implemented:**
  - `studio_core`: `Duration`, `TimePoint<Domain>` (Timeline/Source/Capture), half-open `TimeRange`, `FrameRate`,
    frame and sample indexing on a flick timebase (ADR-006a); `formatTimecode`; `Uuid`/`Id<Tag>`; `Result<T>`/`Error`;
    `CancellationSource`/`Token`; `Command`/`CommandHistory` (bounded, clean tracking); `MarkerSet` with
    add/remove commands.
  - `studio_editor`: `EditorSession` (frame-snapped playhead, markers, selection, undo/redo, signals).
  - `studio_ui`:
    - Main window with dockable Media Bin, Preview (painted canvas), Timeline and Inspector.
    - Custom-painted timeline: adaptive ruler, zoom, scroll, scrubbing, markers.
    - Menus with 26 shortcuts. Planned features (projects, recording, import, playback) are visibly disabled with "Planned: Phase N" tooltips.
    - Preferences dialog: theme, layout restore, verbose logging.
    - Keyboard Shortcuts dialog, generated from the live actions. Diagnostics dialog, including DPI per screen.
    - Original Fusion-based dark and light themes that follow the Windows setting live.
    - Window layout persistence with Reset. Unsaved-changes prompt on exit.
  - `studio_logging`: spdlog rotating file log plus debugger output, with Qt messages routed into it.
  - UTF-8 process manifest for all executables (ADR-009).
- **Commands executed:** `scripts\build.ps1` for both presets; the UI test with screenshots at 4 scale factors; launch and close of the Release app.
- **Automated results:** Debug 39/39, Release 39/39 CTest entries (37 GoogleTest cases plus 2 Qt Test executables with 12 functions).
- **Performance:** not measured (no media pipeline yet).
- **Pending manual validation (owner):**
  1. Change the Windows display scale to 100%, 150% and 200% (Settings → System → Display → Scale) with
     StudioApp open. Check that no menus, panels or dialogs are clipped and the text stays sharp.
  2. A keyboard-only pass: menus with Alt, dialogs with Tab and Esc, timeline navigation with ← → Home End M Del, Ctrl+Z/Y.
- **Known limitations:**
  - Markers are not saved yet; project files come in Phase 6.
  - The preview is a painted placeholder until Phase 2.
  - Playback is disabled.
  - Logging is synchronous, so it is not for audio callbacks (async sink later).
  - The UI tests briefly show a window on the desktop.

---

## Active phase: 2 — Media and GPU proof (in progress, started 2026-12-12)

### Done so far

- **FFmpeg 9.1#3 added** (vcpkg, `default-features: false`, features avcodec, avformat, swresample, swscale,
  nvcodec, qsv, amf, zlib; LGPL, no gpl/nonfree/network). See ADR-004 and `DEPENDENCIES.md`.
- **Owner actions:**
  - Set `VCPKG_DOWNLOADS=H:\vcpkg\downloads` and `VCPKG_DEFAULT_BINARY_CACHE=H:\vcpkg\archives`.
  - Reconfigured both presets in VS.
- **windows-debug** compiled FFmpeg in 19 min. The first attempt failed with `Device or resource busy`, probably an antivirus lock; the retry succeeded.
- **windows-release** first failed with `zlib not found using pkg-config`, probably because both presets configured at the same time. It then restored FFmpeg from the H: cache in about 1 s.
- **Libraries checked:** avcodec-63, avformat-63, avutil-61, swresample-7, swscale-10 and libvpl are installed (Release and Debug).
- **`scripts\build.ps1`** now loads the vcpkg cache and Qt variables from the user scope, so terminal builds don't write to C:.
- **Evidence:** `scripts\build.ps1` passed 39/39 for Debug and Release after adding FFmpeg (before any FFmpeg code).
- **`studio_media` module (new, no Qt):**
  - `probeMedia(path, cancel)` returns the container, duration and every stream (codec, size, pixel format, exact frame rate, sample rate, channels, cover-art flag) as `core::Result`.
  - RAII owners for every FFmpeg object (`src/media/src/Ffmpeg.h`).
  - Error mapping to NotFound, Unsupported, IoError and Cancelled. Cancellation goes through FFmpeg's interrupt callback. UTF-8 paths are supported.
  - `ffmpegBuildInfo()` / `isLgplBuild()` read the license and configure flags at runtime.
  - `writeTestPattern()` writes a moving-bar video plus sine-tone file with FFmpeg's built-in MPEG-4 and AAC encoders. Fixtures are generated during tests, never committed. It never leaves a partial file behind.
- **Help → Diagnostics** now shows the FFmpeg version, license and compiled-in hardware support.
- **Evidence (2026-12-12):**
  - Debug and Release: **50/50** CTest (37 core, 11 media, 2 Qt executables), no compiler warnings.
  - The runtime check reports `LGPL version 2.1 or later`, with no `--enable-gpl`, `--enable-nonfree` or `--enable-version3`. d3d11va, mediafoundation, nvenc, nvdec, libvpl, amf and zlib are all enabled.
  - The Release app launches and exits with code 0. The FFmpeg DLLs are deployed next to it.
- **Follow-up from the probe slice:** FFmpeg printed its own log lines to stderr. Fixed in the decode slice below.
- **Decode slice (done 2026-12-12):**
  - `VideoReader` and `AudioReader` (`studio/media/Readers.h`). Each owns its own demuxer and decoder (private `StreamDecoder`) and discards the other streams.
  - Times are `SourceTime` flicks relative to the container start, so video and audio from one file line up.
  - Video:
    - `next()` returns frames in order.
    - `frameAt(t)` is frame-accurate. It seeks to the keyframe at or before `t` and decodes forward. Small forward steps (≤ 2 s) decode without seeking, and the last returned frame is cached.
    - Frames are converted to BGRA with the new `sws_scale_frame` API, which takes the colour properties from each frame. Optional output size.
  - Audio: swresample to interleaved float at any rate and channel count. `seek(t)` trims so the next block starts exactly at `t`.
  - Damaged packets are skipped and counted. Exceptions from absurd timestamps become `Internal` errors.
  - `routeFfmpegLog()` and `setFfmpegLogVerbose()`. The app sends FFmpeg messages through Qt's handler into the spdlog file, with level following Preferences → verbose logging.
- **Decode evidence:**
  - Debug and Release: **62/62** CTest (37 core, 23 media, 2 Qt), no compiler warnings. The Release app launches and exits with code 0.
  - Sequential decode of 30 frames: every timestamp is exact and every picture shows the expected frame. The moving bar's position encodes the frame number, and the test reads it back.
  - Random-order `frameAt()` on a 90-frame file: all 108 targets (54 frame starts and 54 mid-frame times, including keyframe boundaries 29/30/31 and the last frame) return the right frame by timestamp and by picture content.
  - 60 forward steps used at most one container seek.
  - A past-the-end request gives NotFound, and the reader recovers afterwards.
  - The AAC round trip returns exactly **48000** samples for 1 s at 48 kHz. Zero-crossing rates show 440 Hz and 880 Hz within 3%.
  - Resampling to 44.1 kHz mono works. After an audio seek, the first sample is exactly at the target, for 5 targets.
  - **Memory:** 300 random video and audio seeks after warm-up showed private memory growth of **0 MiB** (30684 KiB before and after; 168 container seeks).
  - The first run of a freshly built test exe took about 7 s once (antivirus scan of the new binaries). Repeat runs take about 0.1 s.
- **Not yet:** hardware decode (D3D11VA, NVDEC, QSV). Only software decode exists so far.

### Scope (from the plan)

- [x] Choose the FFmpeg build source (vcpkg `ffmpeg` port with explicit LGPL features, ADR-004). The runtime license check is in `FfmpegBuild.IsLgplWithChosenFeatures`.
- [x] Probe and decode via the FFmpeg libraries with RAII ownership and cancellation (software decode; hardware decode later)
- [x] Bounded decode queue; audio-clock-driven playback (WASAPI output). Lip-sync on real files: PENDING MANUAL VALIDATION
- [~] D3D11 swap chain in a native child HWND inside Qt (ADR-002 spike). Done and tested: presenting, resize, physical-pixel sizing at 125%, HWND recreation. PENDING MANUAL VALIDATION: live DPI change, minimize/occlusion, docking around the preview. Fullscreen is not built yet
- [ ] Test transform and text overlay through the same renderer offscreen and in the preview
- [ ] Encode a short rendered fixture through an available encoder; capability discovery with runtime init checks
- [~] Hybrid GPU check (Intel UHD 630 + GTX 1650): adapter order recorded, preview runs on the UHD 630 (`PERFORMANCE.md`). Transfer cost to NVENC is measured with encode

### Exit criteria

Playback and seeking work for a small fixture set. Preview and export frames agree within defined
tolerances. Resource usage stays bounded during repeated seeks. The memory part is met for the decoders (see the evidence above).

### Import and GPU preview slice (done 2026-12-12)

- **`studio_render`** (new, no Qt; D3D11, DXGI and d3dcompiler from the Windows SDK):
  - `enumerateAdapters(preference)`.
  - `Renderer`: a device on the Windows-preferred adapter, falling back to WARP. HLSL is compiled at start-up. BGRA picture upload. Letterboxed draw.
  - `renderToMemory()` for offscreen output, using the same shaders.
  - `SwapChainView` (flip model).
- **`media::AsyncFrameReader`**: a decode thread with "latest request wins" (at most 1 waiting request), so the backlog is bounded while scrubbing.
- **UI:**
  - **File > Import Media (Ctrl+I)** and the **Media Bin** "Import Media…" button are now **enabled**. Several files can be picked at once. Each is probed on a worker thread (`QThreadPool`, waited for on close).
  - The Media Bin lists each file with its length, size, fps and audio format; the tooltip lists every stream.
  - Selecting a file makes it the preview source. Audio-only files show an "Audio only" message.
  - Errors show in the status bar with a plain reason and go to the log.
  - `PreviewWidget` hosts the D3D `VideoSurface`, or a painted placeholder page for messages.
  - The timeline length comes from the file and is drawn as a bar with the file name. Scrubbing or stepping the playhead shows the real frame.
  - Help > Diagnostics lists the GPU adapters, the high-performance GPU and the preview renderer.
- **Not saved yet:** the Media Bin and the preview source live for the session only. Projects come in Phase 6, and there are no clips or editing yet.
- **Evidence (2026-12-12):**
  - Debug and Release: **68/68** CTest (37 core, 24 media, 5 render, 2 Qt executables; the UI suite now has 15 functions), no compiler warnings.
  - The UI test imports a generated MP4 through `MainWindow`. It checks the Media Bin entry, the 1 s length, and the content end at frame 29. It scrubs to frames 15, 3, 29, 0 and 22 and confirms each frame drawn through D3D. Past the end it shows nothing, and it recovers afterwards.
  - The swap chain is 908x475 physical pixels at 1.25 scaling, and the window resize test keeps presenting.
  - Importing a non-media file and a missing file both fail cleanly with nothing added.
  - The render pixel test checks green letterbox bars and red/blue halves; `fitRect` cases pass.
  - Async scrubbing: 60 rapid requests were coalesced to 1 decode, and the answered frame matched its request.
  - The Release app launches and exits with code 0.
- **Owner check (manual):** run StudioApp, press Ctrl+I and pick a real video (for example a phone recording). Drag the playhead and use the arrow keys, resize the window, minimize and restore, and change Windows display scaling while it runs. Report anything that looks wrong.

### Playback slice (done 2026-12-12)

- **`studio_audio`** (new, no Qt):
  - `AudioSink` interface.
  - **WASAPI shared-mode output** on the default device: 32-bit float at the device mix rate, 100 ms event-driven buffer, its own thread (COM MTA, MMCSS "Pro Audio").
  - The clock is `IAudioClock` position plus QPC extrapolation, and it never goes backwards. Device loss is detected.
  - Silent real-time clock for video-only files or machines with no audio device.
  - Lock-free `SampleRing` (one writer thread, one reader thread).
- **`studio_playback`** (new, no Qt): `PlaybackEngine`.
  - **The audio clock is the master:** position = start + frames the device has played.
  - Audio decode thread feeds a 1 s ring; 250 ms is prefilled before the device starts.
  - Video decode thread fills a **6-frame bounded queue**. `frameForPosition()` returns the newest frame that has started, skips late frames and counts them as dropped.
  - Stats: shown, dropped, audio underrun, maximum queued.
  - `openPlayback()` chooses the device, or the silent clock with a note.
- **UI:**
  - **Playback > Play / Pause (Space)** is enabled once a file is open; the menu text switches between Play and Pause.
  - **Player controls under the preview** (added after the owner pointed out they were missing):
    - Buttons: Go to Start, Back 1 s, Previous Frame, Play/Pause, Next Frame, Forward 1 s, Go to End.
    - Each button shows the Playback menu action, so its enabled state, shortcut and tooltip are the same as the menu's.
    - Icons are drawn in the theme's text colour and redrawn when the theme changes. The buttons take no keyboard focus, so the keyboard keeps driving the timeline.
    - The "playhead / length" timecode is on the left.
  - `PlaybackController`: a 4 ms precise timer shows due frames straight on the D3D surface and moves the playhead.
  - Any user playhead move (scrub, arrows, Home/End) pauses playback.
  - At the end, playback stops on the last frame; Play at the end restarts from 0.
  - Audio-only files play, with a message in the preview.
  - Device loss or decode errors stop playback with a status-bar message.
  - The playback engine (decoders plus audio device) is opened on the worker pool when a file is selected.
- **Evidence (2026-12-12):**
  - Debug and Release: **79/79** CTest (37 core, 24 media, 5 render, 11 playback, 2 Qt executables; the UI suite has 16 functions). No compiler warnings.
  - The playback suite passed 5 times in a row in Release.
  - **Real device** (Speakers, Realtek Audio, 48 kHz stereo):
    - The WASAPI clock tracks the wall clock (0.496 s after 0.514 s, including start latency).
    - 2 s of A/V played in 2.01 to 2.04 s: 60/60 frames shown, 0 dropped, 0 underruns.
    - The shown frame was at worst 19 to 23 ms behind the audio clock (under one frame).
  - **Simulated clock:**
    - With a 1/120 s clock step, every frame is shown exactly once and is never ahead of the audio.
    - 4-frame jumps drop exactly 3 frames each.
    - The queue never holds more than 6 frames.
    - The audio played from 0.7 s is bit-identical to the decoder output.
    - Pause freezes the clock; 20 restarts work.
    - The end is clamped. Video-only and audio-only files both play.
  - **UI (Release):** played a 1 s clip in 1032 ms (30 shown, 0 dropped). Play at the end restarts; a scrub pauses and shows the scrubbed frame; pause holds the playhead.
  - **Player controls:** mouse clicks on the on-screen Play button play and pause. Start, Next Frame, Forward 1 s, Previous Frame, Back 1 s and End move the playhead as expected. The time label reads "… / 00:00:01;00". Checked by screenshot in the dark theme.
  - The app launches and exits with code 0.
- **Owner check (manual):** open a real video with speech, press Space, and watch the lips against the sound for at least 1 minute. Pause and resume, scrub while playing, and unplug headphones while playing.

### Next concrete task

Transform and text overlay through the same renderer (Phase 2 item "Test transform and text overlay through the same renderer offscreen and in the preview"):
- Renderer layers: a picture with position, scale and opacity, and a text layer (DirectWrite into a D2D texture shared with D3D11), drawn in one pass.
- Offscreen pixel tests checking that the preview and `renderToMemory` give identical output for the same scene.
- After that: encode with capability discovery (NVENC, QSV or Media Foundation runtime initialisation) and hardware decode.
