# N/RGB v0.9.0 — First Test Build

Copyright (C) 2026 Dawood Musa

Owner: Musa01.

This is the first test build of N/RGB, a lightweight, offline Windows
app for motherboard and ARGB header lighting control. The app,
installer and shortcuts use the N logo.

## Important — read before installing

- This is a **test build**. Hardware lighting control is
  implemented and covered by unit and fake-controller simulation
  tests, but it has **not** been visually verified on real
  hardware yet, and no PC hardware test has been done for this
  build. Only the verified ASUS AURA motherboard controller may
  receive commands; applying a colour is an experiment until the
  visual test passes with the owner present.
- Please scan the installer with Windows Defender (or your antivirus)
  before installing.
- The installer is per-user (no administrator password), shows
  the license page before any choices, and uninstalling keeps
  your settings and profiles. A portable folder version of the
  same standalone build is also available; it needs no Qt or
  extra DLLs.
- RAM control is out of scope, and RAM is not shown in the device
  list. Only devices that are actually detected are shown. Keyboard
  is unsupported. Mouse is detected only; its lighting test is
  pending.
- Nothing turns on by itself after install: the desktop shortcut,
  "Start with Windows", and tray behaviour are all optional and
  **off by default**. Tick only what you want during setup or in
  Settings.

## License — GPL-3.0

N/RGB is licensed under the **GNU General Public License v3.0
(GPL-3.0)**. The full license text is in the `LICENSE` file included
with this release and shown during installation.

- If you use, copy or redistribute this software, you **must keep the
  copyright notice and credit Dawood Musa**. You may not present this
  work as your own.
- If you modify it and share your version, your version **must also be
  licensed under GPL-3.0**, with its source code available.
- This program comes with **ABSOLUTELY NO WARRANTY**, as stated in the
  GPL-3.0 license.
