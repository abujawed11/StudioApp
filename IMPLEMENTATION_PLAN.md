# Native Windows Recorder and Video Editor — Implementation Plan

Prepared: 12 December 2026  
Audience: Claude Code working inside this repository  
Status: proposed implementation roadmap; no implementation or Windows validation has been performed by the author of this document.

## 1. Mission and instructions to Claude

Build an original native Windows desktop screen recorder and nonlinear video editor inspired by the workflows of Camtasia. Use C++ for the application and native media engine. Deliver an incrementally usable product, not a collection of disconnected demos or placeholder screens.

The owner has chosen C++ and intends to use Visual Studio and Claude Code. The working product name is **StudioApp**; this is a replaceable internal name, not a final brand. Do not block implementation waiting for branding.

Read this entire file before writing application code. Inspect repository instructions, existing source, build configuration, Git status, and available Windows tools first. Preserve unrelated and uncommitted user work. If the repository already contains useful code, adapt this roadmap instead of replacing it blindly.

### Operating contract

1. Start with Phase 0, then implement phases in dependency order. Do not build everything in one response.
2. Within each phase, use small vertical slices: interface, real backend behavior, error handling, and verification together.
3. Maintain `docs/PROGRESS.md`, `docs/DECISIONS.md`, `docs/TESTING.md`, and `docs/DEPENDENCIES.md`. Record the active phase, completed acceptance checks, failures, limitations, and exact next action.
4. At the end of a phase, summarize what works, how to run it, tests actually executed, and what requires manual Windows testing. Continue to the next authorized phase when checks pass; do not repeatedly request permission for routine local work.
5. If the owner requests only a specific phase, stop after that phase. If context runs out, leave a precise continuation entry and resume from it rather than rebuilding completed work.
6. Never mark a phase complete on the basis of code generation alone. A build, applicable tests, and the phase's working demonstration are required. Mark hardware-dependent checks `PENDING MANUAL VALIDATION` when they cannot be performed.
7. Do not claim successful recording, GPU encoding, UI testing, or Windows compilation from a Linux-only session. Portable core tests are useful but do not replace Windows validation.
8. Do not silently change the language, UI framework, render architecture, file format, or public dependency license assumptions. Explain a necessary change in an architecture decision record (ADR).
9. Avoid fake functionality: disabled features may be labeled planned; enabled controls must perform their stated action. Do not add empty abstractions for every future phase.
10. Use official documentation and actual installed headers to verify APIs. Never invent methods, FFmpeg options, package versions, or successful test output.
11. Make reasonable implementation decisions independently. Ask only when blocked by missing hardware/access, a materially different product requirement, paid services, or an external publishing action.
12. Keep normal product UI focused on recording/editing. Put technical diagnostics behind a diagnostics panel.

### Scope boundary

This is an independent product, not a reproduction of proprietary source code, branding, bundled assets, or paid services. Camtasia is a workflow reference. Its suite includes features across multiple applications and plans; do not claim exact feature parity or assume all advertised AI services are part of one desktop editor. See [R01].

Exact Camtasia project/recording format compatibility is not a requirement. Import ordinary media formats instead. Existing videos with a baked-in cursor cannot generally have that cursor removed perfectly; editable cursor features apply primarily to our own cursor-free recordings with metadata.

## 2. Product targets and release boundaries

### Primary user journey

Choose a monitor, window, or region → select microphone/system audio/webcam → record → open the recording in the editor → trim and arrange clips → add text, cursor effects and zooms → preview → export a shareable video.

### Platform baseline

- Windows 11 x64, on supported OS releases compatible with the selected Qt and Windows SDK versions.
- Local-first operation; no account, server, subscription, or internet connection required for core recording/editing.
- SDR, 8-bit output first. Define Rec.709 conversion explicitly. HDR workflows are a later milestone.
- Initial certified scenario: 1920×1080 at 30 fps, one screen video stream, microphone and system audio. Expand to 60 fps and 4K only after measurement.
- ARM64, macOS, Linux, and Windows 10 are out of the initial support contract. Keep portable domain code where sensible, but do not spend early phases implementing other platforms.
- Codec availability depends on the shipped build and hardware. Report capabilities honestly.

### Milestones

| Release | Phases | Actual usable result |
|---|---|---|
| Engineering foundation | 0–2 | Reproducible build, application shell, real media playback and render proof |
| Recorder alpha | 3–5 | Reliable recording, separate sources, cursor metadata, recoverable sessions |
| Editor MVP | 6–9 | Saved projects, multitrack edits, basic effects, predictable export |
| Creator beta | 10–12 | Rich cursor work, captions/audio tools, templates, performance improvements |
| Release candidate / v1 | 13 | Installable, documented, tested core product |
| Optional extensions | 14–15 | AI workflows, advanced effects, interactive publishing and integrations |

No deadline is guaranteed by this document. Re-estimate after the recording, GPU interop, and timeline prototypes. A mature editor is a substantial engineering project even with an AI coding agent.

## 3. Technology stack and version policy

The following is the selected default architecture, not a claim about TechSmith's internal stack.

| Area | Choice | Purpose / constraint |
|---|---|---|
| Language | C++20 | RAII, strong types, standard concurrency; avoid unnecessary template complexity |
| IDE and compiler | Visual Studio, MSVC x64 | Desktop development with C++; select a toolset supported by the chosen Qt release |
| Windows APIs | Windows SDK + C++/WinRT | Graphics capture, COM/WinRT interop, native window/device APIs |
| Build | CMake + Ninja + checked-in presets | Same build graph from Visual Studio and Claude's terminal |
| Dependencies | vcpkg manifest with pinned baseline; pinned Qt SDK | One dependency owner per library; do not mix duplicate Qt/FFmpeg builds |
| UI | Qt 6 Widgets | Main window, dockable panels, media bin, inspector, dialogs, accessibility |
| Timeline UI | Custom QWidget/QPainter viewport | Draw only visible content; do not create a widget per frame/keyframe |
| Video surface | D3D11/DXGI swap chain in a native child HWND hosted by Qt | Explicit render ownership; prove DPI, resizing and composition behavior early |
| Capture | Windows.Graphics.Capture | Window/display acquisition; region capture is a defined crop of a selected display |
| Webcam | Media Foundation Source Reader | Device enumeration and capture; independently timestamped source |
| Audio capture/playback | WASAPI | Microphone, endpoint loopback, playback clock and device handling |
| Decode/demux/encode/mux | FFmpeg libraries | libavformat, libavcodec, libavutil, libswscale, libswresample; libavfilter only where justified |
| GPU composition | Direct3D 11 + HLSL | Scaling, transforms, compositing, supported effects, output surfaces |
| Text/vector overlays | Qt text shaping and QPainter into cached premultiplied textures | Common overlay path for preview and export; support Unicode and font fallback |
| Export hardware encoding | FFmpeg NVENC / QSV / AMF or Media Foundation encoder adapters | Enable only when compiled and runtime initialization succeeds |
| Software encoding | Verified distributable FFmpeg encoder or Media Foundation fallback | Never assume libx264 is present or acceptable for the intended distribution |
| Project document | Versioned JSON using nlohmann/json | Human-readable authoritative edit graph; atomic save and migrations |
| Cache index | SQLite, added when cache requirements justify it | Rebuildable thumbnails/waveforms/proxy/job metadata; not the sole project authority |
| Logs | spdlog | Rotating local logs with sensitive data minimized |
| Tests | GoogleTest + CTest; Qt Test for UI-specific behavior | Core timing/edit tests, integration tests, selected GUI interactions |
| Diagnostics | Visual Studio debugger/profiler, MSVC ASan where supported, D3D debug layer | Memory, performance and graphics validation |
| Formatting/static analysis | clang-format, clang-tidy / MSVC analysis | Pin configuration; gate new actionable warnings |
| Packaging | CMake install + windeployqt + WiX Toolset | Portable staging first; signed installer at release stage |
| CI | Windows CI runner, e.g. GitHub Actions if hosted on GitHub | Build/test/package; GPU and microphone checks remain on real hardware |
| Optional transcription | whisper.cpp | Downloadable local model; separate model licensing and resource budget |
| Optional ML inference | ONNX Runtime with tested CPU/GPU provider | Background segmentation/cleanup only after selecting and validating models |

### Pinning rules

Phase 0 must select and record exact versions, hashes/baselines, download origins, compiler, Windows SDK, architecture, CRT linkage, debug/release conventions, and build flags. Use a mutually supported combination, not an untested collection of newest releases. The references below are live documentation; the installed release may differ.

Default to the official Qt SDK for Qt and vcpkg for small dependencies. Choose one reproducible FFmpeg build source with recorded feature flags; an overlay port or controlled build script may be needed. Do not rely on an arbitrary FFmpeg executable found on PATH. Do not mix MinGW Qt binaries with MSVC objects. Keep DLLs and headers from matching builds.

Create these presets after selecting the toolchain: `windows-debug`, `windows-release`, and corresponding build/test presets. Provide a PowerShell bootstrap/check script that reports missing prerequisites without silently altering system security settings. Personal absolute paths belong in ignored `CMakeUserPresets.json`.

### Licensing and distribution gate

Before selecting distributable dependency builds, inventory Qt modules, FFmpeg configure flags, encoder libraries, fonts, icons, models, assets, and installer tooling. Qt and FFmpeg have multiple licensing configurations; dynamic linking alone does not satisfy every obligation. Do not silently add GPL/nonredistributable components to an intended proprietary build. Do not assume an external FFmpeg subprocess eliminates license obligations. Record notices, source/relinking requirements where applicable, and unresolved distribution issues. See [R04] and [R13].

For development, choose the least restrictive practical configuration and disclose unavailable encoders. Product licensing and codec patent questions must be resolved before public distribution, without blocking unrelated local UI/core work. Never promise that all H.264/HEVC distribution is royalty-free.

## 4. Architecture and module responsibilities

### Application boundaries

| Module | Responsibilities | Must not own |
|---|---|---|
| `core` | IDs, rational time, errors, cancellation, project/edit model, commands | QWidget, capture devices, codec handles |
| `platform/windows` | COM setup, device discovery, native handles, clocks, capture/audio/webcam adapters | Timeline business logic |
| `media` | Probe, demux, decode, encode, resample, timestamps, codec capability discovery | UI widgets |
| `render` | Frame evaluation, D3D resources, composition, effects, color conversion | Mutable editor selection/state |
| `recording` | Session state machine, source synchronization, writer, cursor metadata | Editing commands |
| `editor` | Timeline operations, undo/redo, project editing, selection, playback orchestration | Low-level audio callbacks |
| `jobs` | Import/cache/proxy/export jobs, progress, cancellation, persistence as needed | UI event loop ownership |
| `storage` | Atomic project IO, migrations, media links, cache and recovery | Rendering decisions |
| `ui` | Qt presentation, input, accessibility, preferences | Direct codec or capture callback work |

Prefer clear CMake library targets. Introduce interfaces at replaceable boundaries, not for every class. Wrap COM, AVFrame, AVPacket, contexts, handles and GPU resources in RAII owners. Document thread affinity and resource lifetime in interfaces.

### Processes and failure isolation

Start with a single application process and bounded worker threads. Before release, move export into a worker executable consuming an immutable project snapshot and a structured job description; report progress over a local IPC channel. This protects the UI from export failures. Recorder isolation may follow if evidence justifies it; do not introduce a complex multiprocess architecture before the pipeline works.

### Suggested repository structure

```text
IMPLEMENTATION_PLAN.md
CLAUDE.md
CMakeLists.txt
CMakePresets.json
vcpkg.json
vcpkg-configuration.json
src/
  app/
  core/
  platform/windows/
  media/
  render/
  recording/
  editor/
  jobs/
  storage/
  ui/
resources/
  icons/
  shaders/
  translations/
tests/
  unit/
  integration/
  ui/
  fixtures/
scripts/
  bootstrap.ps1
  build.ps1
  test.ps1
  package.ps1
packaging/
docs/
  PROGRESS.md
  DECISIONS.md
  DEPENDENCIES.md
  TESTING.md
  BUILD_WINDOWS.md
  PROJECT_FORMAT.md
  PERFORMANCE.md
  THIRD_PARTY_NOTICES.md
```

Do not manufacture every empty directory in Phase 0. Add meaningful targets as needed. Keep build products, recordings, credentials, crash dumps, caches, downloaded models, and large private media out of Git. Generate small synthetic fixtures or document their licensed origin.

## 5. Technical contracts that must remain consistent

### 5.1 Time and synchronization

- Use strong types for capture clock time, timeline time, source time, frame index and sample index. No untyped `double seconds` as the persistent editing authority.
- Store time values as integers with explicit rational timebases. Preserve fractional rates such as 30000/1001. Use tested rational rescaling at boundaries.
- Map Windows capture timestamps and audio device/QPC timestamps into a shared monotonic recording epoch. Preserve original timing metadata and discontinuities.
- During playback with audio, use the audio presentation clock as master; without audio use a monotonic clock. Video can drop presentation frames to catch up; audio must not arbitrarily jump.
- During offline export, evaluate every requested output frame and audio sample deterministically; there is no real-time frame dropping.
- Each recording source has its own clock characteristics. Detect and compensate gradual drift with bounded resampling, not periodic destructive sample cuts. Document synchronization tolerances and corrections.
- Pause/resume removes the paused interval consistently from every track and cursor event. Sleep, device removal, and window closure have explicit state transitions.
- Clip source mapping includes in-point, timeline start, speed and duration. Define half-open intervals `[start, end)` to avoid duplicated boundary frames.

### 5.2 Capture and storage

- Use a recording state machine: Idle → Preparing → Recording ↔ Paused → Stopping → Finalizing → Completed; failures route through a recoverable Failed state.
- Record screen, webcam, microphone and loopback as independent sources so the user can edit them separately. A convenience mixed export is not the source of truth.
- Initial durable format: a session folder with manifest, independently playable segmented Matroska media files, cursor event data and recovery journal. Define segment boundaries/timestamps precisely; completed segments must survive an unclean exit. The final active segment may need repair or may be lost; report that honestly.
- For initial proof, a single MKV may be used temporarily; it does not satisfy the recovery milestone.
- Do not record directly into a conventional MP4 and assume it survives crashes. MP4 is initially a final export target.
- Use bounded queues with documented maximum depth. Track pressure, drops and write errors. Never let disk stalls consume unlimited memory.
- Keep capture callbacks short; retain/copy required frame resources before the capture API recycles them. Recreate frame pools on size changes safely.
- Region coordinates must map consistently across logical pixels, physical pixels, monitor DPI, negative desktop coordinates, cropping and rotation.
- Respect Windows restrictions. Protected content, secure desktop and some minimized/closed windows may not yield usable frames. Show a useful explanation; do not bypass protections.

### 5.3 Cursor and keyboard metadata

Capture cursor position, timestamp, shape/hotspot changes, button state and clicks separately. Disable baked-in cursor capture only when supported and verified. If it cannot be disabled, label that recording's editing limitations and avoid double cursors.

Store cursor positions in a defined capture coordinate space and retain the transformation to recorded pixels. Route trims, speed changes, crop and zoom through the same time/geometry mappings as video. Sample efficiently and preserve click timing. Handle cursor shapes/color masks correctly.

Keystroke display is optional and off by default. Prefer explicit shortcut annotations rather than storing arbitrary text. Never claim password-field detection is universally reliable. Any live key visualization needs an obvious recording indicator and pause/off control; do not implement hidden background key logging.

### 5.4 Rendering, decoding, and color

- One frame-evaluation/composition engine serves playback and export. UI handles/selection outlines are a separate presentation layer and never appear in exports.
- Evaluate an immutable project snapshot for each playback/export generation. A seek invalidates stale decode work using generation IDs/cancellation.
- Seek to a keyframe then decode forward to the requested source timestamp. Variable-frame-rate sources use timestamps, not assumed frame-number arithmetic.
- Start with software decode and explicit texture upload. Add hardware decode/zero-copy only after correctness; do not claim zero-copy without measuring actual transfers.
- D3D device contexts must have a documented threading model. Handle device removal, adapter changes, texture formats and output resize.
- Support SDR first; track source primaries, transfer characteristics, matrix and range. Define premultiplied alpha and blend-space rules. Test full/limited range and portrait rotation. Explicitly reject or tone-map HDR with a visible policy; never silently wash out colors.
- Rasterize text/vector overlays consistently and cache textures by content, style, resolution and font. Test Hindi/Devanagari and English rendering, not ASCII only.
- Proxy media must preserve source-time correspondence. Export resolves originals unless the user explicitly requests another behavior.

### 5.5 Project data and persistence

Authoritative project fields include schema version, project ID, canvas size, frame rate/timebase, color policy, assets, tracks, clips, source mappings, effects/keyframes, markers, captions, cursor sources and audio mix settings.

Each asset has a stable ID, relative/preferred path, probe metadata and a content identity strategy. Do not hash a huge movie on the UI thread. Separate timeline document from session UI state and caches.

Use a `.studio-project.json` file plus adjacent media/cache folders initially. A future portable archive must collect assets safely and prevent archive path traversal. Saving never modifies source media.

Use atomic replacement, autosave snapshots and tested schema migrations. Unknown future major versions open read-only or fail clearly. Missing media produces an offline placeholder and relink workflow, not a crash. Relinking verifies identity/duration and warns about mismatches.

### 5.6 Threading and errors

UI thread: widgets and user input. Workers: capture, audio, decode, render, writes and background jobs according to ownership contracts. Audio callbacks never perform disk IO, blocking logs, dialogs, or heavy allocation.

Every long job supports progress and cancellation. Shutdown stops callbacks, drains or aborts writers deliberately, joins workers and releases graphics/COM resources in the correct order. Present actionable user messages with diagnostic IDs; preserve low-level error detail in logs without exposing captured content.

## 6. Phase-by-phase implementation

Every phase ends with a runnable demonstration, updated progress and a verification record. Acceptance targets below are engineering targets, not promises for all hardware.

### Phase 0 — Repository audit, toolchain and risk decisions

**Deliver:** repository inventory; working version pins; architecture decisions; initial build instructions and task checklist.

- Inspect existing source and instructions; record what can be reused.
- Detect compiler, Qt kit, SDK, CMake, Ninja, vcpkg and Git. Document exact setup steps for missing prerequisites.
- Pin supported versions and dependency build flags. Resolve debug/release CRT compatibility.
- Write ADRs for Qt Widgets, D3D11 preview embedding, custom render engine, FFmpeg build/licensing policy, recording container and project time model.
- Evaluate MLT as an alternative editing engine using [R19]. Default remains the custom engine for capture/cursor integration and control. If its cost is unacceptable, document the tradeoff before switching; do not build two editing engines in parallel.
- Establish test machine profile, current known encoder availability and initial performance budget.

**Exit:** minimal C++/Qt window builds in Debug and Release on Windows; CTest runs a genuine small core test; reproducible setup documented. Unknowns are recorded rather than hidden.

### Phase 1 — Application shell and core foundations

**Deliver:** main window with media bin, preview placeholder, timeline area, inspector, menus, keyboard shortcuts, preferences and local logging.

- Establish CMake targets and dependency boundaries.
- Implement rational time, stable IDs, cancellation and error handling.
- Add command-based undo/redo foundation and save/new/open command wiring; disabled features stay visibly disabled.
- Set DPI awareness, scalable layout, keyboard navigation and an original visual style.
- Persist user preferences separately from project content.

**Exit:** resize and use the shell at 100%, 150% and 200% scaling; no clipping of core controls; time conversion tests cover fractional frame rates, negative/intermediate values and long durations.

### Phase 2 — Media and GPU proof, before building the editor

**Deliver:** import one video and play/pause/seek it in the actual D3D-backed preview, with audio.

- Probe and decode through FFmpeg with safe ownership and cancellation.
- Implement a bounded decode queue and audio-clock-driven playback.
- Host the D3D11 surface in Qt; verify native child window behavior, resize, DPI, occlusion, fullscreen and overlay layering.
- Render a test transform and text overlay offscreen and into preview through the same renderer.
- Encode a short rendered fixture through an available encoder, proving the export path now rather than after the timeline is finished.
- Establish capability discovery. Treat compiled encoder names as candidates, not proof of usable hardware.

**Exit:** actual playback and seeking work for a small fixture set; preview/export frames agree within defined pixel tolerances; resource usage remains bounded during repeated seeks. If Qt/D3D hosting fails, resolve it now with an ADR.

### Phase 3 — Screen recording vertical slice

**Deliver:** record a chosen display or window to a playable local video.

- Use Windows.Graphics.Capture and desktop interop, with runtime support checks.
- Add source picker, countdown, recording indicator, elapsed time, stop hotkey and output folder selection.
- Support a defined 1080p30 SDR mode; scale/crop explicitly when source size differs.
- Initially use cursor baked-in if necessary, clearly marking the mode; independent cursor capture arrives in Phase 5.
- Handle source resize/closure, start failure, insufficient disk space and cancellation.
- Record frame/write timing, drops and queue depth to diagnostics.

**Exit:** 10-minute screen recording plays correctly; stop finalizes cleanly; closing the source does not crash or leak resources; unsupported capture gives an actionable message.

### Phase 4 — Audio, webcam and synchronized recording

**Deliver:** screen plus independently editable microphone/system audio and optional webcam.

- Enumerate devices, input meters, gain/mute and selected device persistence.
- Implement WASAPI microphone and endpoint loopback. Recording an entire output endpoint is the default; per-application audio is later and requires separate capability work.
- Normalize internal mix/resampling to 48 kHz float while retaining channel layouts and original timing.
- Add Media Foundation webcam source; keep raw camera media independently editable rather than burning it permanently into the screen source.
- Implement pause/resume for all sources with a shared session clock.
- Detect device changes and discontinuities. Avoid audible monitoring feedback by default.

**Exit:** flash/beep fixture and a 30-minute recording show target A/V offset within ±50 ms at measured start/middle/end on the reference machine. Device unplug and silence are handled without corrupting completed material. Mark physical tests pending if no suitable device is available.

### Phase 5 — Durable sessions and editable cursor capture

**Deliver:** a recoverable recording folder imported automatically into the editor, with cursor metadata.

- Implement segmented recording, manifest/journal checkpoints and recovery discovery at startup.
- Store screen, audio and webcam segment timelines with exact origins; verify segment boundaries do not cause unintended gaps/overlaps.
- Implement cursor position/shape/click recording and cursor-free screen mode where supported.
- Add recovery UI showing recoverable duration and any lost last segment.
- Add region selection with DPI/monitor transform tests.
- Record a neutral recording metadata schema with explicit versioning.

**Exit:** terminate a child recorder process during a controlled fixture; completed segments remain usable and recovery is honest. Ten start/stop cycles do not leak handles. Cursor clicks align with captured actions after pause/resume and region crop.

### Phase 6 — Project model, media bin and persistence

**Deliver:** create/open/save projects, import recordings and external media, relink missing sources.

- Implement authoritative JSON document and schema validation/migrations.
- Add stable IDs and timeline source mappings for recording segments.
- Generate thumbnails and waveform data in cancellable background jobs.
- Implement atomic save, autosave/recovery and missing media placeholders.
- Add undoable project operations without storing giant frame buffers in undo history.
- Support Unicode paths and spaces; protect originals and avoid destructive imports.

**Exit:** save/reopen restores the same project content; changing file paths invokes relink; interrupted save preserves a valid prior version; malformed input reports a clear error.

### Phase 7 — Essential multitrack editing

**Deliver:** a usable timeline with preview and non-destructive editing.

- Video/audio tracks, selection, snapping, playhead, zoom, scrolling, lock/mute/visibility.
- Insert, move, trim, split, delete, ripple delete and intentional gap behavior.
- Link/unlink separately recorded screen/audio/camera clips.
- Copy/paste, keyboard shortcuts, markers and bounded command history.
- Virtualized painting/hit-testing; responsive interaction on long projects.
- Establish compositing order and audio mixing across overlapping clips.

**Exit:** arrange three clips with overlapping audio; undo/redo returns to identical project state; trim/split operations preserve fractional timing; repeated edit/seek operations show no stale frames. Unit/property-style tests cover command inverses and clip boundary invariants.

### Phase 8 — Shared effects and composition

**Deliver:** transforms, titles, annotations and basic transitions visible identically in preview/export.

- Position, scale, crop, rotation, opacity, aspect fit/fill and alignment.
- Text, rectangles, arrows, highlights, blur/pixelation regions and picture-in-picture.
- Keyframes with step/linear/ease interpolation and defined behavior at clip boundaries.
- Fade and cross-dissolve first; do not spend early effort on hundreds of transition presets.
- Basic color controls and consistent overlay textures.
- Treat privacy blur as an effect that users must review; keyframes must cover every frame of the sensitive area.

**Exit:** deterministic reference scenes compare preview and exported frames with explicit tolerances; text renders correctly in English and Devanagari; effects survive save/reopen and undo.

### Phase 9 — Export and Editor MVP

**Deliver:** reliable export dialog, progress, cancellation and playable output.

- Export immutable project snapshots, with resolution, frame rate, quality and audio settings.
- Start with MP4 H.264/AAC when available under the selected dependency configuration; offer a validated alternative when unavailable.
- Enumerate usable encoders and test initialization. Do not silently change codecs or quality assumptions.
- Add a validated software fallback. If no requested encoder can initialize, fail clearly or offer an explicit alternative.
- Evaluate output at exact timestamps through the shared renderer; map and mix source audio using the same project graph.
- Write to a temporary output and rename only after successful finalization. Never overwrite an existing file without a deliberate user action.
- Add export job progress, meaningful errors, disk-space handling and cancellation cleanup.

**Exit:** export an edited project with screen/camera/audio/title/transition; check dimensions, duration, audio sample rate, first/last frames and synchronization using an independent probe/player. Cancellation leaves no misleading finished file. This is the first editor MVP milestone.

### Phase 10 — Creator tools and cursor editing

**Deliver:** editable cursor styling and tutorial-oriented zoom/annotation workflows.

- Cursor size, highlight, click rings, hide/show, smoothing and limited path editing.
- Preserve actual click timestamps while smoothing travel; do not shift clicks visually away from the intended target.
- Apply cursor source mapping correctly under trims, crop, zoom and speed changes.
- Manual zoom/pan animation, freeze frame and configurable callout presets.
- Optional click-driven auto-zoom as an editable suggestion, not an irreversible operation.
- Speed changes with explicitly documented audio behavior; add pitch preservation only with a tested implementation/dependency.
- Shortcut annotations and voiceover recording onto the timeline.

**Exit:** the same recorded action remains aligned with cursor and annotations after trim, speed change and zoom; baked-in cursor imports show limitations; exported overlays match preview.

### Phase 11 — Audio editing and captions

**Deliver:** practical narration cleanup and accessible caption workflows.

- Clip gain/envelopes, fades, peak meter, mute/solo, stereo/channel handling.
- Basic EQ/compression/limiter and loudness measurement/normalization with explicit targets.
- Optional conservative denoise, with reversible settings and before/after monitoring.
- Manual captions, SRT/WebVTT import/export, timing edits, line wrapping and burned-in caption style.
- Plain caption sidecars remain separate from rendered text; document player differences.
- Optional whisper.cpp transcription behind a background job, with model selection, download size/hash verification, cancellation and editable results.
- Validate Hindi, English and mixed-language samples; do not promise perfect transcription or word timestamps.

**Exit:** captions survive edits and export; normalize a known fixture without clipping; review transcription inaccuracies visibly; core editor works offline without downloading an AI model.

### Phase 12 — Performance, templates and larger projects

**Deliver:** reliable editing of longer/high-resolution content and reusable creator assets.

- Proxy generation with timestamp mapping; waveform/thumbnail cache eviction and a storage limit.
- Hardware decode and GPU encode optimization after measuring transfers and bottlenecks.
- Low-resolution preview quality modes that never silently reduce final export quality.
- Reusable title/callout styles, project templates, intro/outro and user-owned media library.
- Collect-project operation with media validation and disk-space checks.
- Add 1080p60 and selected 4K scenarios to the certified hardware matrix.
- Long recording tests of 3–4 hours, periodic sync measurements, disk pressure, cancellation and cache cleanup.

**Exit:** publish measured performance for named hardware, codec and project complexity. Cache remains within configured policy; preview stays interactive on a representative long project; source-to-proxy seeking and original-media export remain correct.

### Phase 13 — Release hardening, packaging and v1

**Deliver:** installable and supportable Windows release candidate.

- Export worker isolation with crash/cancel recovery and versioned IPC job format.
- Package matching Qt plugins, FFmpeg DLLs, runtime dependencies, shaders and notices.
- Test portable staging and WiX installer on a clean standard-user Windows VM without development tools.
- Validate install, upgrade and uninstall. Never remove user recordings/projects on uninstall by default.
- Add opt-in crash reporting only if desired; local diagnostic bundles must disclose contents and exclude private media by default.
- Accessibility pass: keyboard, focus, labels, contrast, screen reader behavior and high DPI.
- Run static analysis, sanitizer-supported tests and graphics resource checks.
- Sign release binaries/installer when a certificate is supplied; no fabricated signature or reputation claims.
- Complete dependency/license inventory and distribution review. Produce checksums, release notes, known limitations and user documentation.
- Implement updates only through a signed, authenticated delivery design; automatic updates are not required for v1.

**Exit:** clean-machine install → record → edit → save/reopen → export → uninstall passes. Required regression matrix has evidence, critical bugs are closed, and pending unsupported scenarios are listed honestly.

### Phase 14 — Optional AI and advanced editing

**Deliver only after the core product is stable.** This phase is a menu of separately scoped projects, not a mandatory single milestone.

- Transcript-based editing with word/time alignment, reversible cuts and preview before applying suggested removals.
- Silence/filler-word suggestions; preserve deliberate pauses and allow correction.
- Background removal via a licensed segmentation model and ONNX Runtime; temporal consistency and edge quality tests.
- Audio enhancement using a selected licensed model; benchmark CPU/GPU memory and quality.
- Motion tracking for callouts and blur, chroma key, richer animation and multicamera/audio synchronization.
- HDR/color-management expansion only with proper metadata, tone mapping, display and export validation.
- Optional TTS through a chosen local model or explicitly configured service. Store credentials in Windows Credential Manager; disclose text uploads and costs. Do not clone a person's voice without their permission.

**Exit per feature:** quality benchmark, model/license inventory, cancellation, resource budget, offline/online behavior and failure modes documented. Model runtime and model weights are separate licensing decisions.

### Phase 15 — Optional publishing and ecosystem

- HTML interactive export with chapters, clickable hotspots and quizzes requires a separate player and web package. Standard MP4 cannot retain interactive behavior.
- SCORM/LMS packaging is a separate standards-integration milestone; select the target version and test in a real LMS.
- Cloud sharing/YouTube upload requires a separate authenticated integration and explicit upload UX. Core application remains functional without it.
- Plugin APIs, third-party effects, team collaboration and marketplaces require versioning/security/product decisions; do not add a plugin system prematurely.
- Cross-platform ports require replacing platform capture/audio/render adapters and a separate test matrix.
- Proprietary Camtasia file interoperability is out of scope unless separately researched and explicitly requested.

**Exit per integration:** defined capability, real end-to-end validation, failure/retry behavior and documented data flow; never represent a stub as a supported service.

## 7. Feature coverage map

| Capability | Planned phase | Notes |
|---|---|---|
| Monitor/window/region recording | 3 / 5 | Explicit capture restrictions |
| Microphone and system sound | 4 | Separate editable sources |
| Webcam picture-in-picture | 4 / 8 | Capture separate; compose in editor |
| Crash recovery | 5 / 13 | Completed segments, autosave, worker failure handling |
| Media library and projects | 6 | Portable collection later |
| Multitrack timeline and undo | 7 | Non-destructive edits |
| Text, callouts, transitions | 8 | Original assets and presets |
| MP4 and codec selection | 9 | Actual build/runtime capability dependent |
| Cursor effects and zoom | 10 | Best with our metadata-enabled recordings |
| Voiceover and speed controls | 10 | Explicit audio treatment |
| Audio tools and captions | 11 | Transcription optional |
| Templates, proxies, 4K | 12 | Hardware-qualified performance |
| Installer and release quality | 13 | Clean-machine testing |
| AI / tracking / HDR | 14 | Separate models and engineering work |
| Interactive player / LMS / cloud | 15 | Separate delivery components |

This roadmap covers major capability categories; it is not an exhaustive guarantee of parity with every current or future Camtasia feature.

## 8. Verification and performance plan

### Automated tests

- Rational time conversion, fractional fps, source/timeline mapping, pause/resume and long durations.
- Edit-command inverses, ripple semantics, linked clips, keyframe interpolation and boundaries.
- Project roundtrip, migrations, malformed documents, missing assets and interrupted atomic save.
- Audio resampling/mixing, channel layouts, silence, clipping and timestamp discontinuities.
- Seek cancellation, bounded queues, export cancellation and end-of-stream flushing.
- Render golden fixtures with tolerances: color bars, alpha, text, crop, rotation, compositing and transitions. Use reference outputs whose origin is recorded.
- Integration fixture with a visual flash and an audio pulse at known times for drift measurement.
- Child-process failure injection for recovery; never abruptly terminate the user's unrelated processes.

### Manual Windows matrix

| Dimension | Minimum coverage |
|---|---|
| GPUs | Intel integrated, NVIDIA, AMD when available; software fallback |
| Displays | One/multiple monitors, mixed DPI, negative coordinates, portrait, unplug/reconnect |
| Capture | Display, window, region, resized/closed source, protected/unsupported source |
| Audio | Mic only, loopback only, both, silent system, unplug, default-device change, Bluetooth if available |
| Media | CFR/VFR, 29.97/59.94, long files, portrait metadata, malformed/truncated file, missing audio |
| Paths | Spaces, Unicode, Hindi names, read-only locations, unavailable removable drive |
| Duration | Short smoke, 30-minute sync, 3–4-hour endurance |
| Recovery | Controlled process crash, disk full, interrupted save, canceled export |
| UI | Keyboard-only, high DPI, minimum supported window size, screen reader essentials |
| Packaging | Clean VM, standard user, upgrade, missing runtime handling, uninstall preserves data |

### Initial measurable targets

- Baseline recording: 1080p30 SDR with mic+loopback for 30 minutes on a documented reference machine, no unexplained timestamp gaps, target under 0.5% video capture drops and no unintended audio discontinuities under normal load.
- A/V sync target: ±50 ms at measured checkpoints. Investigate drift trend even if individual samples pass.
- UI target: input acknowledgement normally below 100 ms; expensive work never blocks the event loop for prolonged periods.
- Preview target: sustain project fps for a simple two-video-layer 1080p30 project on the reference GPU. Lower preview quality explicitly on weaker systems.
- Seek target: measure p50/p95; aim for under 250 ms with a prepared proxy on the reference machine. Long-GOP originals may be slower.
- Memory: bounded queues and caches; no sustained growth across 20 recording/playback/open-close cycles after warm-up. Establish numeric RAM/VRAM budgets from Phase 2 measurements.
- Export: correctness before speed. Report speed as output duration divided by export duration for a named scene/encoder/hardware; never promise universal real-time 4K export.

### Evidence record template

```markdown
## Phase N — status
- Commit / source revision:
- Environment and exact versions:
- Implemented:
- Commands executed:
- Automated results:
- Manual results and fixture names:
- Performance measurements:
- Pending or failed checks:
- Known limitations:
- Next concrete task:
```

The build/test commands below are the intended interface to implement, not a claim that these presets already exist:

```powershell
cmake --preset windows-debug
cmake --build --preset windows-debug
ctest --preset windows-debug --output-on-failure
cmake --preset windows-release
cmake --build --preset windows-release
```

## 9. Biggest risks and explicit responses

| Risk | Response |
|---|---|
| Capture/encode interop is harder than expected | Prove real pipeline in Phases 2–4 before building extensive UI |
| Preview/export differ | Shared renderer, immutable snapshots and golden-frame tests |
| Audio drifts over hours | Common clock mapping, timestamp diagnostics, bounded resampling and endurance fixtures |
| Timeline complexity grows uncontrollably | Small domain model, command tests, defined interval semantics |
| Hardware support is inconsistent | Runtime probing, independent backend adapters, verified fallback, honest UI |
| Native child preview causes overlay issues | Early HWND/Qt spike; all video annotations in shared renderer, not overlapping arbitrary Qt widgets |
| GPL or incompatible dependencies enter unnoticed | Pin build flags, inventory modules, release gate |
| AI features consume schedule and storage | Optional post-MVP jobs and downloadable models |
| Agent loses context or fabricates completion | Progress files, actual command evidence, acceptance checklist |
| Recordings leak private data | Local-first, visible capture state, minimal logs, explicit upload actions |
| User expects exact Camtasia clone immediately | Milestone demos, coverage map, clearly listed exclusions |

## 10. Official references and how to use them

References checked during preparation on 12 December 2026. Links may redirect and documentation can describe newer versions than those installed. Revalidate API availability and version compatibility during Phase 0. These sources explain APIs and comparable systems; architectural recommendations and acceptance targets in this document are proposed project decisions.

### Product and UI/toolchain

- **[R01] TechSmith Camtasia features:** https://www.techsmith.com/camtasia/features/ — workflow/capability reference only; do not copy proprietary assets or assume internal implementation.
- **[R02] Qt supported platforms:** https://doc.qt.io/qt-6/supported-platforms.html — choose the supported OS/compiler/Qt combination.
- **[R03] Qt for Windows:** https://doc.qt.io/qt-6/windows.html — platform setup and constraints.
- **[R04] Qt licensing:** https://doc.qt.io/qt-6/licensing.html — module-specific distribution obligations.
- **[R05] Qt Windows deployment:** https://doc.qt.io/qt-6/windows-deployment.html — deployment tooling and runtime files.
- **[R06] Visual Studio C++ and build systems:** https://learn.microsoft.com/en-us/cpp/build/projects-and-build-systems-cpp — IDE versus compiler/build-system responsibilities.
- **[R07] CMake presets:** https://cmake.org/cmake/help/latest/manual/cmake-presets.7.html — reproducible configure/build/test interfaces.
- **[R08] vcpkg manifest mode:** https://learn.microsoft.com/en-us/vcpkg/consume/manifest-mode — dependency manifests; use version/baseline documentation for exact pinning.

### Windows capture and media

- **[R09] Windows screen capture:** https://learn.microsoft.com/en-us/windows/apps/develop/media-authoring-processing/screen-capture — Graphics Capture concepts and limitations.
- **[R10] Desktop window capture interop:** https://learn.microsoft.com/en-us/windows/win32/api/windows.graphics.capture.interop/nf-windows-graphics-capture-interop-igraphicscaptureiteminterop-createforwindow — native window capture item creation and OS availability.
- **[R11] WASAPI loopback recording:** https://learn.microsoft.com/en-us/windows/win32/coreaudio/loopback-recording — endpoint loopback behavior.
- **[R12] Media Foundation capture:** https://learn.microsoft.com/en-us/windows/win32/medfound/audio-video-capture-in-media-foundation — camera/source reader foundations.

### Processing, examples and optional ML

- **[R13] FFmpeg licensing:** https://ffmpeg.org/legal.html — build options and distribution implications; not a blanket license for all configurations.
- **[R14] FFmpeg documentation:** https://ffmpeg.org/documentation.html — library/API documentation; use the matching library version.
- **[R15] FFmpeg general documentation:** https://ffmpeg.org/general.html — codec/library/hardware integration background.
- **[R16] FFmpeg CLI reference:** https://ffmpeg.org/ffmpeg.html — diagnostic/prototyping commands; the application engine primarily uses libraries.
- **[R17] OBS Studio source:** https://github.com/obsproject/obs-studio — reference architecture for native capture/composition; respect its license before reusing code.
- **[R18] Kdenlive architecture overview:** https://kdenlive.org/about/ — example of C++/Qt with MLT and FFmpeg.
- **[R19] MLT framework:** https://www.mltframework.org/ — alternative existing editing engine to evaluate in Phase 0.
- **[R20] Shotcut source/build information:** https://github.com/mltframework/shotcut — another Qt/MLT editor reference; license applies to code reuse.
- **[R21] whisper.cpp:** https://github.com/ggml-org/whisper.cpp — optional local speech transcription implementation and model setup.
- **[R22] ONNX Runtime DirectML provider:** https://onnxruntime.ai/docs/execution-providers/DirectML-ExecutionProvider.html — one possible Windows GPU inference route; validate current provider guidance before selecting it.

These links are not instructions to download every library immediately. Add a dependency only when its phase requires it, verify its official origin/license, and record the exact revision.

## 11. First action after reading this file

Claude: inspect the repository and toolchain, summarize the existing state, create the progress/decision/dependency records, and begin Phase 0. Do not start with advanced AI, a complex timeline, hundreds of effects, or a decorative UI disconnected from a real media pipeline.

When the foundation is ready, prove playback/render/export, then prove recording and synchronization. Keep each completed milestone usable while moving toward the full editor.
