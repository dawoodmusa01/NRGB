# N/RGB Installer — How to Build

Owner: Musa01. Current version: 1.0.0 (see the root `VERSION` file,
the single source of truth for the version).

There are two installer scripts. They package **the same files the
same way**; build and ship only one of them.

- `NRGB.nsi` — NSIS (Modern UI 2). Output: `dist\NRGB-Setup.exe`.
  Reads its version directly from the root `VERSION` file.
- `NRGB.iss` — Inno Setup 6. Output: `dist\NRGB-Setup-Inno.exe`.
  Its `MyAppVersion` define is a literal copy — keep it in sync
  with the root `VERSION` file when the version changes. Never
  change its `AppId`.

Both are English only, show the GPL-3.0 license page before any
optional choices, install per-user, and offer an optional desktop
shortcut and optional "Start with Windows" — both **off by
default**.

## Step 1: stage the standalone build

Both installers package the standalone Win32 build from
`dist\windows\` (`NRGB.exe` + `NRGB-core.exe`, no Qt, no
third-party DLLs). Stage it first, from the project root:

```bat
build_windows_release.bat
```

That configures, builds, runs the full CTest suite and stages
`dist\windows\` plus the portable package in `dist\portable\NRGB\`.
The optional Qt UI (`build_windows_release.bat Release qt`) is
staged separately in `dist\windows-qt\` and is **not** what these
installers package. A Linux MinGW cross-build can also produce the
two EXEs; copy them into `dist\windows\` with `data\`, `docs\`,
`LICENSE`, `VERSION` and `CHANGELOG.md` before compiling an
installer (see `BUILD-WINDOWS.txt`).

Files the installers reference — all must exist or compilation
fails, which is intentional:

- `dist\windows\NRGB.exe`, `dist\windows\NRGB-core.exe`
- `data\device-database.json`, `data\research-catalog.json`
- `docs\USER-MANUAL.md`, `docs\KNOWN-LIMITATIONS.md`,
  `docs\RELEASE-NOTES-v1.0.0.md` (version in the name; a version
  bump without matching release notes fails the build on purpose)
- `LICENSE`, `VERSION`, `CHANGELOG.md`
- `assets\nrgb.ico`, `assets\wizard.bmp`, `assets\header.bmp`

## Step 2: compile one installer

NSIS (free, nsis.sourceforge.io) or Inno Setup 6 (free,
jrsoftware.org) is needed only to *build* the installer; users do
not need either to run N/RGB.

```bat
cd installer
makensis NRGB.nsi
```

or

```bat
cd installer
"C:\Program Files (x86)\Inno Setup 6\ISCC.exe" NRGB.iss
```

## Step 3: scan before sharing

A **Windows Defender scan is mandatory** — the installer is not
given to anyone until the scan passes. Also state the honest
status when sharing: v1.0.0 is the final packaged build; physical colour remains UNVERIFIED until the owner Apply test, hardware colour
control is implemented and software/simulation-tested but not yet
visually verified on real hardware, and no PC hardware test has
been done for this build (see `docs/KNOWN-LIMITATIONS.md`).

## What the installer does / does not do

- Installs per-user to `%LOCALAPPDATA%\Programs\NRGB`. No
  administrator rights are requested. (The app saves
  `nrgb-settings.json` beside the EXE, so the folder must be
  writable by the normal user; that is why this is not a
  Program Files install.)
- License page first, then the optional extras, then the folder.
- Start menu shortcuts under **N-RGB** (app + uninstaller) and an
  entry in Settings → Apps.
- Desktop shortcut and "Start with Windows" are **optional and
  off by default**. If startup is ticked, an HKCU Run entry named
  `N/RGB` is created with a quoted path and `--minimized` — the
  same entry the app's own Settings toggle manages. Uninstalling
  removes it.
- It does **not** close, disable or uninstall any vendor app
  (MSI Center, Armoury Crate, iCUE, Synapse, ...). Close N/RGB
  yourself before upgrading if it is running.
- It does **not** install any driver, RAM/SMBus backend, PawnIO or
  admin service. RAM is out of scope and is never shown or
  controlled.
- Uninstalling removes the installed files, shortcuts and the
  startup entry. It does **not** delete user data beside the EXE
  (`nrgb-settings.json` and its backup, profiles, logs); the
  install folder is left in place if such files remain. Delete
  the folder by hand for a completely clean removal.

## Version sync checklist

When the version changes:

1. Update the root `VERSION` file (CMake and `NRGB.nsi` follow it
   automatically).
2. Update `MyAppVersion` in `NRGB.iss` to match.
3. Add `docs/RELEASE-NOTES-v<version>.md`.
4. Update the literal version copies in the app (`cpp/app/nrgb.rc`
   and the About text) — outside this folder, but part of the bump.
5. Re-run `build_windows_release.bat` so `dist\windows\` carries
   the new build, then compile the installer and scan it.
