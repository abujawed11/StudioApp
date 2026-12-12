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
- **Follow-ups found:** FFmpeg prints its own log lines (AAC encoder statistics, probe warnings) to stderr. Route `av_log` into the spdlog log.

### Scope (from the plan)

- [x] Choose the FFmpeg build source (vcpkg `ffmpeg` port with explicit LGPL features, ADR-004). Features recorded. Runtime check of `avcodec_license()`/`avcodec_configuration()` is part of the next task.
- [~] Probe and decode via the FFmpeg libraries with RAII ownership and cancellation. **Probe done; decode next.**
- [ ] Bounded decode queue; audio-clock-driven playback (WASAPI output)
- [ ] D3D11 swap chain in a native child HWND inside Qt (ADR-002 spike): resize, DPI, occlusion, fullscreen, docking
- [ ] Test transform and text overlay through the same renderer offscreen and in the preview
- [ ] Encode a short rendered fixture through an available encoder; capability discovery with runtime init checks
- [ ] Hybrid GPU check (Intel UHD 630 + GTX 1650): which adapter, transfer cost (`PERFORMANCE.md`)

### Exit criteria

Playback and seeking work for a small fixture set. Preview and export frames agree within defined
tolerances. Resource usage stays bounded during repeated seeks.

### Next concrete task

Software decode in `studio_media`:
- A `VideoDecoder`/`AudioDecoder` pair over one demuxer, returning frames with `SourceTime` timestamps (flicks).
- Frame-accurate seek: seek to the previous keyframe, then decode forward to the target frame.
- swscale conversion to BGRA, and swresample to float stereo.
- Tests on generated fixtures: seek to frame N returns frame N (the test pattern encodes the frame number in the moving bar); the decoded audio sample count matches the duration; repeated seeks keep memory bounded.
- Route `av_log` into spdlog through a callback installed by the app.
