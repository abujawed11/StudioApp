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

## Active phase: 2 — Media and GPU proof (not started)

### Scope (from the plan)

- [ ] Choose the FFmpeg build source (vcpkg `ffmpeg` port with explicit LGPL features, ADR-004). Record the features and confirm no GPL/nonfree components. **Owner reconfigure in VS needed.**
- [ ] Probe and decode via the FFmpeg libraries with RAII ownership and cancellation
- [ ] Bounded decode queue; audio-clock-driven playback (WASAPI output)
- [ ] D3D11 swap chain in a native child HWND inside Qt (ADR-002 spike): resize, DPI, occlusion, fullscreen, docking
- [ ] Test transform and text overlay through the same renderer offscreen and in the preview
- [ ] Encode a short rendered fixture through an available encoder; capability discovery with runtime init checks
- [ ] Hybrid GPU check (Intel UHD 630 + GTX 1650): which adapter, transfer cost (`PERFORMANCE.md`)

### Exit criteria

Playback and seeking work for a small fixture set. Preview and export frames agree within defined
tolerances. Resource usage stays bounded during repeated seeks.

### Next concrete task

Check the vcpkg `ffmpeg` port's feature list at the pinned baseline, write the exact feature selection into
ADR-004 and `vcpkg.json`, and ask the owner to reconfigure. The FFmpeg build is large: put the vcpkg
binary cache on H: first, because C: is nearly full.
