# Moving StudioApp to another PC (push to GitHub, then clone and build)

This is the checklist for publishing the code to GitHub on one PC and building it on another.
For details on each tool, see `BUILD_WINDOWS.md`.

---

## Part A: on this PC, before you push

1. **Check what will be committed.** In a terminal at the repo root:
   ```powershell
   git status
   ```
   Only source files should appear: `src/`, `tests/`, `docs/`, `scripts/`, `resources/`, `CMakeLists.txt`,
   `CMakePresets.json`, `vcpkg.json`, `vcpkg-configuration.json`, `CLAUDE.md`, `IMPLEMENTATION_PLAN.md`
   and `.gitignore`.
   These must **not** appear (`.gitignore` already excludes them):
   - `out/`: build output, FFmpeg and all compiled libraries, several GB
   - `.vs/`: Visual Studio's private cache
   - `*.log`, `*.exe`, `*.dll`, recordings, `.env`
2. **Never commit secrets** such as passwords, tokens or `.env` files.
   `.claude/settings.local.json` is ignored on purpose.
3. **Create the GitHub repository and push.** Use the GitHub website: **New repository**, Private
   recommended, and **don't** add a README or `.gitignore` there, because the repo already has them. Then run:
   ```powershell
   git remote add origin https://github.com/<your-account>/StudioApp.git
   git branch -M main
   git push -u origin main
   ```
   Git for Windows opens a browser window to sign in the first time.

What travels with the code: all source, the CMake presets, and the **exact library versions**.
`vcpkg-configuration.json` pins the vcpkg baseline, so the other PC gets the same FFmpeg 9.1, spdlog,
GoogleTest and so on.
What does **not** travel: Visual Studio, Qt, environment variables and compiled libraries. Part B sets these up.

---

## Part B: on the new PC (one-time setup)

### B1. Install Visual Studio 2026 (Community is fine)

In the **Visual Studio Installer** (Modify, or a fresh install), select:

| Where | What |
|---|---|
| Workloads | **Desktop development with C++** |
| Individual components | MSVC v14.5x x64/x86 build tools (latest) |
| Individual components | **C++ CMake tools for Windows** |
| Individual components | **vcpkg package manager** |
| Individual components | Windows 11 SDK (10.0.26100.0) |
| Optional | Test Adapter for Google Test, C++ AddressSanitizer |

Git usually comes with Visual Studio ("Git for Windows" component). If `git --version` fails in a
terminal, add that component.

### B2. Install Qt 6.12.1 (from Qt's own installer, not Visual Studio)

1. Download the **Qt Online Installer** (open-source) from https://www.qt.io/download-qt-installer-oss
   and sign in with your Qt account.
2. Choose **Custom installation**. Choose a drive with about 3 GB free; the path doesn't matter.
3. Under **Qt → Qt 6.12.1** tick only **MSVC 2022 64-bit**, or **MSVC 2026 64-bit** if it is offered.
   Leave everything else unticked.
4. Set a **user environment variable**: Start → "Edit environment variables for your account" → **New…**

   | Name | Value (example; use your real install path) |
   |---|---|
   | `Qt6_ROOT` | `C:\Qt\6.12.1\msvc2022_64` |

   The folder must contain `bin\` and `lib\cmake\Qt6\`.

### B3. (Recommended) Keep vcpkg's cache off a small C: drive

The first build compiles FFmpeg from source and downloads about 1 GB of tools. To keep that off C:,
create two folders on a bigger drive and add two more **user environment variables**:

| Name | Example value |
|---|---|
| `VCPKG_DOWNLOADS` | `D:\vcpkg\downloads` |
| `VCPKG_DEFAULT_BINARY_CACHE` | `D:\vcpkg\archives` |

Skip this step if C: has plenty of space (more than 20 GB free).

**Tip, to avoid the 20-minute FFmpeg build:** copy the folder `H:\vcpkg\archives` from this PC into the
new PC's `VCPKG_DEFAULT_BINARY_CACHE` folder. vcpkg reuses those prebuilt packages **only if** the
compiler and Visual Studio version match exactly. If they don't, it rebuilds, which is harmless, just slower.

### B4. Restart

Close and reopen Visual Studio and any terminals, so they see the new environment variables.

### B5. Check prerequisites (read-only, installs nothing)

```powershell
git clone https://github.com/<your-account>/StudioApp.git
cd StudioApp
powershell -ExecutionPolicy Bypass -File scripts\bootstrap.ps1
```

Fix anything marked `[MISS]`, then run the check again.

---

## Part C: first build on the new PC

1. Visual Studio → **File → Open → Folder…** → select the cloned `StudioApp` folder.
2. Toolbar configuration dropdown → **windows-debug**. Visual Studio runs CMake, and vcpkg builds the
   libraries from `vcpkg.json`.
   - **The first time takes about 20–40 minutes**, mostly FFmpeg. Watch **Output → Show output from: CMake**.
     It is done when it says the CMake generation finished.
3. When Debug is finished, switch the dropdown to **windows-release** and let it configure. This takes seconds,
   because it reuses the cache.
   **Configure one preset at a time.** Running both at once caused a failure on this PC.
4. **Build → Build All**.
5. Run: next to the green ▶ choose **StudioApp.exe**, then press **Ctrl+F5**.
6. Tests: **Test → Test Explorer → Run All**, or in a terminal:
   ```powershell
   scripts\build.ps1                          # Debug: configure + build + all tests
   scripts\build.ps1 -Preset windows-release
   ```
   Expected result: all tests pass (39/39 as of Phase 2 start).

---

## Part D: day-to-day on either PC

| Situation | What to do |
|---|---|
| Start working | `git pull` |
| Finish working | `git add -A`, `git commit -m "..."`, `git push` |
| After a pull changed `vcpkg.json` | VS → **Project → Delete Cache and Reconfigure**, for each preset, one at a time |
| After a pull changed only code | Just **Build** |
| Build acts strangely after a pull | **Project → Delete Cache and Reconfigure**. Deleting the `out\` folder is also safe; it's all regenerated |

Never copy the `out\` folder between PCs. It contains absolute paths and is rebuilt automatically.

---

## Troubleshooting

| Symptom | Cause and fix |
|---|---|
| `Could not find Qt6` during configure | `Qt6_ROOT` is missing or points to the wrong folder. Fix it and restart VS |
| FFmpeg build fails with `Device or resource busy` | Antivirus locked a temporary file. Retry. If it repeats, you may exclude the repo's `out\` folder and your vcpkg cache folder from real-time scanning (your choice) |
| FFmpeg configure fails with `zlib not found using pkg-config` | Two presets were configuring at once. Let one finish, then **Delete Cache and Reconfigure** the other |
| App starts but says a Qt DLL is missing | Rebuild. The post-build `windeployqt` step copies the Qt DLLs next to the exe |
| `git push` is rejected | Run `git pull` first, then push |
| C: drive fills up | Set the two `VCPKG_*` variables from step B3, restart VS, and delete `%LOCALAPPDATA%\vcpkg\downloads` |
