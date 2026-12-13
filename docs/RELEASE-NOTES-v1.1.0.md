# N/RGB v1.1.0 — Release Notes

Date: 2026-12-13 · Copyright © 2026 Dawood Musa · GPL-3.0

Compatibility statuses are exactly five, everywhere:
**VERIFIED / COMPATIBLE / DETECTED ONLY / UNSUPPORTED /
NOT VERIFIED**. Detection and controllability are separate facts;
only a VERIFIED exact controller may receive commands.

## Streaming lighting engine (the big fix)

- Animated effects are rendered in software and streamed as EC40
  direct frames at ~20 fps by a worker thread (HID session, Gen1
  select and EC35 0xFF once; latest frame wins; generation counter;
  stop on off/static/firmware/restore/detect/release/sleep/EOF/
  conflict/halt; HID error stops immediately with a safety halt,
  no retry; no EC3F while streaming).
- This fixes the v1.0.1 root cause: default brightness 80 plus a
  one-shot dimmed static frame froze Rainbow/Spectrum, made every
  multi-colour effect identical, and showed only the first slice
  of a 60-LED gradient. Rainbow is now tiled per fan (12-LED
  period) so every fan shows the full spectrum.
- Distinct renderers: Rainbow, Spectrum Cycle, Color Cycle, Wave,
  Comet, Gradient, Custom Rainbow, Multi-colour, per-LED, chase/
  meteor variants, spectrum-breathing, wave-propagation,
  random-flicker, gentle-transition, red-pulse. Breathing/chase/
  flashing stay firmware at identity settings (speed 50,
  saturation 100, illumination 50) and stream on any deviation, so
  speed/saturation/illumination always reach the wire. Music stays
  firmware-only; its sliders honestly do not apply.
- Brightness/saturation/illumination are in EffectSettings, the
  protocol JSON and profiles. Identity: brightness 100,
  saturation 100, illumination 50 (piecewise: below deepens, above
  lifts, monotonic). Calibrated swatches match backend/frontend
  exactly; purple is real purple #a020f0. Gradients interpolate in
  HSV along the shortest hue path.
- Command queue: FIFO, dedupe, apply coalescing (latest wins),
  cancel by id/kind, 15 s expiry for non-important commands.
  Important commands (off/restore/detect/release/stream-stop/
  profile-apply) are never dropped. Simultaneous hardware writes
  are prevented by the queue plus the driver write mutex.

## Universal engine

- Independent adapters: ASUS (VERIFIED, exact 0B05:19AF only),
  MSI/Gigabyte/ASRock (DETECTED ONLY), Colorful (NOT VERIFIED).
  No fake control on unsupported hardware.
- ASUS PRIME X570-P, PRIME X570-P/CSM, PRIME X570-PRO and
  PRIME X570-PRO/CSM board profiles: identification, expected Aura
  Sync controller, 1x Addressable Gen 2 5V header, 2x Aura RGB 12V
  headers (published ASUS specifications), onboard zones
  NOT VERIFIED, protocol = USB HID preferred if the exact
  controller verifies, otherwise DETECTED ONLY / SAFE MODE.
  Status **COMPATIBLE** — physical test NOT VERIFIED, control
  disabled until verified on the real board.
- Automatic protocol engine: verified USB HID > verified SMBus >
  licensed SDK fallback > detection only. No blind SMBus writes.
- Safety manager: conflict detection, ownership, unknown hardware
  = READ-ONLY / SAFE MODE, vendor apps are never terminated,
  simultaneous writes prevented, rollback = restore of the
  previous confirmed lighting where verified.
- Roadmap P1–P10: `docs/UNIVERSAL-ROADMAP.md`.

## GPU

- Real read-only GPU detection on Windows (SetupAPI display
  class). The owner's EVGA GeForce GTX 960 shows in dynamic
  compatibility with its model.
- Status **DETECTED ONLY**: the GTX 960 is an older card, most
  models have no addressable RGB lighting, and no safe/official
  lighting protocol for the exact card is verified. No GPU command
  is sent and no RGB capability is claimed.

## Frontend

- Effect controls matrix: no colour swatches on Rainbow/Spectrum/
  Wave, no speed on Static/custom static gradient, Comet and
  Gradient added. Swatches show effective colour; payloads send
  raw colour + saturation/illumination (transform applied once).
- Animated sidebar preview above Sync Status (wave, spectrum ring,
  static solid, breathing pulse, comet, gradient flow), draft
  pre-Apply, truthful caption (Preview · effect · selected/
  synced/paused), CSS-only with fps cap, visibility pause and
  low-CPU respect. Header unselect restores the union of applied
  and snapshot channels.
- Custom titlebar (hidden + purple overlay, native buttons/snap
  preserved), bolder icon with 1024 master, React.memo + lazy
  secondary pages, dead dependencies pruned, backend stdout buffer
  capped at 1 MiB, electron-builder compression maximum.
- Sleep: streaming stops on suspend without spawning the backend;
  resume re-applies only if streaming had been stopped.

## Memory truth

- Measured on Dawood's PC (audit): total 227.7 MB, backend
  1.6 MB, Electron ~226 MB. Electron cannot plausibly reach
  100 MB; a WebView2 host is the only plausible route and is
  **NOT BUILT / NOT MEASURED** in this environment (no WebView2
  headers/loader available to MinGW here). No 100 MB claim is made.
- Windows RAM/CPU/startup/apply timing for v1.1.0: **NOT MEASURED**.

## NOT VERIFIED

- Streamed effects on real hardware (owner Apply test pending).
- PRIME X570 family physical test, exact controller VID/PID,
  onboard zone counts.
- GPU lighting control (DETECTED ONLY by design).
- MSI/Gigabyte/ASRock/Colorful control, RAM control, 12V writes.
- WebView2 host build and memory.
