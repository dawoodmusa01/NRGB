N/RGB — Portable Version
=========================
Version 0.9.0 · 2026-12-12 · Owner: Musa01

Portable means running from a folder, without installing. No
administrator rights, no Start menu entry, and nothing is written
to the registry. The app uses the N logo.

Honest status first: the portable package still has to be assembled
and checked from a verified Windows build. This file describes how
it is put together and used. This is a test build: hardware
lighting control has not been verified on real hardware yet, and
sending colours to hardware is still disabled.

What the package contains
-------------------------
  NRGB.exe                  <- the app itself (N logo)
  Qt6*.dll, platforms\      <- windeployqt output (required with the app)
  data\device-database.json <- verified devices (only 4 records)
  data\research-catalog.json
  docs\USER-MANUAL.md
  docs\KNOWN-LIMITATIONS.md
  VERSION, CHANGELOG.md
  README.txt                <- this file

How to run it
-------------
1. Extract the zip into any folder (for example Desktop\NRGB).
2. Double-click NRGB.exe. That is all.
3. To remove it, close the app and delete the folder — no
   uninstall is needed, because nothing was installed.

Please note
-----------
- Do not copy NRGB.exe out of the folder on its own; the Qt DLLs
  and the data\ folder must stay with it, otherwise the app will
  not open or devices will not be detected.
- Only devices that are actually detected are shown. RAM is out of
  scope and is not shown in the device list at all.
- Portable or installed, the limitations are the same: RAM is out
  of scope (no test unless Musa01 asks), the keyboard is
  unsupported, the mouse write test is pending, and the real
  hardware colour test is still to be done. Details are in
  docs\KNOWN-LIMITATIONS.md.
- The portable version also does not close any vendor app and does
  not install any driver or service.
- Startup and tray behaviour are optional and off by default. If
  you want "Start with Windows" or a desktop shortcut, use the
  installed version (both are optional options in the installer,
  off by default); the portable version does not set up autostart.
