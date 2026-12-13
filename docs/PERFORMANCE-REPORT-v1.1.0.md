# N/RGB v1.1.0 — Performance Report

Measured in this build environment (Linux) on 2026-12-13 unless
stated otherwise. Windows RAM/CPU/startup/apply timing:
**NOT MEASURED**. No speed or memory claim is made beyond these
numbers.

## Memory truth (owner PC audit, v1.0.1)

- Total 227.7 MB, backend 1.6 MB, Electron ~226 MB.
- Electron cannot plausibly reach 100 MB. WebView2 host is the
  only plausible route: **NOT BUILT / NOT MEASURED** (no WebView2
  SDK headers/loader in this environment). 100 MB is not claimed.

## Bundle / binary sizes (measured)

| Item | Before | v1.1.0 |
|---|---:|---:|
| Frontend `out/` | 1,110,240 bytes (32 files) | 1,172,850 bytes (33 files) |
| Backend exe (Windows, MinGW) | 2,173,952 bytes | 2,330,624 bytes |
| First Load JS | — | 114 kB (route `/` 29.9 kB, shared 83.8 kB) |

`out/` grew because of the new effects, animated preview,
titlebar and compatibility profiles; no bundle-shrink claim is
made. Polyfills chunk is still present. Runtime dependencies were
pruned to clsx, lucide-react, next, react, react-dom,
tailwind-merge; physical `node_modules` was not pruned and no
size improvement is claimed for it.

## Backend ping (this environment, Linux native backend)

50 sequential ping requests over the protocol pipe:
median 0.052 ms, min 0.033 ms, max 0.157 ms. This is a local
pipe measurement, not a Windows or hardware number.

## Streaming

Worker streams EC40 frames at ~20 fps with latest-frame-wins
coalescing; phase comes from elapsed time so late frames skip
ahead. CPU cost on Windows: NOT MEASURED. Preview animation is
CSS-only, fps-capped (30 normal / 15 low-CPU), paused when the
document is hidden, and disabled under reduced-motion.

## Package sizes

Portable built with maximum compression; NSIS installer could
not be built here (`wine ENOENT`, no Wine in this environment)
and its incomplete stub is not shipped. Final portable/ZIP
sizes are in the delivery report and `SHA256SUMS`.
