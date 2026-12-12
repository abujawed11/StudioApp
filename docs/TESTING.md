# Testing

## How to run

```powershell
scripts\build.ps1                     # configure + build + ctest (windows-debug)
ctest --preset windows-debug          # inside a VS developer shell, after building
```

In Visual Studio, use **Test → Test Explorer**. The Google Test adapter is installed.

## Test inventory

| Suite | Target | Covers |
|---|---|---|
| `Rational.*`, `Rescale.*` | `studio_core_tests` (GoogleTest) | Normalization, invalid input, rounding modes at fractional fps, negative values, halfway cases, exact conversions, 24 h durations, lossless frame↔ns round trip (−1000…200 000 frames at 29.97), 128-bit intermediates, overflow detection |
| `Duration.*`, `TimePoint.*`, `TimeRange.*`, `FrameRate.*`, `Frames.*`, `Samples.*` | `studio_core_tests` | Exactness of all common frame and sample rates in flicks, checked arithmetic, distinct time domains (compile-time), half-open ranges (touching, empty, intersection), frame lookup at 29.97 across 5050 frames, nearest rounding, 4 h sample positions |
| `Timecode.*` | `studio_core_tests` | Whole and fractional rates, wall-clock display at 29.97, negative values, 3-digit frames at 120 fps, 100 h |
| `Uuid.*`, `Id.*`, `Result.*`, `Cancellation.*` | `studio_core_tests` | v4 bits and uniqueness (10k), strict parsing, typed IDs, Result value/error access, cross-thread cancellation |
| `CommandHistory.*`, `MarkerSet.*`, `MarkerCommands.*` | `studio_core_tests` | Undo/redo, redo branch discard, failed commands not recorded, clean-state tracking including unreachable states, bounded history, notifications, sorted markers, **2000-step random add/remove/undo/redo property test** checking every undo restores the identical earlier state |
| `UiTests` (10 functions) | `studio_ui_tests` (Qt Test) | Viewport time↔pixel mapping, zoom anchor, readable tick steps; preferences round trip; playhead frame snapping and clamping; session marker undo/redo/selection; menu actions wired, planned actions visibly disabled, **no duplicate shortcuts**; main window renders with the preview larger than the timeline; diagnostics report |
| `LoggingTests` | `studio_logging_tests` (Qt Test) | Log file in a **Hindi-named folder**, Qt messages routed with levels, verbose switch, Hindi text round trip, unwritable location reported without crashing |

### Layout review at several scale factors

`studio_ui_tests mainWindowRenders` saves a PNG when `STUDIOAPP_SCREENSHOT_DIR` is set. To simulate scaling:
`QT_ENABLE_HIGHDPI_SCALING=0` plus `QT_SCALE_FACTOR=1.5` or `2`. Without these variables it uses the native 125%.
This **simulates** scale factors inside Qt. It does not replace changing the Windows display scale.

## Evidence log

### 2026-12-12 — Phase 0, before Qt and GoogleTest are installed

- **Core compile check (executed).** Configured with the VS-bundled CMake 4.3.1 and Ninja, MSVC 14.52,
  Debug, `-DSTUDIOAPP_BUILD_APP=OFF -DSTUDIOAPP_BUILD_TESTS=OFF`, in a scratch build directory.
  `studio_core.lib` built with `/W4` and no warnings.
- **Scratch smoke program (executed, not part of the suite).** It compiled `Rational.cpp` with a small
  standalone checker and covered rounding modes, negative values, halfway cases, a 128-bit intermediate,
  INT64_MIN identity, the 200k-frame round trip and overflow. Result: `OK (0 failures)`.
- At that point the GoogleTest suite and the Qt window were pending installs.

### 2026-12-12 — Phase 0 exit verification

Environment: VS 2026 18.12, MSVC 14.52.37025, CMake 4.3.1, Ninja 1.13.2, Qt 6.12.1 `msvc2022_64`, GoogleTest 1.18.0.
The owner configured both presets in Visual Studio (vcpkg restore). The commands below were then run with `scripts\build.ps1`.

| Check | windows-debug | windows-release |
|---|---|---|
| Configure (Qt and GTest found) | ✅ | ✅ |
| Build (core, app, tests) | ✅ | ✅ |
| `ctest` | ✅ 10/10 passed | ✅ 10/10 passed |
| `StudioApp.exe` launch: window "StudioApp", responding after 4 s, closed with WM_CLOSE → exit code 0 | ✅ (~53 MB working set) | ✅ (~40 MB working set) |
| Launch from Visual Studio (F5) | ✅ confirmed by owner | — |

Not verified yet (Phase 1): behavior at 100%, 150% and 200% scaling (the machine runs at 125%), and keyboard navigation.

### 2026-12-12: Phase 1 verification

Environment as in Phase 0, plus spdlog 1.17.0 and fmt 12.2.1 (restored by the owner in VS).

| Check | windows-debug | windows-release |
|---|---|---|
| Build, `/W4`, no warnings | ✅ | ✅ |
| `ctest`: 37 core + `studio_ui_tests` + `studio_logging_tests` | ✅ 39/39 | ✅ 39/39 |
| App launch → log written to `%LOCALAPPDATA%\StudioApp\logs`, clean exit code 0 | — | ✅ |
| Rendered layout at 100%, 125% (native), 150%, 200% (Qt-simulated): no clipped controls, preview taller than timeline (asserted) | ✅ reviewed by screenshot | — |

Pending manual validation: changing the real Windows display scale (100%, 150%, 200%) with the app running,
including moving between monitors, and a full keyboard-only pass. Both need the owner at the machine.

### 2026-12-12: Phase 2, media probe slice

| Check | windows-debug | windows-release |
|---|---|---|
| Build, `/W4`, no warnings (new `studio_media`) | ✅ | ✅ |
| `ctest`: 37 core + 11 media + 2 Qt executables | ✅ 50/50 | ✅ 50/50 |
| Runtime FFmpeg check: `LGPL version 2.1 or later`, no gpl/nonfree/version3; d3d11va, mediafoundation, nvenc, nvdec, libvpl, amf, zlib enabled | ✅ | ✅ |
| Generated MP4 (MPEG-4 + AAC) and MKV (29.97 fps) probe correctly; non-ASCII (Hindi) path; missing file → NotFound; zero-filled file → Unsupported; cancellation leaves no file; 50 repeated probes release the file | ✅ | ✅ |
| App launch with the FFmpeg DLLs deployed, exit code 0 | — | ✅ |

### 2026-12-12: Phase 2, software decode slice

| Check | windows-debug | windows-release |
|---|---|---|
| Build, `/W4`, no warnings | ✅ | ✅ |
| `ctest`: 37 core + 23 media + 2 Qt executables | ✅ 62/62 | ✅ 62/62 |
| Video: 30/30 sequential frames exact by timestamp and by picture content; 108 random `frameAt` targets correct; forward steps ≤ 1 seek; past-the-end → NotFound, then recovers | ✅ | ✅ |
| Audio: AAC 1 s → exactly 48000 samples; 440/880 Hz tones within 3%; 44.1 kHz mono resample; seek lands exactly on target (5 targets) | ✅ | ✅ |
| Memory: 300 random video + audio seeks after warm-up → 0 MiB private-memory growth | ✅ | ✅ |
| FFmpeg warnings reach the app log sink as whole lines | ✅ | ✅ |
| App launch, exit code 0 | — | ✅ |

### 2026-12-12: Phase 2, import and D3D11 preview slice

| Check | windows-debug | windows-release |
|---|---|---|
| Build, `/W4`, no warnings (new `studio_render`) | ✅ | ✅ |
| `ctest`: 37 core + 24 media + 5 render + 2 Qt executables | ✅ 68/68 | ✅ 68/68 |
| Offscreen D3D11 render: letterbox bars and picture colours by pixel readback; `fitRect` cases | ✅ | ✅ |
| Adapters enumerated for Default, HighPerformance and MinimumPower; renderer on Intel UHD 630, FL 11_1 | ✅ | ✅ |
| UI: import MP4 → Media Bin entry, 1 s length, content end frame 29; scrub to 5 frames → each drawn via D3D; past end → empty; recovery | ✅ | ✅ |
| UI: swap chain at physical pixels (908x475 at DPR 1.25); window resize keeps presenting | ✅ | ✅ |
| UI: non-media and missing files rejected, nothing added | ✅ | ✅ |
| Async scrubbing: 60 requests → 1 decode (59 coalesced); answered frame matches its request | ✅ | ✅ |
| App launch, exit code 0 | — | ✅ |

PENDING MANUAL VALIDATION (owner): import a real camera or phone video; live DPI change; minimize and restore; docking around the preview.

### 2026-12-12: Phase 2, audio-clock playback slice

| Check | windows-debug | windows-release |
|---|---|---|
| Build, `/W4`, no warnings (new `studio_audio`, `studio_playback`) | ✅ | ✅ |
| `ctest`: 37 core + 24 media + 5 render + 11 playback + 2 Qt executables | ✅ 79/79 | ✅ 79/79 |
| `SampleRing`: wrap-around; 2 M samples across two threads stay in order | ✅ | ✅ |
| Silent clock follows the wall clock (±30 ms over 300 ms) | ✅ | ✅ |
| WASAPI on Realtek speakers: clock never goes backwards, tracks the wall clock, restart resets it | ✅ | ✅ |
| Simulated clock: every frame shown once and never early; late frames dropped (3 per 4-frame jump); queue ≤ 6 | ✅ | ✅ |
| Audio from a seek point is bit-identical to `AudioReader`; 0 underruns | ✅ | ✅ |
| Pause freezes the clock; 20 restarts; end clamped; video-only and audio-only files | ✅ | ✅ |
| Real time over 2 s: 60/60 frames, 0 dropped, worst lag 19–23 ms, 0 underruns | ✅ | ✅ |
| UI: Space plays, playhead follows, stops on the last frame; restart from the end; scrub pauses; pause holds | ✅ | ✅ (1 s in 1032 ms, 30 shown) |
| Playback suite repeated 5 times | — | ✅ |
| UI: on-screen player controls (Play/Pause and 6 navigation buttons clicked with the mouse; time label) | ✅ | ✅ |
| App launch, exit code 0 | — | ✅ |

PENDING MANUAL VALIDATION (owner): lip-sync on a real speech video for at least 1 minute; unplugging headphones while playing; Bluetooth output (higher latency).

## Manual Windows checks

Tracked per phase in `docs/PROGRESS.md`. Hardware-dependent checks that cannot be done are
marked `PENDING MANUAL VALIDATION`.
