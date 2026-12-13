# N/RGB v1.00 — First Public Release

By Musa01. Licensed under GPL-3.0 (Copyright (C) 2026 Dawood Musa).

N/RGB is a universal RGB/ARGB control platform for Windows: an Electron
desktop app with its own C++ Neuro Engine backend, dark-purple UI,
lighting studio, sync center, profiles, conflict detection and safety
manager. No account, no telemetry.

## Hardware status (honest)

- ASUS TUF GAMING B850M-E WIFI (Aura 0B05:19AF) — VERIFIED, tested on
  real hardware: all used ARGB headers, colours, effects and speeds.
- ASUS PRIME X570-P / -P/CSM / -PRO / -PRO/CSM — COMPATIBLE profiles
  from ASUS specs; control disabled until tested on a real board.
- Razer Chroma keyboard / mouse / headset / mousepad — COMPATIBLE via
  the official Razer Chroma SDK (Synapse + Chroma Connect required).
- Corsair Vengeance RGB Pro RAM — COMPATIBLE via official iCUE SDK;
  apply stays refused until headers/licence and a physical test pass.
- HP OMEN keyboard — DETECTED ONLY (no public HP RGB SDK).
- Other RAM brands — DETECTED ONLY or UNSUPPORTED; no unsafe SMBus writes.

Detection is never presented as proof of RGB control.

## Test results

- Backend ctest 20/20; SDK driver 82 checks, 0 failures.
- ASan/UBSan clean (sdk 82, stage456 155, universal 123 checks).
- Frontend npm 39/39, typecheck and Next build pass.
- Windows backend mingw build pass.
- Live refusal tests pass: missing device / unsupported effect /
  wrong category are refused cleanly, nothing is sent.

## Known limitations

- Installer is unsigned; Windows SmartScreen may warn
  (More info -> Run anyway). SignPath Foundation application submitted.
- Physical tests still pending: Razer device, Corsair RAM, X570 board,
  third ARGB header, HP OMEN LampArray path.
