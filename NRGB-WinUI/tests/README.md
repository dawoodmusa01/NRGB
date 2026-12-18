# N/RGB WinUI — tests

GPL-3.0 · © Dawood Musa

## What runs anywhere (including Linux)

```bash
python3 tests/run_tests.py
python3 tools/validate.py
```

`run_tests.py` covers, by group:

- **integration** — engine binary is a real x86-64 PE (not a stub),
  device-database integrity (495 records, unique ids, only ASUS
  `0B05:19AF` VERIFIED, RAM detected-only), the flat line-JSON
  protocol contract (commands, fields, success = confirmed
  `appliedChannels` only, serialised requests, timeout stops only
  our own child), and the safety gates (EXPERIMENTAL two-checkbox,
  PENDING CAPTURE / BLOCKED refused, RAM switch disabled, no other
  software's name, no TODO/dummy code, no version number (ZERO rule)).
- **ui-regression** — every XAML file well-formed, every
  `StaticResource` key defined, all 6 pages are real XAML with their
  required sections, every event handler named in XAML exists in its
  code-behind, `x:Name` unique per page, shell labels, exact Electron
  design tokens and swatches, defaults, splash 3.5 s + 500 ms fade,
  mocks present. This is the guard against the old "ajeeb format"
  regression (empty pages built from code, missing/extra controls).
- **clean-install** — csproj publish contract: unpackaged,
  self-contained Windows App SDK + .NET, every `Content` item exists
  and copies to publish, only the two declared Microsoft packages,
  release files (licences, fonts, icon, engine, database, docs)
  present, engine SHA-256 matches the audit doc.
- **startup-shutdown** — launch/splash/boot-then-restore order,
  window size/minimum, box icon, close disposes the engine, settings
  location/defaults/atomic write/corrupt-file fallback, startup
  registry entry verified by read-back, tray Open/Exit.

## What only runs on Windows (not done yet)

WinUI 3 cannot be compiled on Linux, so none of this has run yet:

1. `dotnet publish NRGB.WinUI.csproj -c Release -r win-x64 --self-contained true`
2. `tests/windows-clean-install-check.ps1` against the publish folder
   (contents, first start, engine child, settings, clean shutdown
   with no orphan engine, second start, startup entry).
3. Owner PC test: splash, design sharpness, tray/icon, detect,
   Apply on the real ASUS lights, OFF/ON, deselect-restore,
   EXPERIMENTAL confirmation, conflict Safe Mode, sleep/resume,
   uninstall.

Until those pass, do not claim the WinUI build works — only that the
contract checks above pass. See `docs/TEST-REPORT-2026-12-14.md`.
