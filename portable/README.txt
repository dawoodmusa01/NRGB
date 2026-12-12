N/RGB - Portable Version
========================
Version 0.14.0 - 2026-12-13 - Owner: Musa01

Portable means running from a folder, without installing. No
administrator rights and no Start menu entry. The app uses the
N logo. This package is the standalone Win32 build: it needs no
Qt and no extra DLLs. (An optional Qt build exists separately;
it is not this package and does need its Qt DLLs beside it.)

Currently works with ASUS motherboards only. Support for other motherboards is coming soon.

Honest status first: this is a test build. Hardware colour
control is implemented and covered by unit and fake-controller
simulation tests, but changing colours on real hardware has not
been visually verified yet, and no PC hardware test has been
done for this build. Only the verified ASUS AURA motherboard
controller may receive commands; everything else is detection
only, unsupported, or identification only. Details are in
docs\KNOWN-LIMITATIONS.md - please read it before applying
colours to real hardware.

What the package contains
-------------------------
  NRGB.exe                    <- the app itself (N logo)
  NRGB-core.exe               <- console core check (optional)
  data\device-database.json   <- 4 verified records + identification
                                 records (identification is not support)
  data\research-catalog.json  <- research catalog, all UNKNOWN HARDWARE
  docs\USER-MANUAL.md
  docs\KNOWN-LIMITATIONS.md
  docs\BACKENDS-AND-SDK.md
  docs\HARDWARE-MATRIX.md
  docs\BENCHMARK-REPORT.md
  docs\RELEASE-NOTES-v0.14.0.md
  LICENSE, VERSION, CHANGELOG.md
  README.txt                  <- this file

How it is assembled: build_windows_release.bat stages this exact
layout into dist\portable\NRGB\; zip that folder to share it.

How to run it
-------------
1. Extract the zip into any folder you can write to
   (for example Desktop\NRGB). Settings are saved beside the EXE
   as nrgb-settings.json, so do not put it in Program Files.
2. Double-click NRGB.exe. That is all.
3. To remove it, close the app and delete the folder - no
   uninstall is needed, because nothing was installed. Deleting
   the folder also deletes your settings and profiles in it.

Please note
-----------
- Keep the data\ folder beside NRGB.exe. The app has a built-in
  fallback for the verified devices, but the full identification
  database is read from data\device-database.json.
- Only devices that are actually detected are shown. RAM is out
  of scope: it is not shown in the device list, is not
  controlled, and no RAM test is run.
- The keyboard is unsupported and receives no commands. The
  mouse is detected only; its lighting write test is pending.
- The portable version does not close, disable or uninstall any
  vendor app (MSI Center, Armoury Crate, ...) and does not
  install any driver or service.
- Startup and tray behaviour are optional and off by default.
  Nothing is written to the registry unless you tick
  "Start with Windows" in Settings yourself; unticking removes
  that entry again. If you move the folder afterwards, untick
  and re-tick it so the entry points at the new location.
- License: GPL-3.0. Keep the copyright notice and credit, and
  share modified versions under the same license with source.
  See the LICENSE file.
