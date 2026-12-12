# Performance: Reference Machine and Budgets

## Reference machine (detected 2026-12-12)

| Item | Value |
|---|---|
| CPU | Intel Core i7-9750H @ 2.60 GHz (6 cores / 12 threads) |
| RAM | 16 GB |
| GPU 1 | Intel UHD Graphics 630, driver 26.20.100.6911 |
| GPU 2 | NVIDIA GeForce GTX 1650, driver 32.0.15.5597 |
| Display | 1 internal display, 1920×1080 physical, **125% scaling** (1536×864 logical) |
| OS | Windows 11 Home, build 26300 |
| Storage | C: internal NVMe (nearly full: ~6 GB free). Repository on D: (internal SATA HDD). Visual Studio and Qt on H: (Samsung T7 USB SSD, external) |

### Hardware notes that affect design

- **Hybrid (Optimus-style) laptop.** The internal display is most likely driven by the Intel iGPU.
  Windows.Graphics.Capture delivers frames on the D3D device we create, but desktop composition happens
  on the display adapter. NVENC needs the NVIDIA device, so capture on one adapter and encode on the other
  may cost a cross-adapter copy. **Measure in Phases 2–3:** which adapter the app runs on, how long
  capture-to-encode transfers take, and whether QSV on the iGPU is the better default here.
- **Encoder candidates.** The diagnostic `ffmpeg.exe` on PATH *lists* `h264_nvenc`, `h264_qsv`,
  `h264_amf` and `h264_mf`. A listing only means the encoder was compiled in. It does not prove the
  encoder works at runtime. AMF cannot work (no AMD GPU). NVENC on a GTX 1650 (Turing TU117) and QSV on
  UHD 630 must each be confirmed by successful runtime initialization in Phase 2.
- 125% scaling is the default DPI test case on this machine. 100%, 150% and 200% must also be checked (Phase 1).

## Initial targets (from the implementation plan; not yet measured)

| Area | Target |
|---|---|
| Baseline recording | 1080p30 SDR + mic + loopback for 30 minutes, under 0.5% video drops, no unexplained timestamp gaps |
| A/V sync | ±50 ms at start, middle and end checkpoints |
| UI responsiveness | Input acknowledged in under 100 ms; no prolonged event-loop blocking |
| Preview | Sustained project fps for a two-layer 1080p30 project on the reference GPU |
| Seek | p50/p95 measured; aim for under 250 ms with a proxy |
| Memory | No sustained growth across 20 record, play and open/close cycles |

Numeric RAM/VRAM budgets will be set from Phase 2 measurements. None are invented here.

## Measurements

### 2026-12-12: Playback timing (Phase 2)

Source: `studio_playback_tests` (`AudioSink.WasapiClockFollowsWallClock`, `PlaybackTest.RealTimePlaybackKeepsSync`) and the UI test log, Release build, on the reference machine's Realtek speakers.

| Measure | Result |
|---|---|
| WASAPI shared format | 48 kHz, 2 ch, float32, 100 ms buffer, event-driven |
| Audio clock vs wall clock after 0.5 s | 0.496–0.501 s vs 0.511–0.514 s (difference is the device start latency) |
| 2 s of 320x180 A/V playback | 2.01–2.04 s; 60/60 frames shown, 0 dropped, 0 underruns |
| Shown frame behind the audio clock (worst) | 19–23 ms (one frame is 33 ms; the UI timer runs every 4 ms) |
| `play()` start-up (seek, prefill, first frame) | 1–10 ms for the test fixture |
| UI playback, 1 s clip | 1032 ms; Debug: 27 shown and 3 dropped (Release: 30 shown, 0 dropped) |

Not measured yet: 1080p and 4K real files (software decode cost), CPU usage while playing, Bluetooth latency. The audio device's output latency is not subtracted from the clock yet; this needs a lip-sync check on real hardware.

### 2026-12-12: GPU adapters and preview device (Phase 2)

Source: `studio_render_tests` (`Gpu.EnumeratesAdapters`, `Renderer.CreatesDeviceAndReportsAdapter`) and the UI test log.

| DXGI preference | Adapter order |
|---|---|
| Default (Windows choice for the app) | Intel UHD Graphics 630 (128 MiB dedicated), NVIDIA GeForce GTX 1650 (3935 MiB), Microsoft Basic Render Driver |
| High performance | GTX 1650, UHD 630, Basic Render Driver |
| Minimum power | UHD 630, GTX 1650, Basic Render Driver |

- **The preview D3D11 device runs on the Intel UHD 630**, feature level 11_1 (the default order puts the iGPU first). The internal panel is driven by the iGPU, so presenting there avoids a cross-adapter copy for the preview.
- The preview swap chain is sized in physical pixels: a preview of about 726x380 logical pixels at 125% scaling gives a 908x475 swap chain.
- Not yet measured: decode-to-present latency, CPU usage while scrubbing, cross-adapter transfer cost to NVENC, hardware decode. These come with playback (next task) and encode.
- Software decode memory: 300 random video and audio seeks after warm-up gave 0 to 0.004 MiB private-memory growth (Debug and Release).
