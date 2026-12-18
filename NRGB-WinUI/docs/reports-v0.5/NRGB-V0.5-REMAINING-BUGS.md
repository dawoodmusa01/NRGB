# NRGB Working v0.5 — Full Report (2026-12-16)

Version: 0.5 (auto-bumped from 0.4 by Dawood's rule; the pasted
remediation command said 0.3, Dawood's latest instruction wins).
Light Apply was NOT done by the agent. The owner himself turned
Lighting On and applied red to 3 channels on his PC.

## 1. Benefits / Gains
- PASS: Python tests 912 passed, 0 failed. Validator 0 failures.
- PASS: Rust `cargo test --workspace` exit 0 (39 tests passed),
  `cargo build --release -p nrg-ffi` exit 0, nrg_ffi.dll built.
- PASS: Windows `dotnet publish -c Release -r win-x64
  --self-contained true` exit 0. NRGB.exe FileVersion 0.5.0.0.
  Beside it: nrg_ffi.dll, neuro-engine.exe, device-database.json,
  resources.pri — all present.
- PASS: Rust SafeRgbOperationGateway authorizes the real Apply
  path (full-evidence FFI v2, C# SafetyGate, fail-closed).
- PASS: ASUS capability docs reconciled: exact ASUS TUF GAMING
  B850M-E WIFI owner-tested scope VERIFIED only; third header,
  streamed effects and other boards NOT VERIFIED.
- PASS: Dynamic detection on owner's PC: motherboard full name,
  RAM G.SKILL pair one line DETECTED ONLY, Bloody MS68 +
  Glorious Model O detected PENDING CAPTURE zero-write, only
  working ARGB headers shown, State unknown removed.
- PASS: Keyboard menu real-click verified on owner's PC
  (maximized): header click expands, rows show, page scrolls
  the panel into view. Header content no longer swallows the
  click and a settle fallback prevents a stuck height-0 panel.
- PASS: Keyboard inside sync toggle is dark/faded (opacity
  0.35) while detected-only, so it does not look enabled.
- PASS: Photo wali line: card left accent lines inset with
  rounded ends, no square line breaking at card corners.
- PASS: Lighting button: no icon/progress-ring swap flicker,
  same-state notifies no longer snap the colour transition,
  Turning On fades slowly to green (700ms) in one motion.
  Owner verified Lighting On green on his PC.
- PASS: Static colour white circle moves on click, not after
  Apply (Home + Lighting Studio).
- PASS: RAM/CPU reductions: preview gradient stops static
  (was allocating per pixel per frame), column colour cache,
  previews 20fps, bitmap width capped 760, Static preview
  renders once per change, previews pause when window hidden,
  GC conserve-memory enabled in runtimeconfig.

## 2. Losses / Risks
- NOT VERIFIED: RAM is still high on owner's PC. Measured
  v0.5 after 30s: Working Set 183.8MB, Private 132.5MB
  (v0.4 measured 184.6MB / 134.1MB). The reductions stop the
  growth/churn but the WinUI self-contained baseline remains.
  Do not claim 100MB.
- BLOCKED: MSI/GIGABYTE/ASRock/Corsair direct control, RAM
  RGB, GPU lighting, Bloody MS68 / Glorious Model O writes.
  Mouse driver enable was refused: capture first, no guessed
  packets, zero-write until owner-supervised capture.
- NOT RUN: cargo fmt / clippy (components not installed).
- NOT VERIFIED: seven-page screenshot set for v0.5 (Home
  verified real; other pages unchanged this update).
- RISK: transport is the bundled Neuro Engine exe; no Rust
  HID transport claim, no guessed packets added.

## 3. What Changed / Planned Changes
- Changed: Pages/HomePage.xaml(.cs), MainWindow.xaml.cs,
  Controls/LedStripControl.xaml.cs,
  Controls/SidebarPreviewControl.cs, NRGB.WinUI.csproj,
  Services/SafetyGate.cs, Services/RustCoreBridge.cs,
  rust/crates/nrg-ffi, tools/validate.py, tools/bump_version.py,
  tests/run_tests.py, version files (0.3 -> 0.4 -> 0.5).
- PC: Desktop\NRGB\Working-v0.5 (app), Source\NRGB-WORKING-v0.5-src,
  shortcut points at v0.5, old builds/sources cleaned,
  D-drive backup kept.
- Next: owner tests keyboard menu + lighting animation;
  RAM baseline work (trim/AOT evaluation) only with real
  measurement; keyboard/mouse capture session with owner.
