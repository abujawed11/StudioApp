# Progress

## Active phase: 0 — Repository audit, toolchain and risk decisions

**Status:** IN PROGRESS. Blocked on owner actions (Qt install, first vcpkg restore).

### Repository audit (2026-12-12)

- Starting state: a Visual Studio 2026 "CMake Project" template (a console hello-world in
  `StudioApp/`, x64/x86 presets), `IMPLEMENTATION_PLAN.md` and `.gitignore`. Nothing was reusable
  beyond the CMake skeleton. The template was replaced by `src/core`, `src/app` and `tests` (ADR-007).
- One prior commit: `3db8a7a gitignore file added`.

### Phase 0 checklist

- [x] Inspect repository and existing instructions
- [x] Detect toolchain: VS 2026 18.12, MSVC 14.52, SDK 26100, CMake 4.3.1, Ninja 1.13.2, vcpkg, Git (see `DEPENDENCIES.md`)
- [x] Pin the vcpkg registry baseline and the CRT/triplet/build flags
- [x] ADRs 001–008: Qt Widgets, D3D11 child HWND, custom engine vs MLT, FFmpeg policy, recording container, time model, toolchain, install policy
- [x] CMake targets: `studio_core` (static), `StudioApp` (Qt), `studio_core_tests` (GoogleTest + CTest)
- [x] Presets `windows-debug` and `windows-release` (configure, build, test)
- [x] `scripts/bootstrap.ps1` (check-only) and `scripts/build.ps1`
- [x] Genuine core code + tests: `Rational`, `rescale` (ADR-006)
- [x] Reference machine profile and initial performance targets (`PERFORMANCE.md`)
- [x] Core library compiles with MSVC `/W4`, no warnings (scratch build; see `TESTING.md`)
- [ ] **Owner:** install Qt 6.12 MSVC 64-bit and set `Qt6_ROOT` (`BUILD_WINDOWS.md` §3)
- [ ] **Owner:** open the folder in VS and configure `windows-debug` (first vcpkg restore of GoogleTest)
- [ ] `windows-debug` configure + build + `ctest` passes
- [ ] `windows-release` configure + build + `ctest` passes
- [ ] Qt window launches. Runtime Qt DLL deployment for local runs is solved and documented (windeployqt or PATH; decide after Qt is installed)
- [ ] Record the exact Qt and GoogleTest versions in `DEPENDENCIES.md`

### Exit criteria (from the plan)

A minimal C++/Qt window builds in Debug and Release on Windows. CTest runs a genuine small core
test. Setup is documented and reproducible. Unknowns are recorded.

### Known unknowns / risks

- The Qt/D3D11 child-HWND behavior is unproven (Phase 2 spike, ADR-002).
- On the hybrid Intel+NVIDIA laptop, cross-adapter capture→encode cost is unknown (`PERFORMANCE.md`).
- The FFmpeg build source has not been chosen yet (Phase 2, ADR-004).
- MLT on MSVC was not tested. ADR-003 records this as a risk, not a proven fact.

### Next concrete task

After the owner installs Qt and sets `Qt6_ROOT`: run `scripts\build.ps1` for both presets, fix any
issues, make `StudioApp.exe` runnable from VS (Qt DLLs), record versions, and close Phase 0. Then
start Phase 1 (application shell, strong time types, IDs, errors, undo foundation, logging).
