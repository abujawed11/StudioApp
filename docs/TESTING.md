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
| `Rational.*`, `Rescale.*` | `studio_core_tests` | Normalization, invalid input, rounding modes at fractional fps, negative values, halfway cases, exact conversions, 24 h durations, lossless frame↔ns round trip (−1000…200 000 frames at 29.97), 128-bit intermediates, overflow detection |

## Evidence log

### 2026-12-12 — Phase 0, before Qt and GoogleTest are installed

- **Core compile check (executed).** Configured with the VS-bundled CMake 4.3.1 and Ninja, MSVC 14.52,
  Debug, `-DSTUDIOAPP_BUILD_APP=OFF -DSTUDIOAPP_BUILD_TESTS=OFF`, in a scratch build directory.
  `studio_core.lib` built with `/W4` and no warnings.
- **Scratch smoke program (executed, not part of the suite).** It compiled `Rational.cpp` with a small
  standalone checker and covered rounding modes, negative values, halfway cases, a 128-bit intermediate,
  INT64_MIN identity, the 200k-frame round trip and overflow. Result: `OK (0 failures)`.
- **GoogleTest suite: NOT YET RUN.** It needs the first vcpkg restore in Visual Studio (owner action).
- **Qt window: NOT YET BUILT.** Qt 6.12 is not installed yet.

## Manual Windows checks

Tracked per phase in `docs/PROGRESS.md`. Hardware-dependent checks that cannot be done are
marked `PENDING MANUAL VALIDATION`.
