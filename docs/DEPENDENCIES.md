# Dependencies and Toolchain Pins

Record exact versions as they are actually installed. "Pending" means not yet
installed or not yet verified on this machine.

## Toolchain (detected 2026-12-12 on the reference machine)

| Item | Version / value | Origin | Notes |
|---|---|---|---|
| Visual Studio | Community 2026, 18.12.12412.261 | Microsoft | Installed at `H:\Microsoft Visual Studio\Visual Studio` |
| MSVC toolset | 14.52.37025 | VS component `VC.Tools.x86.x64` | x64 host/target |
| Windows SDK | 10.0.26100.0 | VS component `Windows11SDK.26100` | |
| CMake | 4.3.1-msvc1 | VS-bundled | Presets require ≥ 3.25 |
| Ninja | 1.13.2 | VS-bundled | |
| vcpkg tool | 2026-09-26-51bf87ca6e9bf3e622d84ff323bd202ab1ca0c0b | VS-bundled (`VC\vcpkg`) | |
| vcpkg registry baseline | `db20020a4860fff83f4345c0f67f24eba553b7d7` | github.com/microsoft/vcpkg `master`, read 2026-12-12 | `vcpkg-configuration.json` |
| Git | 2.50.1.windows.1 | Git for Windows | |
| CRT | Dynamic `/MD` and `/MDd` | — | ADR-007 |
| Triplet | `x64-windows` | vcpkg | |

## Libraries

| Library | Version | Source | License | Shipped? | Status |
|---|---|---|---|---|---|
| Qt 6 (Core, Gui, Widgets) | **6.12.1**, kit `msvc2022_64` at `H:\Qt\6.12.1\msvc2022_64` | Official Qt Online Installer (open-source). Only the MSVC 2022 64-bit kit is offered for 6.12.1; it links with the MSVC 14.52 / VS 2026 toolset (verified by build) | LGPLv3 / GPL / commercial (per module) | Yes, as DLLs | Installed 2026-12-12 |
| GoogleTest | **1.18.0** | vcpkg `gtest` at the pinned baseline | BSD-3-Clause | No, tests only | Restored by VS configure 2026-12-12 |
| FFmpeg libraries | **9.1#3** (avcodec-63, avformat-63, avutil-61, swresample-7, swscale-10) | vcpkg `ffmpeg`, no default features; features avcodec, avformat, swresample, swscale, nvcodec, qsv, amf, zlib (ADR-004) | LGPL-2.1+ configuration (runtime `avcodec_license()` check pending) | Yes | Built by VS configure 2026-12-12 (about 19 min, cached in `H:\vcpkg\archives`) |
| libvpl | port dependency of `ffmpeg[qsv]` | vcpkg | MIT | Yes | Built 2026-12-12 |
| amd-amf headers | 1.5.3#1 | vcpkg, dependency of `ffmpeg[amf]` | MIT | Headers only | Built 2026-12-12 |
| nlohmann/json | — | vcpkg | MIT | Yes | Not added (Phase 6) |
| spdlog | **1.17.0#1** | vcpkg `spdlog` at the pinned baseline (compiled library) | MIT | Yes | Restored by VS configure 2026-12-12 |
| fmt | **12.2.1** | vcpkg, a dependency of spdlog | MIT | Yes | Restored by VS configure 2026-12-12 |

## Tools present on the machine but not part of the build

| Tool | Version | Use |
|---|---|---|
| `ffmpeg.exe` / `ffprobe.exe` on PATH (`C:\Path_Program`) | gyan.dev full build, 2024-05-02 git-71669f2ad5 | Independent probe/diagnostics only. GPL build: never linked or shipped (ADR-004) |
| Python | 3.13 | Optional scripting; not required by the build |
| `windeployqt` | Qt 6.12.1 | Post-build step on `StudioApp` copies the Qt DLLs and plugins next to the exe for development runs. Not a release packaging step |

Qt modules currently deployed by `windeployqt` for the app: Core, Gui, Widgets, plus Network and Svg pulled in by
plugins (TLS/network-information, SVG icon engine). Tests also use Qt Test. Review this list in Phase 13 for packaging and licensing.

Runtime data locations (outside the repository):
- Preferences: `%APPDATA%\StudioApp\StudioApp.ini`
- Logs: `%LOCALAPPDATA%\StudioApp\logs\studioapp.log` (rotating, 5 MB × 5 files maximum)

## Licensing inventory (open items before any distribution)

- Qt: decide between LGPLv3 dynamic linking with relinking/notice obligations, or a commercial license. Inventory every Qt module that gets added.
- FFmpeg: record the exact configure flags of the build that ships, and confirm that no GPL or nonfree components are included.
- H.264/HEVC/AAC patent licensing: unresolved, and must be reviewed before public release.
- Fonts, icons and other assets: none added yet. All must be original or carry recorded licenses.
