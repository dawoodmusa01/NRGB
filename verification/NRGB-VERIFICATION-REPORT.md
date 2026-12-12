# N/RGB Phase 1 Independent Verification (P1–P10) — 2026-12-12

Rules honoured: no PC test, no colour command, RAM out of scope,
vendor apps never terminated, motherboard safety auto-stop/no-retry
in code+tests, English app, N logo, dynamic headers, only detected
devices, installer licence first with optional ticks default off.
Statuses only: VERIFIED / FAILED / UNVERIFIED / BLOCKED.
Phase 2 optimization NOT done.

## P1 Source audit — VERIFIED (with GitHub FAILED, see below)
- Backup exists: `~/workspace/argb-app-backups/nrgb-pre-master-repair-2026-12-12.tar.gz`.
- Vs backup (excl. dist/ + verification/): backup 101 files, current
  103, **50 modified, 2 added** (`cpp/tests/benchmark_core.cpp` from
  master repair, `cpp/app/nrgb-core.rc` from verification fixes),
  **0 deleted**. Master-repair "50 files" claim VERIFIED in scope
  (49 modified + 1 added at that point; verification fixes touched
  more of the same files).
- Tests not weakened/deleted: static `CHECK(` 594 → 695; no
  GTEST_SKIP / DISABLED_ / `#if 0` in tests. TODO/FIXME/XXX in code: 0.
- Local git: absent (not a git repo) — BLOCKED locally.
- GitHub https://github.com/dawoodmusa01/NRGB HEAD
  `5054f9f818a53bfda6710faf60412fafbe4d50b0` (2026-12-12T16:25:11Z,
  "Master repair … 692 checks") VERIFIED via connector.
  **FAILED:** `assets/` missing on GitHub (nrgb.ico/wizard.bmp/
  header.bmp needed by .rc + installers; fresh clone cannot build
  Win32 EXE/installer), and verification-defect fixes are not yet
  pushed. Binary assets cannot be pushed via the connector snapshot
  (UTF-8 only) — BLOCKED here, needs owner/parent push.

## P2 Tests — VERIFIED
- Fresh Linux builds, 0 warnings. Debug ctest **10/10**, Release
  ctest **10/10**, no skipped/not-run tests.
- Checks: 545 PASS lines (28+40+44+74+155+116+59+29 simulation)
  + tray 34 + hardening 133 = **712 checks, 0 failures** both configs.
  (Master claim 611 → 692 VERIFIED; +20 hardening checks from
  verification fixes = 712 now.)
- Database integrity VERIFIED: devices 4 (1 PARTIALLY SUPPORTED
  Aura 0B05:19AF, 2 DETECTED ONLY, 1 UNSUPPORTED, 0 FULLY),
  identification 494 unique ids (484 DETECTED ONLY, 10 UNSUPPORTED),
  research 387/387 UNKNOWN HARDWARE, entryCount matches.
- Logs: `verification/logs/debug-build.log`, `debug-ctest.log`,
  `debug-ctest-discovery.log`, `release-build.log`,
  `release-ctest.log`, `release-ctest-discovery.log`,
  `mingw-cross-build.log`, `nsis-build.log`, `benchmark-core.log`.
- Qt6 not present: optional Qt UI (`ui_main.cpp`) compile UNVERIFIED;
  shipped Win32 app does not need Qt.

## P3 Windows EXE — VERIFIED static / BLOCKED runtime
- `NRGB.exe` 3,750,495 B: PE32+ GUI x86-64, version 0.9.0,
  CompanyName Musa01, imports only Windows system DLLs (ADVAPI32,
  GDI32, HID, KERNEL32, msvcrt, SETUPAPI, SHELL32, USER32).
- `NRGB-core.exe` 3,185,101 B: PE32+ console x86-64, version resource
  now present (0.9.0, Musa01 — defect fixed), imports KERNEL32+msvcrt.
- `NRGB-Setup.exe` 1,362,770 B (~1.3 MB claim VERIFIED): NSIS stub
  PE32 i386 (normal NSIS; payload is the x64 app), asInvoker,
  version 0.9.0 Musa01, system DLLs only.
- All binaries unsigned (no Authenticode) — SmartScreen warning
  possible, runtime UNVERIFIED.
- Launch/render/device/settings/shutdown: **BLOCKED/UNVERIFIED** —
  no Windows, no Wine on this machine. Not faked.

## P4 Safe Mode — VERIFIED (simulation/code), live UNVERIFIED
- MSI Center / Mystic Light / Armoury Crate / Aura in catalogue;
  merely running is not a conflict. Vendor-owned / exclusive-access /
  unknown ownership → SAFE MODE, queued writes cancelled, no restore
  write, `mayWrite` false. No TerminateProcess/taskkill anywhere.
- Shipped Win32 wiring defect FOUND AND FIXED: real process
  enumeration (Toolhelp32, names only) → truthful
  OwnershipProbeFacts → evidenceFromFacts/assessOwnershipWithFacts/
  ConflictManager; Check Again + Reset send real facts (no hardcoded
  Unknown), safe mode clears only on verified-free, device stays
  deselected until explicit tick (no auto-resume after conflict).
- HID timeout: overlapped IO, CancelIoEx on that operation only;
  motherboard timeout halts control + safe mode, no retry.
  Disconnect releases ownership; safe-mode device does not
  auto-recover on reconnect. Restart: nothing pre-ticked, no command
  sent, profile look only.
- Note: ordinary disconnect (no safe mode) remembers the tick and
  re-acquires ownership on reconnect — design feature; after any
  conflict/safe-mode there is no auto-resume.
- Live conflict with real MSI/ASUS software: UNVERIFIED (PC test
  not allowed).

## P5 Installer — VERIFIED script / BLOCKED runtime
- NSIS rebuilt with makensis (log kept). Licence page before
  components/directory; Desktop + Start-with-Windows `Section /o`
  default OFF; Finish Launch tick now default OFF (fixed);
  per-user `%LOCALAPPDATA%\Programs\NRGB`, RequestExecutionLevel
  user, HKCU only, no admin; uninstall deletes only installer
  files/shortcuts/Run entry, user data (settings/profiles/logs)
  preserved (RMDir without /r); no process-kill/driver/RAM code.
- Inno script retained: licence set, tasks unchecked, per-user;
  admin-override dialog removed (fixed). No Inno-built binary
  shipped — UNVERIFIED.
- Fresh install/upgrade/launch/shortcuts/uninstall on real Windows:
  BLOCKED/UNVERIFIED (no Windows/Wine).

## P6 Portable — VERIFIED static / UNVERIFIED clean-Windows run
- `NRGB-portable.zip` 2,189,104 B, 11 files, testzip clean, relative
  paths only, 0 DLLs (system DLLs only per imports), inner EXEs
  hash-match dist, no dev-path dependency (exe-relative data/
  settings/profiles/logs in code). Runtime persistence on clean
  Windows UNVERIFIED.

## P7 Physical RGB — UNVERIFIED
- No PC test, no colour command sent. Checklist:
  `verification/HARDWARE-ACCEPTANCE-CHECKLIST.md` (known hardware,
  14 tests, Expected/Actual pending/PASS-FAIL pending/Evidence/
  Limitations).

## P8 UI/UX — VERIFIED render+code / UNVERIFIED real Windows
- Dashboard render read back visually: N logo, English, 6 rows
  (Motherboard TEST PENDING, ARGB Header 1–3 with 60-LED steppers,
  Keyboard UNSUPPORTED off, Mouse DETECTED ONLY off), Select all
  "selectable only", 4 of 6, Profile Default, Rainbow, colour bar
  #8000FF, Brightness 100%, Speed 50%, Applies-to chips, Check
  again. No overlap/clipping. RAM not on screen.
- Code: device toggles, Select All selectable-only, colour/effects/
  profiles (save/new/rename/delete/import/export/default), settings
  toggles default off, safe-mode disabling + toasts, activity log,
  DPI-aware responsive scaling both ways with aspect lock
  (880x564 min @96DPI, WM_DPICHANGED).
- Real Windows screenshots/font/hover/DPI behaviour UNVERIFIED;
  render is a mock, not shipped-paint proof.

## P9 Performance — VERIFIED measured (Linux VM only)
- benchmark_core (Release core, this VM): rainbow 120 LED
  0.0165 ms/frame, 360 LED 0.0506 ms/frame; meteor/wave/custom
  lower (full log `verification/logs/benchmark-core.log`).
  Database load 4.804 ms avg (4+494 records); profile save
  0.180 ms, load 0.068 ms; RSS 3,568 kB start → 7,936 kB after
  database load.
- Windows idle CPU/RAM, paint time, HID latency: UNVERIFIED.

## P10 Deliverables — VERIFIED
- `~/workspace/your_files/NRGB-Setup.exe` 1,362,770 B
  sha256 `1b4b276696576d1fe8acc8b393423508046f6b218f882f12551de9421935b9f6f`
- `~/workspace/your_files/NRGB-portable.zip` 2,189,104 B
  sha256 `99bf36fb8abd52a3f30e143ef6a732a61bfc2c931fb984ba7ec4272817ef675f`
- `~/workspace/your_files/NRGB-project.zip` 472,679 B, 103 files
  sha256 `a1d2c89e0334a7059976e95a95908fc5ec3c9034431126dc8c81db5bcc3f1415`
- dist EXEs: NRGB.exe sha256
  `10a479b8aae799d0d19de3f040941bc513d32ac7031db7676513bbded0cad4d1`,
  NRGB-core.exe sha256
  `fc95e20dfc2b2055722d542acaacbfa011f027a31b3dc1f037fa1ccd722b9811`
  (portable inner EXEs identical). `verification/checksums.txt`.
- Reports/logs/checklist under `~/workspace/argb-app/verification/`;
  summary copy `~/workspace/your_files/NRGB-verification-report.md`.

## Defects found & fixed in verification
1. Safe Mode/Check Again not wired in shipped Win32 app → wired
   (real facts, verified-free only, explicit re-select).
2. NRGB-core.exe had no version resource → added (0.9.0, Musa01).
3. NRGB.exe CompanyName inconsistency → Musa01 (real name only in
   copyright/licence).
4. Inno admin-override dialog → removed (per-user always).
5. NSIS Finish Launch tick default on → off.
Then: tests rerun (712), MinGW Release rebuilt, NSIS installer
rebuilt, portable + project zips regenerated, changelog updated.

## Remaining bugs / limitations
- FAILED: GitHub stale — assets/ missing, verification fixes not
  pushed (binary push BLOCKED via connector; parent/owner push).
- UNVERIFIED: all real-Windows runtime (launch, install, portable,
  UI paint/DPI, idle CPU/RAM), live vendor conflict, Qt UI compile,
  Inno-built installer, embedded NSIS payload byte-match.
- UNVERIFIED: physical RGB (fans half-lit diagnosis unproven,
  per-header/per-LED, mouse write; keyboard unsupported).
- Unsigned binaries (SmartScreen possible). Debug sections present
  in EXEs (larger size). Ordinary-disconnect tick memory (above).
