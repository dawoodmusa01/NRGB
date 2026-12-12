# N/RGB v0.10.0 — Test Build (Phase 4 release pass)

Copyright (C) 2026 Dawood Musa

Owner: Musa01.

N/RGB is a lightweight, offline Windows app for motherboard and ARGB
header lighting control. The app, installer and shortcuts use the N
logo. This release collects the Phase 1 verification, Phase 2
low-resource optimization and Phase 3 universal-backend work, plus a
Phase 4 autonomous audit/fix/release pass.

## Important — read before installing

- This is a **test build**. Hardware lighting control is implemented
  and covered by unit and fake-controller simulation tests, but it
  has **not** been visually verified on real hardware yet, and no PC
  hardware test has been done for this build. Only the verified ASUS
  AURA motherboard controller (`0B05:19AF`, PARTIALLY SUPPORTED) may
  receive commands; applying a colour is an experiment until the
  visual test passes with the owner present.
- 43 backends exist behind one registry (0 SUPPORTED, 1 PARTIALLY
  SUPPORTED, 34 DETECTED ONLY, 4 UNSUPPORTED including RAM out of
  scope, 2 COMPATIBLE identification-only, 2 UNKNOWN research slots
  for Colorful/Biostar). Identification is not support: no other
  brand receives commands. No vendor SDK DLL is bundled.
- Please scan the installer with Windows Defender (or your
  antivirus) before installing. The installer is not code-signed, so
  Windows SmartScreen may warn about an unknown publisher; that is
  expected for this test build. Verify the SHA-256 in
  `SHA256SUMS.txt` matches the file you downloaded.
- The installer is per-user (no administrator password), shows the
  license page before any choices, and uninstalling keeps your
  settings and profiles. A portable folder version of the same
  standalone build is also available; it needs no Qt or extra DLLs.
- RAM control is out of scope, and RAM is not shown in the device
  list. Only devices that are actually detected are shown. Keyboard
  is unsupported. Mouse is detected only; its lighting test is
  pending.
- Nothing turns on by itself after install: the desktop shortcut,
  "Start with Windows", and tray behaviour are all optional and
  **off by default**. Tick only what you want during setup or in
  Settings.

## What changed in v0.10.0

- Universal modular backend registry for every brand family, with
  honest status labels and a single command gate (Phase 3).
- 5V ARGB (3-pin, addressable) and 12V RGB (4-pin, analog) are
  separate types, voltage-labelled in the UI; mismatches and unknown
  voltage are refused.
- Low-resource optimization: one HID enumeration per check pass,
  duplicate-apply suppression, adaptive device-change coalescing,
  async bounded logging, smaller standalone EXEs (Phase 2).
- Security hardening: restricted DLL search, plugin/DLL/update
  policy gates, path-traversal and input validation, in-tree
  SHA-256, widened vendor-conflict catalogue. Safe-mode rules are
  unchanged: unknown ownership = no write, no auto-resume, vendor
  apps are never terminated, motherboard fault = halt, no retry.
- Keyboard shortcuts in the Win32 UI: Ctrl+1/2/3 switch page, F5
  runs Check Again (read-only detection), Ctrl+Q closes through the
  normal close path (tray/background rules still apply), Esc closes
  open pickers.
- Release audit tool (`tools/audit_release.py`) verifying version
  consistency, installer rules, data integrity and documentation
  links; NSIS uninstall now removes every shipped doc; legacy
  research scripts in `src/` are labelled and the colour-sending
  one refuses to run without an explicit owner-present flag.
- Tests: unit + fake-controller simulation suites in Debug and
  Release (see `CHANGELOG.md` for the exact counts of this build).
  Simulation proves software behaviour only, never hardware
  compatibility.

## Known blockers / still pending

Physical hardware acceptance (colour, effects, LED count, restore,
conflict behaviour on the real PC), Windows runtime behaviour of
this exact build, code signing/SmartScreen reputation, the optional
Qt UI compile, Inno Setup binary build, vendor SDK redistribution
licences, and Colorful/Biostar controller identification. Full list:
`docs/KNOWN-LIMITATIONS.md` and
`verification/HARDWARE-ACCEPTANCE-CHECKLIST.md` in the source
project.

## License — GPL-3.0

N/RGB is licensed under the **GNU General Public License v3.0
(GPL-3.0)**. The full license text is in the `LICENSE` file included
with this release and shown during installation.

- If you use, copy or redistribute this software, you **must keep the
  copyright notice and credit Dawood Musa**. You may not present this
  work as your own.
- If you modify it and share your version, your version **must also
  be licensed under GPL-3.0**, with its source code available.
- This program comes with **ABSOLUTELY NO WARRANTY**, as stated in
  the GPL-3.0 license.
