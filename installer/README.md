# N/RGB Installer — How to Build

Owner: Musa01.

There are two installer scripts:

- `NRGB.nsi` — NSIS (Modern UI 2), the current v0.9.0 installer.
  N logo, license page, optional desktop shortcut and optional
  startup (both default OFF), clean progress, and a finish page
  with a "Launch N/RGB" tick.
- `NRGB.iss` — the earlier Inno Setup script (Stage 12 packaging,
  version 0.4.0). Keep it in sync if it is used again; do not ship
  it as the v0.9.0 installer without updating it first.

## What is needed on the build PC

1. **NSIS** (free, nsis.sourceforge.io) for `NRGB.nsi`, or
   **Inno Setup 6** (free, jrsoftware.org) for `NRGB.iss`. These are
   needed only to *build* the installer; users do not need them to
   run N/RGB.
2. The Windows Release build output. For NSIS that is
   `dist\windows\NRGB.exe` and `dist\windows\NRGB-core.exe`, plus
   `data\device-database.json`, `data\research-catalog.json`,
   `docs\USER-MANUAL.md`, `docs\KNOWN-LIMITATIONS.md`,
   `docs\RELEASE-NOTES-v0.9.0.md`, `LICENSE`, and the N-logo assets
   in `assets\` (`nrgb.ico`, `wizard.bmp`, `header.bmp`). For Inno
   Setup it is the Qt 6 + MSVC Release build with the `windeployqt`
   output (`build\deploy\NRGB.exe` + Qt DLLs) — see
   `docs/DEVELOPER.md`.

## Build (NSIS, current)

```bat
cd installer
makensis NRGB.nsi
```

The script writes `NRGB-Setup.exe` to the output path set by
`OutFile` in `NRGB.nsi`. Afterwards a **Defender scan is mandatory**
— the installer is not given to anyone until the scan passes.

## Build (Inno Setup, earlier script)

```bat
cd installer
"C:\Program Files (x86)\Inno Setup 6\ISCC.exe" NRGB.iss
```

Output: `dist\NRGB-Setup.exe`, followed by the same mandatory
Defender scan.

## What the installer does / does not do

- NSIS build: installs to `%ProgramFiles%\NRGB` and requests
  administrator rights. Inno Setup script: per-user install to
  `%LOCALAPPDATA%\Programs\NRGB`, no administrator password.
- Start menu shortcut (with the N logo) + uninstaller (entry in
  Settings → Apps).
- Desktop shortcut and "Start with Windows" are both **optional
  options, off by default**. If autostart is ticked, an HKCU Run
  entry is created; uninstalling removes it again.
- It does **not** close, disable or uninstall any vendor app
  (MSI Center, Armoury Crate, iCUE, Synapse, ...).
- It does **not** install any driver, RAM/SMBus backend, PawnIO or
  admin service — per Musa01's restriction. RAM is out of scope.
- Uninstalling removes the app files, shortcuts and autostart
  entry; it does not silently delete the user's profiles/config.

When the version changes, keep the installer version, the root
`VERSION` file and `CMakeLists.txt` in sync (currently 0.9.0).
Never change the Inno Setup `AppId`.
