# N/RGB v1.1.0 — QA Report

Date: 2026-12-13. Environment: Linux build host, MinGW-w64
cross-compile for Windows binaries. Hardware claims are limited
to what was already verified on the owner's TUF B850M-E WIFI
(static/breathing, both ARGB headers).

## Backend

- `ctest --test-dir build-native`: **19/19 suites passed**
  (baseline 17/17; new streaming + universal suites).
- `nrgb_backend_tests`: 94/94 checks.
- `nrgb_streaming_tests`: 42 checks, 0 failures (renderer
  distinctness, brightness/saturation/illumination, speed phase,
  stop lifecycle, HID-error halt, queue ordering/cancel/timeout,
  profile sat/illum roundtrip).
- `nrgb_universal_tests`: 117 checks, 0 failures (five canonical
  statuses, four PRIME X570 profiles COMPATIBLE/not controllable,
  independent adapters, protocol selection, safety decisions,
  lighting catalogue, roadmap P1–P10, EVGA GTX 960 DETECTED ONLY).
- Protocol smoke (native backend): ping version 1.1.0, protocol
  1.1, `stream-stop` listed; getEffects includes comet/gradient/
  color-cycle/per-led; stream-stop returns wasStreaming=false,
  hardwareCommandSent=false; saturation 101 refused with nothing
  sent; comet on the gradient path refused; getCapabilities and
  detect return universal adapters/profiles/roadmap and gpus.
- Backend ping: median 0.052 ms, min 0.033 ms, max 0.157 ms
  (50 requests, Linux pipe, this environment).
- Windows backend built with MinGW: `nrgb-backend.exe`
  2,330,624 bytes, copied into the Electron package with the
  updated `device-database.json` (488,061 bytes).

## Frontend

- `npm test`: **33 passed, 0 failed** (baseline 27).
- `npm run typecheck`: passed.
- `npm run build`: passed; route `/` 29.9 kB, First Load JS
  114 kB, shared 83.8 kB; `out/` 1,172,850 bytes, 33 files.

## Package

- Windows portable built with electron-builder (maximum
  compression): `NRGB-Electron-Portable.exe`.
- NSIS installer was attempted and **could not be built in this
  environment**: electron-builder fails with `wine process failed
  ENOENT` (no Wine installed). The incomplete 223 KB setup stub
  is not shipped. Portable is the deliverable; installer needs a
  Windows/Wine build host.
- Final portable/ZIP sizes and SHA256 are recorded in the
  delivery report and in `SHA256SUMS` inside the ZIP.

## nrgb-source.md merge review

Taken/kept (already present or newly applied): dark-purple design
tokens, fade-up/soft-pulse/LED reflection animations, hover lift
+ glow, range focus-visible ring, effect dropdown keyboard/
Escape/aria, sr-only + aria-live announcements, reduced-motion
handling, themeColor metadata; newly applied: dropdown
`aria-hidden` when closed. The source file's Next 16 `Viewport`
export does not exist in this project's Next version, so
themeColor stays in metadata (typecheck-verified).

Left out, with reasons: red `#ff3b5c` and the old swatch set
(calibrated swatches already fixed), dummy devices/zones
(ROG Strix B650-A, Corsair RAM supported, fake zones), OpenRGB
SDK About text and version 2.4.1 (false claims), Vercel Analytics
and `generator: v0.app` (not wanted in the desktop app), Geist
fonts (current Inter/JetBrains Mono design preserved), static
sidebar image (replaced by the animated preview), fake Apply
success state, settings local state (real persisted settings
exist), Supported/Not supported labels (canonical five statuses
instead), brightness 80 / speed 55 defaults (identity defaults
100/50 already fixed).

## NOT VERIFIED / NOT MEASURED

- Streamed effects on real hardware (owner Apply test pending).
- PRIME X570 family physical test; GPU lighting control;
  MSI/Gigabyte/ASRock/Colorful/RAM/12V control.
- WebView2 host: NOT BUILT / NOT MEASURED (no SDK here).
- Windows RAM/CPU/startup/apply timing: NOT MEASURED.
- Electron ~226 MB of 227.7 MB total (owner PC audit); 100 MB
  not claimed.
