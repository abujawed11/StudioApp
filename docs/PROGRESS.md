# Progress

## Phase 0 — Repository audit, toolchain and risk decisions: ✅ COMPLETE (2026-12-12)

- **Source revision:** code verified at `b703193` ("Qt installed"). The Phase 0 evidence docs were updated afterwards.
- **Environment:** VS 2026 Community 18.12, MSVC 14.52.37025, Windows SDK 10.0.26100, CMake 4.3.1, Ninja 1.13.2,
  VS-bundled vcpkg (registry baseline `db20020a`), Qt 6.12.1 `msvc2022_64` (`H:\Qt`), GoogleTest 1.18.0.
- **Implemented:**
  - Repository audit. The VS template hello-world was replaced by `src/core`, `src/app` and `tests` (ADR-007).
  - CMake targets `studio_core`, `StudioApp` and `studio_core_tests`. Presets `windows-debug` and `windows-release` (configure, build, test).
  - vcpkg manifest + pinned registry. Dynamic CRT. `/W4 /permissive- /utf-8`.
  - `studio::core::Rational` + `rescale()` (exact 128-bit intermediates, explicit rounding, overflow detection) with 10 GoogleTest cases.
  - Minimal Qt Widgets window linked to the core. `windeployqt` post-build for development runs.
  - `scripts/bootstrap.ps1` (check-only) and `scripts/build.ps1`.
  - ADR-001…008. Dependency inventory, reference machine profile and initial targets.
- **Commands executed:** `scripts\build.ps1 -Preset windows-debug`, `scripts\build.ps1 -Preset windows-release`. Launch and close of both exes.
- **Automated results:** Debug 10/10 passed, Release 10/10 passed.
- **Manual results:** the owner launched `StudioApp.exe` from Visual Studio (F5) successfully.
- **Performance measurements:** none meaningful yet (idle working set ~53 MB Debug, ~40 MB Release).
- **Pending / not verified:** DPI behavior at 100%/150%/200% (Phase 1 exit). The FFmpeg source is not chosen (Phase 2).
- **Known limitations:** `windeployqt` deployment is for development only. MLT on MSVC was not tested (ADR-003 records this as a risk).

### Owner-action log

- 2026-12-12: Qt 6.12.1 MSVC 2022 64-bit installed to `H:\Qt`. `Qt6_ROOT` set as a user environment variable.
- 2026-12-12: Visual Studio configured `windows-debug` and `windows-release`, which restored GoogleTest through vcpkg.

---

## Active phase: 1 — Application shell and core foundations (not started)

### Scope (from the plan)

- [ ] CMake targets and dependency boundaries for the shell
- [ ] Strong time types on top of `Rational` (capture clock, timeline, source time, frame index, sample index), stable IDs, cancellation, error handling
- [ ] Command-based undo/redo foundation. New/Open/Save command wiring (disabled until Phase 6 where needed, visibly)
- [ ] Main window: media bin, preview placeholder, timeline area, inspector, menus, keyboard shortcuts
- [ ] Preferences persisted separately from project content
- [ ] Local rotating logging (spdlog via vcpkg, added to `vcpkg.json`; the owner restores it by configuring in VS)
- [ ] DPI awareness, scalable layout, keyboard navigation, original visual style

### Exit criteria

The shell is usable at 100%, 150% and 200% scaling with no clipping of core controls. Time conversion tests cover
fractional frame rates, negative and intermediate values, and long durations.

### Next concrete task

Design the strong time types and ID types in `src/core`, with tests. Then build the main-window layout.
Adding spdlog needs a `vcpkg.json` change, followed by an owner re-configure in VS (ADR-008).
