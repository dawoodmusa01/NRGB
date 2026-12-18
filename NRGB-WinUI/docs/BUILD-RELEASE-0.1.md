# N/RGB Native 0.1 — Build & release

15 December 2026. Native version **0.1** (assembly/file
0.1.0.0); final version decided when perfectly ready.
Package name unversioned: `NRGB-NATIVE-COMPLETE.zip`.

## Build (Windows only)

Requires Visual Studio 2022 with the Windows App SDK
workload, or the .NET 8 SDK on Windows. WinUI 3 cannot be
built on the Linux machine used for this work; the first
Windows build is BLOCKED until run on Windows.

```powershell
dotnet publish NRGB.WinUI.csproj -c Release -r win-x64 --self-contained true
```

Publish shape: unpackaged, self-contained folder containing
`NRGB.exe`, `neuro-engine.exe`, `device-database.json`,
Windows App SDK support files, bundled fonts + licences and
the box icon. Keep the engine and database beside the exe.

Release configuration audit (`NRGB.WinUI.csproj`):
optimise + deterministic on; trimming, single-file and
ReadyToRun deliberately off (folder publish is the supported
shape; engine/database must be real files; unverified trim
could break XAML/reflection); portable symbols embedded
sources for diagnostics. No signing is configured — builds
are **unsigned** until a certificate exists and is used.
Warnings are not errors (an unverified warning set must not
be the thing that breaks the first Windows build).

## Package / install / update / uninstall

Foundation in `installer/` (see `installer/README.md`):
`build-package.ps1` verifies required files then zips +
SHA-256; `install.ps1` verifies the expected digest before
extracting, per-user, previous version kept for rollback,
never executes the app; `uninstall.ps1` removes program
files and only this install's startup entry, preserving
user data. All three are **NOT RUN** on Windows and the
package is **unsigned**; SmartScreen warnings are expected.

In-app update contract (`Services/UpdateContract.cs`):
exact package name, SHA-256 must match, unverified code is
never executed, no auto-download, startup validation before
any "installed/working" claim, rollback preserves settings/
profiles/logs (per-user folder is never in the package).

## Logging & diagnostics

Structured, bounded (500-entry ring, 512 KiB file, 3
generations), redacted, local-only, explicit export.
Build identifier is Native 0.1 + executable build date; no
commit is invented.

## Release gates

Acceptance gates 1–12 and their honest statuses live in
`docs/ULTIMATE-P1-P5-RELEASE-2026-12-15.md`. Nothing ships
as "working" before the Windows compile, clean install and
owner-PC hardware test actually run.
