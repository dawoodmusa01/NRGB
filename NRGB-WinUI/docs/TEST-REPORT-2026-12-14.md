# N/RGB WinUI — test report, 14 December 2026

GPL-3.0 · © Dawood Musa

## What was run (Linux, this machine)

| Suite | Command | Result |
|---|---|---|
| Integration + UI regression + clean-install/startup-shutdown contract checks | `python3 tests/run_tests.py` | **238 passed, 0 failed** |
| Static validation (XAML, version, names, protocol fields) | `python3 tools/validate.py` | **62 passed, 0 failures** |

Coverage added in this pass (`tests/run_tests.py`, see
`tests/README.md` for the full list):

- **Integration:** engine binary is a real x86-64 PE (2,102,272 bytes,
  not a stub); device database integrity (schema 2, 495 identification
  records, unique ids, only ASUS `0B05:19AF` VERIFIED, RAM
  detected-only, X570 profiles not controllable); flat line-JSON
  protocol contract for all 9 commands; success only from confirmed
  `appliedChannels`; serialised requests; timeout stops only our own
  engine child; safety gates (EXPERIMENTAL two-checkbox, PENDING
  CAPTURE / BLOCKED refused, RAM switch disabled, no other software's
  name, no TODO/dummy code, no version number (ZERO rule)).
- **UI regression:** all 14 XAML files well-formed; every
  `StaticResource` key defined; all 6 pages real XAML with required
  sections; every XAML event handler exists in its code-behind;
  `x:Name` unique per page; shell labels; exact Electron tokens,
  swatches and defaults; splash 3.5 s + 500 ms fade; mocks present.
- **Clean-install (contract):** unpackaged + self-contained publish
  settings, every `Content` item exists and copies to publish, only
  the two declared Microsoft packages, release files and licences
  present, engine SHA-256 matches
  `docs/DEPENDENCY-LICENSE-AUDIT.md`.
- **Startup/shutdown (contract):** launch → splash → boot → restore
  order, 1280×800 window with minimum, box icon, close disposes the
  engine (stdin close, 2 s wait, then stop child), settings in
  LocalAppData with atomic write and corrupt-file fallback, startup
  registry entry verified by read-back, tray Open/Exit.

One test expectation was corrected during the run: "Dashboard" is the
shell page title for Home, not text inside `HomePage.xaml`; the check
now asserts the shell mapping plus the Home sections themselves.

## What was NOT run (honest status)

- **No Windows compile.** WinUI 3 cannot be built on this Linux
  machine (no .NET/Windows App SDK). C# compile errors, XAML compiler
  errors and publish output are all still unverified.
- **No clean install, first run, startup/shutdown or tray test on a
  real PC.** `tests/windows-clean-install-check.ps1` is written for
  that (publish contents, first start, engine child, settings,
  clean shutdown with no orphan engine, second start, startup
  entry) but has not been executed.
- **No hardware test through the WinUI shell.** ASUS `0B05:19AF`
  verification was on the owner's PC through the Electron build with
  the same engine; Apply from WinUI still needs the owner's test.
  EXPERIMENTAL families still need owner-present tests per device
  (see `docs/HARDWARE-MATRIX.md`).
- Mocks in `docs/mocks/` are design renders, not screenshots of a
  running app.
- The app is unsigned; SmartScreen will warn on first run.

## Release package

`NRGB-WinUI-Release.zip` contains the full WinUI source tree
(app, styles, pages, services, own Neuro Engine + device database,
fonts + licences, icon, mocks, tests, docs) with
`RELEASE-MANIFEST.txt` listing every file with its SHA-256.
It is a source release, not a compiled installer: build on Windows
with `dotnet publish NRGB.WinUI.csproj -c Release -r win-x64
--self-contained true`, then run the clean-install check script
against the publish folder before claiming it works.
