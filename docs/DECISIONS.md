# Architecture Decision Records

Format: context → decision → consequences. A change to an accepted ADR needs a
new ADR that supersedes it.

---

## ADR-001 — Qt 6 Widgets for the desktop UI

**Status:** Accepted (2026-12-12)

**Context.** The editor needs dockable panels, a media bin, an inspector, dialogs,
keyboard navigation, high-DPI support and accessibility, all on native Windows in C++.

**Decision.** Use Qt 6.12 Widgets. Draw the timeline as a single custom
`QWidget`/`QPainter` viewport that paints only visible content. Do not use one widget per clip, frame or keyframe.
Qt Quick/QML is not used.

**Consequences.** Mature docking and accessibility. Qt is installed from the official Qt installer
and located through `Qt6_ROOT` (ADR-007). Licensing is open: see ADR-004 and `DEPENDENCIES.md`.

---

## ADR-002 — D3D11 preview in a native child HWND hosted by Qt

**Status:** Accepted, gated by a Phase 2 spike. Spike in progress (2026-12-12): see "Spike results" below.

**Context.** Preview and export must share one GPU renderer (D3D11 + HLSL).
The preview surface must handle resizing, DPI changes, occlusion and fullscreen.

**Decision.** The renderer owns a DXGI flip-model swap chain on a native child window inside a
Qt widget (`WA_NativeWindow`, `WA_PaintOnScreen`, no Qt painting on that widget).
All video-space overlays (text, cursor, callouts) are drawn by the shared renderer. Selection handles
are a separate presentation pass and never reach the export.

**Consequences.** Native child windows are known to cause Qt layering, resizing and DPI issues.
Phase 2 must prove resize, 100%/125%/150%/200% DPI, minimize/occlusion, fullscreen and
dock/undock behavior. If the spike fails, write a superseding ADR, for example rendering into a
shared texture that Qt presents. Do not work around it silently.

**Spike results so far (2026-12-12).**
- Implemented as decided: `ui::VideoSurface` (`WA_NativeWindow` + `WA_PaintOnScreen`, `paintEngine()` returns null) and `render::SwapChainView` (FLIP_DISCARD, 2 BGRA buffers, `DXGI_MWA_NO_ALT_ENTER`). `Qt::AA_DontCreateNativeWidgetSiblings` is set so the docks stay non-native.
- Proven by automated UI test: frames are presented into the child HWND, at physical-pixel size at 125% scaling; window resize resizes the swap chain and keeps presenting. `QEvent::WinIdChange` drops the swap chain so it is recreated on the new HWND. `DevicePixelRatioChange` triggers a resize. `DXGI_STATUS_OCCLUDED` is treated as "skip, draw on next expose".
- Offscreen rendering (`Renderer::renderToMemory`) uses the same shaders. A pixel test checks the letterbox bars and picture colours.
- **Airspace consequence seen:** Qt cannot paint over the surface, so text such as messages and the timecode lives on a separate placeholder page or in the status bar. Overlays inside the video will be drawn by the renderer, as decided.
- **Still PENDING MANUAL VALIDATION:** live DPI change between 100%, 150% and 200%; minimize and restore; covering the window; dragging between monitors (only one monitor available); docking or undocking panels around the preview while a video shows; fullscreen (no fullscreen mode exists yet).

---

## ADR-003 — Custom editing/render engine instead of MLT

**Status:** Accepted (2026-12-12). Revisit if Phase 7–8 effort significantly overruns.

**Context.** The plan asks for an evaluation of the MLT framework (LGPL-2.1, used by Shotcut
and Kdenlive) as the timeline/composition engine.

**MLT advantages.** A mature producer/filter/transition/consumer graph with FFmpeg integration,
many existing effects and transitions, and XML project serialization. It would save substantial work in
Phases 7–9.

**Reasons for the custom engine.**
1. **Capture and cursor integration.** Editable cursors, click-aligned zooms and segmented recordings
   with exact origins need cursor metadata to go through the same time and geometry mapping as video.
   That is core to the product, and MLT would need deep custom services to do it.
2. **Time model.** StudioApp stores integer ticks with rational timebases (ADR-006). MLT
   positions are frame-based at the project frame rate, which fits poorly with mixed-rate
   recording sources and sample-accurate audio.
3. **GPU path.** We want one D3D11 renderer for preview and export, with explicit control over color,
   alpha and resources. MLT's GPU support is not D3D11-native.
4. **Toolchain.** We have not verified a supported MSVC build of MLT and its dependencies. As far as
   we know, upstream Windows builds of MLT-based apps have relied on MinGW/MSYS2-style toolchains, and
   the plan forbids mixing MinGW and MSVC binaries. This was **not tested**. It is a risk, not a proven
   blocker.

**Costs accepted.** We must build timeline evaluation, audio mixing, transitions and effects
ourselves. Keep the scope small (Phase 8: fades and cross-dissolve first).

**Not doing.** Building two engines in parallel, or using MLT only for export.

---

## ADR-004 — FFmpeg build source and licensing policy

**Status:** Accepted. Concrete source chosen 2026-12-12 (Phase 2), see "Selected build" below.

**Decision.**
- The application uses the FFmpeg **libraries** (avformat, avcodec, avutil, swscale, swresample;
  avfilter only when justified), from **one** reproducible build with recorded configure flags.
- The development configuration is **LGPL**: no `--enable-gpl`, no `--enable-nonfree`. GPL encoders
  such as libx264/libx265 are excluded.
- H.264/HEVC output therefore goes through hardware encoders (NVENC, QSV, AMF) or Media Foundation
  (`h264_mf`), and each is enabled only after runtime initialization succeeds.
- The default candidate source is the vcpkg `ffmpeg` port with explicit features, to be
  validated in Phase 2. If the port's features cannot express the needed configuration, use a
  documented overlay port or build script.
- The `ffmpeg.exe` found on this machine's `PATH` is used **only** as an independent diagnostic
  probe. It is never linked, loaded or shipped (it is a GPL "full" build).

**Consequences.** Some encoders will be missing from development builds. That is shown honestly in the UI.
Codec patent and distribution questions stay open until before public release (plan §3).

**Selected build (2026-12-12).** vcpkg port `ffmpeg` **9.1, port-version 3**, at registry baseline `db20020a`,
dynamic `x64-windows`, `"default-features": false`, with these features:

| Feature | configure effect (from the port's portfile.cmake) | License |
|---|---|---|
| avcodec, avformat, swresample, swscale | `--enable-<lib>` | LGPL-2.1+ |
| nvcodec | `--enable-cuda --enable-nvenc --enable-nvdec --enable-cuvid --enable-ffnvcodec`. The NVIDIA driver is loaded at runtime; no CUDA SDK is needed | ffnvcodec headers: MIT |
| qsv | `--enable-libvpl` (h264_qsv encoder and decoder) | libvpl: MIT |
| amf | `--enable-amf` | AMF headers: MIT |
| zlib | `--enable-zlib` | zlib |

The port always adds the following on MSVC/Windows: `--disable-autodetect --enable-d3d11va --enable-d3d12va
--enable-dxva2 --enable-mediafoundation --enable-w32threads --disable-doc`. Not selected: `gpl`, `nonfree`,
`version3`, `x264`, `x265`, `fdk-aac`, `network` (no TLS and no network protocols), and the
`ffmpeg`/`ffprobe`/`ffplay` programs. Verify the configuration in the built libraries at runtime with
`avcodec_configuration()` and `avcodec_license()`, and record the result in `DEPENDENCIES.md`.
avfilter will be added only if a concrete need appears.

---

## ADR-005 — Recording container: segmented Matroska per source

**Status:** Accepted (implementation in Phases 3–5)

**Decision.** A recording is a session folder containing:
- a versioned manifest;
- independently playable, segmented `.mkv` files for each source (screen, mic, system audio, webcam);
- cursor event data;
- a recovery journal.

Completed segments must survive an unclean exit. A single MKV is allowed only as a temporary Phase 3
proof. MP4 is only an export target.

**Consequences.** The editor imports sessions as several linked sources (Phase 6/7). Segment
boundaries need tests for gaps and overlaps.

---

## ADR-006 — Project time model: integer ticks with rational timebases

**Status:** Accepted; foundation implemented (`studio::core::Rational`, `rescale`)

**Decision.**
- Persistent times are `int64` tick counts with an exact `Rational` timebase (seconds per tick).
  For example 1001/30000 for 29.97 fps, 1/48000 for audio, 1/90000 for MPEG timestamps.
  `double seconds` is never the persistent authority.
- Converting between timebases uses `rescale()` with an explicit rounding mode. It is exact for
  intermediates up to 128 bits and throws `std::overflow_error` instead of wrapping.
- Intervals are half-open, `[start, end)`.
- Separate strong types (capture clock, timeline, source time, frame index, sample index) are built on
  top of this in Phase 1.

**Consequences.** Fractional frame rates round-trip losslessly through nanoseconds (tested).
Code must choose a rounding direction at every conversion boundary.

---

## ADR-006a: Internal time unit is the flick (amends ADR-006)

**Status:** Accepted (2026-12-12, Phase 1)

**Decision.** `Duration` and `TimePoint<Domain>` store int64 **flicks** (1/705,600,000 s). This is a
fixed rational timebase, consistent with ADR-006. Every common frame rate (23.976 to 240, including the
NTSC 1000/1001 rates) and every common audio rate (8 kHz to 192 kHz) has an exact integer frame or
sample duration (tested). The int64 range is about ±414 years. Values in other timebases (FFmpeg
streams, QPC) enter through `Duration::fromTicks()` with explicit rounding. Timeline, source and capture
positions are distinct types (`TimelineTime`, `SourceTime`, `CaptureTime`) that do not convert into each other.

**Consequences.** One integer comparison orders any two times in a domain. Unusual timebases
(e.g. 1/1,000,000 µs) round to the nearest flick, which is below 2 ns. Where bit-exact source timestamps
matter (demux), keep the native pts alongside.

---

## ADR-007: Toolchain, CRT and build interface

**Status:** Accepted (2026-12-12)

**Decision.**
- x64 only. MSVC 14.52 (Visual Studio 2026 Community 18.12), C++20, Windows SDK 10.0.26100.0.
- CMake ≥ 3.25 (VS-bundled 4.3.1) with Ninja (VS-bundled 1.13.2).
  Presets: `windows-debug` and `windows-release`, each with configure, build and test presets.
- **Dynamic CRT everywhere** (`/MD` Release, `/MDd` Debug), set through `CMAKE_MSVC_RUNTIME_LIBRARY`.
  This matches the official Qt MSVC binaries and the vcpkg `x64-windows` triplet.
- Our targets build with `/W4 /permissive- /utf-8 /Zc:__cplusplus /Zc:preprocessor`.
  Third-party code is not affected.
- vcpkg manifest mode through **Visual Studio's bundled vcpkg** (`VCPKG_ROOT` is set by the VS developer
  environment). The bundled vcpkg has no built-in ports tree, so `vcpkg-configuration.json` pins
  the default registry as a git registry at a fixed baseline commit.
- Qt is not taken from vcpkg (plan §3: one owner per library). It comes from the official installer and is
  found through the `Qt6_ROOT` environment variable (standard CMake `find_package` behavior).
  The Qt 6.12.1 installer offers only an **MSVC 2022 64-bit** kit. It is used with the VS 2026 toolset
  (MSVC 14.52); both Debug and Release link and run (verified 2026-12-12). Move to an MSVC 2026 kit
  if Qt ships one.
- Development runs use a `windeployqt` post-build step to place the Qt runtime next to the exe.

**Changes to the Visual Studio template.** The x86 presets were removed (x86 is out of scope). The
`SegmentHeap.cmake` top-level include was removed because it depends on `VSINSTALLDIR` and would
break terminal builds outside a VS shell. Edit-and-Continue debug info (CMP0141) was kept.
The template `StudioApp/` hello-world folder was replaced by `src/app` and `src/core`.

---

## ADR-008 — Prerequisites are installed by the owner, not by scripts or the agent

**Status:** Accepted (2026-12-12, owner instruction)

**Decision.** Scripts and the coding agent only **detect** prerequisites and explain how to install
them through the Visual Studio Installer, or through the official installer when Visual Studio cannot
provide the item (Qt). Project-local vcpkg dependency restore runs as part of CMake configure in Visual
Studio, triggered by the owner.

**Consequences.** Some steps block on the owner. Those steps are listed in `docs/PROGRESS.md`
under "Owner actions".

---

## ADR-009: UTF-8 process code page through the application manifest

**Status:** Accepted (2026-12-12, Phase 1)

**Context.** C/C++ libraries (spdlog now, FFmpeg later) open files with narrow `char` paths. On Windows
these use the ANSI code page, which cannot represent arbitrary Unicode such as Hindi user or folder names.
The plan requires Unicode paths to work.

**Decision.** Every StudioApp executable, tests included, embeds `resources/windows/StudioApp.manifest`
with `<activeCodePage>UTF-8</activeCodePage>`, plus `longPathAware` and the Windows 10/11 `supportedOS`
entry. Narrow paths passed to libraries are UTF-8. Qt code continues to use QString, which is UTF-16.

**Evidence.** `studio_logging_tests` creates and writes a log under a folder named `लॉग फ़ाइलें`
and reads Hindi text back (passing in Debug and Release).

**Consequences.** Requires Windows 10 1903 or later, which is within the Windows 11 support baseline.
Code must not assume narrow strings are in the ANSI code page.

---

## ADR-010: Own command history instead of QUndoStack; module layout

**Status:** Accepted (2026-12-12, Phase 1)

**Decision.**
- Undo/redo is `studio::core::CommandHistory`, which is Qt-free. Commands return `Result<void>`
  from `apply()`; a failed apply is not recorded. The history is bounded (default 500 steps) and tracks
  the clean/saved state, including when that state becomes unreachable. `QUndoStack` lives in QtGui,
  and the edit model must stay testable without Qt.
- Libraries: `studio_core` (no Qt), `studio_editor` (QtCore: session, signals), `studio_logging` (the
  only target that links spdlog), `studio_ui` (Widgets), and the thin `StudioApp` executable.
- Error handling: expected failures use `core::Result<T>` (a small stand-in for C++23 `std::expected`).
  Programming errors throw. `Error::message` is technical text for logs; the UI maps codes to user text.
- `qt_standard_project_setup()` (Qt 6.12) places every executable in the build root, so the app, the
  tests and the deployed Qt DLLs share one folder.

---

## ADR-011: Audio clock is the playback master; own WASAPI output

**Status:** Accepted (2026-12-12).

**Context.** Preview playback must keep picture and sound in sync for long clips. It must also tolerate slow decoding, and it must not grow memory with clip length.

**Decision.**
- Playback time is the number of samples the audio device has played (`IAudioClock`), extrapolated between device updates and never going backwards. Video follows audio: the frame shown is the newest decoded frame whose start time has passed. Late frames are dropped and counted, never queued.
- Without audio, or without a device, a silent clock runs at the same rate from the system clock.
- Our own WASAPI shared-mode output (`studio_audio`) instead of Qt Multimedia. Reasons:
  - Qt Multimedia's playback position is not exact enough for a master clock.
  - It would also bring its own FFmpeg (we pass `--no-ffmpeg` to windeployqt).
  - Recording (Phase 3) needs WASAPI loopback and microphone capture through the same COM code anyway.
- Buffers are bounded: a 1 s audio ring and 6 decoded video frames. Playback state stays outside the Qt classes (`PlaybackEngine` has no Qt); a Qt timer polls it.

**Consequences.**
- Device output latency (about 10–40 ms on speakers, more on Bluetooth) is not yet subtracted from the clock, so video can lead the sound by that amount. Revisit after the manual lip-sync check; `IAudioClient::GetStreamLatency` is the candidate correction.
- Changing the default device while playing stops playback with a message, instead of switching seamlessly.
- Timeline playback with several clips (Phase 7) will drive the engine's readers from the compositor instead of one file.
