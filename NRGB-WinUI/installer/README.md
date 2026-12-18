# N/RGB Working 2.2 — installer foundation

Status: **foundation only, NOT RUN on Windows, UNSIGNED.**
There is no signed installer today. Nothing in this folder
claims otherwise, and no script here downloads, elevates, or
executes unverified code.

## Shape

- Per-user install (no administrator rights):
  `%LOCALAPPDATA%\Programs\NRGB\`
- Program files only: `NRGB.exe`, `neuro-engine.exe`,
  `device-database.json`, Windows App SDK support files,
  fonts and icon, exactly as produced by
  `dotnet publish -c Release -r win-x64 --self-contained true`.
- User data is never part of the package and is never touched
  by install, update, rollback or uninstall:
  `%LOCALAPPDATA%\NRGB-WinUI\` (settings, last look, profiles,
  colour favourites, window state, logs).

## Scripts

- `build-package.ps1` — Windows-only. Verifies a publish
  folder contains the required files, refuses if any is
  missing, writes `NRGB-NATIVE-COMPLETE.zip` plus its SHA-256.
  It does not sign anything and prints that the package is
  unsigned.
- `install.ps1` — Windows-only. Verifies the package SHA-256
  against an expected digest supplied by the user/release
  before extracting anything; a mismatch or a missing digest
  is a hard refusal (nothing extracted, nothing executed).
  Extracts to a staging folder, keeps the previous program
  folder as `NRGB.previous` for rollback, then swaps. It
  never runs the installed executable.
- `uninstall.ps1` — Windows-only. Removes the program folder
  and the per-user Run entry only when it points at this
  install. User data in `%LOCALAPPDATA%\NRGB-WinUI\` is
  preserved and the script says so.

## Update / rollback contract

`Services/UpdateContract.cs` is the in-app authority: exact
unversioned package name, SHA-256 must match the expected
digest, unverified code is never executed, and an installed
update is not claimed working until startup validation
passes; failed validation rolls back to `NRGB.previous` with
settings untouched.

## Not done / blocked

- Code signing: **not done** (no certificate). SmartScreen
  warnings on Windows are expected until signing exists.
- Installer execution, clean-install, upgrade and uninstall
  on Windows: **NOT RUN / BLOCKED** until a Windows build
  exists and the owner runs them.
- No auto-update download: the app never downloads or
  executes an update by itself.
