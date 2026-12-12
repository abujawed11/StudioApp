# StudioApp: instructions for Claude Code

Native Windows screen recorder + video editor in C++20 / Qt 6 Widgets / D3D11 / FFmpeg.
`IMPLEMENTATION_PLAN.md` is the roadmap. Read it before starting a new phase.

## Working rules

- **Never install anything** (no winget/choco/pip/standalone vcpkg installs). Detect and explain.
  The owner installs through the Visual Studio Installer or the official installer (Qt).
  Project-local vcpkg restore happens when the owner configures in Visual Studio. See ADR-008.
- Keep `docs/PROGRESS.md` current: active phase, checklist, evidence and the exact next task.
  Record decisions in `docs/DECISIONS.md` (ADRs), versions in `docs/DEPENDENCIES.md` and test
  evidence in `docs/TESTING.md`.
- A phase is complete only after a real build, passing tests and a working demo. Never claim results
  that were not executed. Mark hardware checks `PENDING MANUAL VALIDATION`.
- No fake features: enabled controls must work. Verify APIs against installed headers and docs.

## Build

```powershell
scripts\bootstrap.ps1                       # check prerequisites (read-only)
scripts\build.ps1 [-Preset windows-release] # enters VS dev env, configure + build + ctest
```

Without Qt: configure with `-DSTUDIOAPP_BUILD_APP=OFF`.

## Layout

- `src/core`: portable domain code (time, IDs, Result, cancellation, commands, markers). No Qt.
- `src/media`: FFmpeg-backed probe/decode/encode (`studio_media`, no Qt). The only code that includes FFmpeg headers; FFmpeg types stay out of public headers. Test media is generated at run time (`writeTestPattern`), never committed.
- `src/render`: D3D11 device, picture renderer, swap chains (`studio_render`, no Qt). Same shaders for preview and offscreen output (ADR-002).
- `src/audio`: WASAPI output, silent clock, lock-free sample ring (`studio_audio`, no Qt).
- `src/playback`: `PlaybackEngine`, with the audio clock as master and bounded decode-ahead (`studio_playback`, no Qt; ADR-011).
- `src/editor`: `EditorSession` (QtCore): playhead, selection, undo orchestration.
- `src/logging`: spdlog setup + Qt message routing (the only spdlog user).
- `src/ui`: Qt Widgets (main window, panels, timeline, dialogs, theme, preferences).
- `src/app`: `main.cpp` only.
- `tests/unit`: GoogleTest (core, media, render, playback). `tests/ui`: Qt Test (session, widgets, logging).
- Executables land in `out/build/<preset>/` (build root). All executables embed `resources/windows/StudioApp.manifest` (UTF-8 code page).

## Conventions

- Persistent time: `int64` ticks + `studio::core::Rational` timebase. Convert with `rescale()` and an explicit rounding mode. Half-open intervals.
- Internal time unit is the flick (1/705,600,000 s). `TimelineTime`, `SourceTime` and `CaptureTime` are distinct types.
- Expected failures return `core::Result<T>`. Every document change goes through `CommandHistory`.
- Disabled planned features: `makePlannedAction` with a "Planned: …" tooltip. Never an enabled control that does nothing.
- In QTest, compare `core::ErrorCode` with `QVERIFY(a == b)`, not `QCOMPARE` (an ADL `toString` clash).
- One CRT: dynamic `/MD` and `/MDd`. x64 only.
- Our targets link `studio_build_flags` (`/W4 /permissive- /utf-8`). Keep new code warning-free.
