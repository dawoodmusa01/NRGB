# N/RGB v0.11.0 — ASUS Universal ARGB Support

Last updated: 2026-12-12 · Version 0.11.0 · Owner: Musa01

Copyright © 2026 Dawood Musa. All rights reserved.

## What is new

- **ASUS detection layer** (`cpp/include/urgb/asus_backend.hpp`):
  motherboard model parsing across ROG, ROG Strix, TUF Gaming,
  Prime, ProArt and WS/Pro WS series, Intel and AMD platform
  identification from the chipset token, and controller-family
  classification by exact USB VID/PID.
- **ASUS compatibility database** (`data/asus-motherboards.json`,
  37 family entries) and matrix
  (`docs/ASUS-COMPATIBILITY-MATRIX.md`): 1 VERIFIED family
  (TUF GAMING B850M-E WIFI, AURA `0B05:19AF`, probe-verified,
  visual colour test still pending), 21 COMPATIBLE, 4 DETECTED
  ONLY, 11 UNSUPPORTED. This is **not** a claim of 100% ASUS
  support; a model being listed never enables commands.
- **Command gate unchanged and strict:** only the exact verified
  `0B05:19AF` controller may receive commands. Every other ASUS
  controller is DETECTED ONLY or UNSUPPORTED and receives none.
  Unknown controllers are never written to; no undocumented
  register writes exist.
- **5V ARGB and 12V RGB are separate capabilities** in code and
  data; a command whose voltage/header type is unconfirmed or
  mismatched is refused before anything is sent.
- **Effects only where supported:** the verified controller's
  effect list is exposed; all other ASUS controllers expose none.
- **Conflict re-check on every apply:** if Armoury Crate/Aura or
  another vendor RGB app starts after the last scan, N/RGB pauses
  control instead of fighting over the controller, sends nothing,
  and waits for Check again plus an explicit user tick. Vendor
  software is never terminated.
- **Aura SDK verdict** (`docs/ASUS-SDK-LICENSING.md`): the official
  SDK is a COM/Lighting Service stack tied to Armoury Crate, and
  no redistribution licence could be verified, so no SDK DLL is
  bundled and there is no SDK runtime dependency. The verified
  HID protocol is the control path.
- Security/performance audit for the ASUS path:
  `docs/ASUS-SECURITY-PERFORMANCE.md`.

## Honest status

- Physical RGB verification is still **PENDING**: no colour
  command was sent for this release and no PC test was done.
  Colour output on the verified controller remains unproven
  until the supervised visual test.
- Windows runtime, Defender scan and installer execution on a
  real Windows PC remain to be confirmed by the owner; the EXE
  is an unsigned MinGW cross-build, so SmartScreen may warn.
- RAM remains out of scope: never shown, probed or controlled.
