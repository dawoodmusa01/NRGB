# N/RGB — Physical Hardware Acceptance Checklist

Status: **UNVERIFIED** — physical testing has not been performed. It will only
run on Dawood's PC, in front of Dawood, when he explicitly allows it.
No colour command has been sent during verification.

## Known hardware (from earlier read-only detection, 2026-12-12)

- Motherboard: ASUS TUF GAMING B850M-E WIFI
- RGB controller: AURA LED Controller, USB `0B05:19AF`, firmware `AULA3-AR32-0309`
- ARGB headers detected: 3 (fan/strip occupancy cannot be electrically detected)
- Fans: model not identifiable from PC (ARGB data is one-way); fans on motherboard
  ARGB headers, no separate USB hub/controller detected
- Mouse: Glorious Model O wired `258A:0036` — DETECTED ONLY, write test pending
- Keyboard: Bloody MS68 `1956:BA11` — UNSUPPORTED
- RAM: out of scope by owner's order — not shown, not touched, not tested
- Known pre-existing condition: fans half-lit, working diagnosis low LED count
  (reported 5 LEDs/header, unverified) saved in controller

## Tests — all PENDING

| # | Test | Expected result | Actual result | PASS/FAIL | Evidence | Limitations |
|---|------|-----------------|---------------|-----------|----------|-------------|
| 1 | Motherboard detection | ASUS TUF B850M-E WIFI + AURA `0B05:19AF` shown, 3 ARGB headers | PENDING | — | — | Owner present only; no test without explicit permission |
| 2 | Fan RGB control | Selected header fans change colour | PENDING | — | — | Owner present only; no test without explicit permission |
| 3 | ARGB header output | Each header independently controllable | PENDING | — | — | Owner present only; no test without explicit permission |
| 4 | Static colours | Solid colour, no flicker, full fan lit | PENDING | — | — | Owner present only; no test without explicit permission |
| 5 | Rainbow | Moving rainbow across full fan | PENDING | — | — | Owner present only; no test without explicit permission |
| 6 | Breathing | Smooth breathing in chosen colour | PENDING | — | — | Owner present only; no test without explicit permission |
| 7 | Brightness | Brightness scales visibly, 0–100% | PENDING | — | — | Owner present only; no test without explicit permission |
| 8 | Speed | Effect speed changes visibly | PENDING | — | — | Owner present only; no test without explicit permission |
| 9 | Profile switching | Saved profile applies fully | PENDING | — | — | Owner present only; no test without explicit permission |
| 10 | Previous lighting restoration | Deselect/restore returns prior/default lighting, never forced off | PENDING | — | — | Owner present only; no test without explicit permission |
| 11 | MSI/ASUS software conflict | Conflict detected, SAFE MODE, no vendor app terminated | PENDING | — | — | Owner present only; no test without explicit permission |
| 12 | Safe Mode during conflict | No RGB writes, Check Again honest, resume only after explicit select | PENDING | — | — | Owner present only; no test without explicit permission |
| 13 | LED count / full light | Per-header LED count set fully, half-lit fans become fully lit | PENDING | — | — | Owner present only; no test without explicit permission |
| 14 | Save to board | Lighting survives power-off/restart if save used | PENDING | — | — | Owner present only; no test without explicit permission |

## Remaining limitations until physical test

- Actual fan colour change unproven.
- Half-lit condition fix unproven.
- Per-header and per-LED real effect unproven.
- Firmware effect speed byte unverified on this controller.
- Mouse colour write untested; keyboard unsupported.

## Windows runtime / installer acceptance — all PENDING

| # | Test | Expected result | Actual result | PASS/FAIL | Evidence | Limitations |
|---|------|-----------------|---------------|-----------|----------|-------------|
| 15 | Defender scan of NRGB-Setup.exe | No threat found | PENDING | — | — | Before giving the installer to anyone |
| 16 | SmartScreen on first run | Unsigned-publisher warning understood; SHA256SUMS.txt verified | PENDING | — | — | No code signing yet |
| 17 | Install (per-user, no admin) | License page first; desktop/startup ticks OFF by default; installs to %LOCALAPPDATA%\Programs\NRGB | PENDING | — | — | Owner present only |
| 18 | First launch + detection | Only detected devices shown; RAM never shown; exact header count | PENDING | — | — | Owner present only |
| 19 | Window scaling / DPI | Drag-resize auto-scales, ratio locked, no overlap; small and large sizes usable | PENDING | — | — | Renders are design previews, not proof |
| 20 | Keyboard shortcuts | Ctrl+1/2/3 pages, F5 Check Again (read-only), Ctrl+Q close, Esc pickers | PENDING | — | — | Added Phase 4, runtime UNVERIFIED |
| 21 | Tray / startup toggles | Off by default; enabling/disabling matches HKCU Run entry; tray state colour honest | PENDING | — | — | Owner present only |
| 22 | Portable package | Runs from folder, no Qt/DLL errors, settings beside EXE | PENDING | — | — | Writable folder required |
| 23 | Uninstall | App files/docs/shortcuts/startup entry removed; settings/profiles/logs kept | PENDING | — | — | NSIS doc-delete defect fixed Phase 4, runtime UNVERIFIED |
| 24 | NRGB-core.exe console check | Runs, reports honestly, sends no colour | PENDING | — | — | Owner present only |
| 25 | Idle resources | Idle CPU ~0%, memory within target, no continuous scanning | PENDING | — | — | Targets only until measured on Windows |

## Phase 4 note (2026-12-12)

v0.10.0 was audited, fixed, rebuilt and simulation-tested off-PC.
Every row above remains PENDING: no PC test was done and no colour
command was sent in Phase 4. A row becomes PASS only with dated
evidence from the real PC with the owner present.
