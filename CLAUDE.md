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

- `src/core`: portable domain code (time, IDs, edit model). No Qt widgets, devices or codecs.
- `src/app`: Qt application.
- `tests/unit`: GoogleTest suites, registered with CTest.

## Conventions

- Persistent time: `int64` ticks + `studio::core::Rational` timebase. Convert with `rescale()` and an explicit rounding mode. Half-open intervals.
- One CRT: dynamic `/MD` and `/MDd`. x64 only.
- Our targets link `studio_build_flags` (`/W4 /permissive- /utf-8`). Keep new code warning-free.
