# Building StudioApp on Windows

Supported development host: Windows 11 x64 with Visual Studio 2026. Scripts in
`scripts/` only **check** prerequisites; they never install anything.

## 1. Check what you have

```powershell
powershell -ExecutionPolicy Bypass -File scripts\bootstrap.ps1
```

Each `[MISS]` line says what to install. Fix those, then run the check again.

## 2. Visual Studio components

Open **Visual Studio Installer → Modify** and make sure these are installed:

| Where in the installer | Item |
|---|---|
| Workloads | **Desktop development with C++** |
| Individual components | MSVC v14.5x x64/x86 build tools (latest) |
| Individual components | C++ CMake tools for Windows |
| Individual components | vcpkg package manager |
| Individual components | Windows 11 SDK (10.0.26100.0) |
| Individual components (recommended) | C++ AddressSanitizer, Test Adapter for Google Test |

The reference machine already has all of these (see `docs/DEPENDENCIES.md`).

## 3. Qt 6.12 (not available from the Visual Studio Installer)

Qt comes from Qt's official installer, not from Visual Studio.

1. Download the **Qt Online Installer** from the official Qt site:
   https://www.qt.io/download-qt-installer-oss (open-source edition, requires a free Qt account).
2. Run it and choose **Custom installation**. Choose any local or always-attached drive with
   several GB free. On the reference machine C: is nearly full, so Qt goes to `H:\Qt` (the external
   SSD that also holds Visual Studio). That drive must keep the letter `H:`.
3. Under **Qt → Qt 6.12.x** select only:
   - **MSVC 2026 64-bit**. If the installer offers only **MSVC 2022 64-bit**, choose that instead;
     it links with the VS 2026 compiler.
   - Leave Android, WebAssembly, MinGW, sources and extra modules unchecked for now.
   - "Qt Debug Information Files" are optional and very large; skip them unless you need to debug into Qt.
4. Leave **Qt Creator** selected or unselect it. StudioApp does not need it.
5. Finish the install, then set a **user environment variable** so CMake can find Qt:
   - Start menu → "Edit environment variables for your account" → **New…**
   - Name: `Qt6_ROOT`
   - Value: e.g. `H:\Qt\6.12.0\msvc2026_64` (use the folder that actually exists; it contains `bin\` and `lib\cmake\Qt6\`).
6. **Restart Visual Studio** (and any terminal) so it sees the new variable.

Optional: the **Qt Visual Studio Tools** extension (Visual Studio → Extensions → Manage Extensions → search "Qt Visual Studio Tools")
adds Qt-aware debugging visualizers. It is not required; the CMake build finds Qt through `Qt6_ROOT`.

## 4. Open and build in Visual Studio

1. **File → Open → Folder…** and select the repository root.
2. In the toolbar configuration dropdown choose **Windows x64 Debug** (`windows-debug`).
3. Visual Studio runs CMake. On the first configure, Visual Studio's bundled vcpkg reads
   `vcpkg.json` and downloads/builds the declared libraries (currently FFmpeg, GoogleTest, and spdlog with fmt; see `NEW_PC_SETUP.md` for timings) into
   `out/build/<preset>/vcpkg_installed`. This is project-local and takes a few minutes the first time.
   **When `vcpkg.json` changes**, run **Project → Delete Cache and Reconfigure** for each preset you use.
4. **Build → Build All**. A post-build `windeployqt` step copies the Qt DLLs next to `StudioApp.exe`.
5. Run the app: in the startup-item dropdown next to the green ▶, choose **`StudioApp.exe`**,
   then press **▶ / F5** (debug) or **Ctrl+F5** (no debugger). Executables are built into
   `out/build/<preset>/` (the build root). Older copies under `src\app\` or `tests\` are stale leftovers
   from Phase 0 and can be ignored.
6. Run the tests: **Test → Test Explorer → Run All**.

On the reference machine the Qt 6.12.1 installer offered only **MSVC 2022 64-bit**, so
`Qt6_ROOT = H:\Qt\6.12.1\msvc2022_64`. It works with the VS 2026 compiler.

## 5. Build from a terminal (same presets)

```powershell
scripts\build.ps1                          # windows-debug: configure, build, test
scripts\build.ps1 -Preset windows-release
```

`build.ps1` enters the Visual Studio x64 developer environment and then runs:

```powershell
cmake --preset windows-debug
cmake --build --preset windows-debug
ctest --preset windows-debug
```

To build only the core library and tests without Qt, add `-DSTUDIOAPP_BUILD_APP=OFF` to the configure step.

## Personal settings

Machine-specific paths belong in `CMakeUserPresets.json` (ignored by Git), never in `CMakePresets.json`.

## FFmpeg (vcpkg) build notes

- The first configure after adding FFmpeg compiles it from source (MSYS2 + MSVC). It took about 19 minutes on the reference laptop.
- Set the user variables `VCPKG_DEFAULT_BINARY_CACHE=H:\vcpkg\archives` and `VCPKG_DOWNLOADS=H:\vcpkg\downloads` so that the downloads and the binary cache stay off the nearly full C: drive. The second preset then restores FFmpeg from that cache in seconds.
- Configure **one preset at a time**. Running both at the same time is suspected to have caused a configure failure (`zlib not found using pkg-config`).
- If the FFmpeg build fails with `Device or resource busy`, real-time antivirus is locking a temporary file (Kaspersky is installed here). Retry first. If it happens again, the owner may choose to exclude `out\` and `H:\vcpkg` from real-time scanning.
