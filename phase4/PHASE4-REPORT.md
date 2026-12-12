# N/RGB Phase 4 — Autonomous Full Project Execution Report

Date: 2026-12-12 · Version: 0.10.0 · Owner: Musa01

Phase 1 (verification), Phase 2 (optimization) and Phase 3
(universal backends) were already complete. Phase 4 audited the
whole project — code, UI, docs, installer, portable package, tests,
security, performance, accessibility/polish — and fixed everything
fixable without a PC/hardware test. No PC test was done and no
colour command was sent. Physical hardware acceptance remains
PENDING/UNVERIFIED.

## Baseline carried in

43 backends (0 SUPPORTED, 1 PARTIALLY SUPPORTED ASUS AURA
`0B05:19AF`, 34 DETECTED ONLY, 4 UNSUPPORTED incl. RAM out of
scope, 2 COMPATIBLE identification-only, 2 UNKNOWN Colorful/
Biostar), SDK licence gate closed, 5V/12V type separation, DLL
security, 972 checks, ctest 12/12 Debug+Release.

## Defects and gaps found and fixed

1. Version was still 0.9.0 with all Phase 2/3 work sitting in
   CHANGELOG [Unreleased]. Bumped to 0.10.0; every literal copy
   (VERSION, both .rc files, Inno script, Win32/Qt About text,
   render previews, current-version doc lines) made consistent;
   new `docs/RELEASE-NOTES-v0.10.0.md`; changelog finalized.
2. NSIS uninstall never deleted `docs\BACKENDS-AND-SDK.md` and
   `docs\HARDWARE-MATRIX.md`, leaving a leftover docs folder.
   Fixed; the audit tool now checks uninstall deletes every
   shipped doc.
3. Legacy `src/aura_test.py` sent real colour commands plus EC3F
   0x55 save-to-board with no guard and a misleading "Safe" label.
   It now refuses to run without `--owner-present-i-understand`,
   and `src/README.md` labels every legacy script (shipped: none).
4. Accessibility: the custom-drawn Win32 UI had only Esc. Added
   Ctrl+1/2/3 page switching, F5 Check Again (read-only, never
   auto-resumes), Ctrl+Q through the normal close path. Documented
   in the user manual; remaining limits (no tab stops, no
   screen-reader support, no high-contrast theme) stated plainly in
   `docs/KNOWN-LIMITATIONS.md`.
5. Stale docs: profile-panel UI was described as "not built yet"
   (it is built); DEVELOPER ctest count said 10 (it is 12);
   portable README file list was shorter than the actual package;
   render previews claimed to mirror the UI without saying they
   are design renders, not screenshots. All corrected.
6. Missing release infrastructure: `tools/audit_release.py`
   (35 checks: version copies, installer rules, JSON/duplicate
   VID-PID, TODO/placeholder scan, RAM UI row, markdown links),
   `.gitignore`, `.gitattributes`, `SECURITY.md`,
   `CONTRIBUTING.md`, `SHA256SUMS.txt`, and a final hardware
   acceptance checklist (25 rows, all PENDING).

## Verification (this build, off-PC)

- Debug and Release, `-Wall -Wextra -Wpedantic -Werror`: build
  clean, ctest 12/12 both (972 checks).
- ASan+UBSan (leak detection on): ctest 12/12, no reports.
- TSan: ctest-equivalent 12/12 via `setarch -R` (the VM's ASLR
  mapping otherwise trips TSan itself), no data-race reports.
- Simulation suite included in the 12 (fake controller).
- Benchmark rerun (`phase4/benchmark-run.log`): registry build
  ~0.16 ms once, lookup ~0.36 us, mayCommand=1, sdkBundled=0;
  no regression claim beyond this VM.
- MinGW-w64 Release cross-build with warnings-as-errors: clean.
  `NRGB.exe` imports only Windows system DLLs (ADVAPI32, GDI32,
  HID, KERNEL32, msvcrt, SETUPAPI, SHELL32, USER32);
  `NRGB-core.exe` only KERNEL32/msvcrt. Version resource 0.10.0 /
  Musa01 verified in both EXEs and the Setup.
- NSIS installer built; licence-first, optional-off, per-user
  rules verified by the audit tool.
- Dashboard + compatibility renders regenerated at v0.10.0 and
  read back: no overlap, honest TEST PENDING / DETECTED ONLY /
  UNSUPPORTED labels, RAM absent, 5V labelling present.
- `tools/audit_release.py`: 35 passed, 0 failed.

## Exact blockers (external, not placeholders)

Windows runtime of this exact build (incl. MSVC compile + Defender
scan); physical RGB acceptance on the real PC; GitHub binary
assets (connector carries text files only — icons/bitmaps/EXEs
stay in local packages); Qt UI compile (no Qt here); Inno Setup
binary (no Inno compiler here; NSIS binary shipped instead); code
signing/SmartScreen; vendor SDK redistribution licences;
Colorful/Biostar controller identification. Full list with
reasoning: `docs/KNOWN-LIMITATIONS.md`, Phase 4 section.

## Standing rules honoured

No PC test, no colour command; RAM out of scope and never shown;
safety auto-stop; vendor apps never terminated; unknown ownership
= no write, no auto-resume; English app with N logo; installer
licence first, optionals off, per-user, no admin; GitHub material
English under Musa01; responsive scaling kept; no test weakened;
clean-room (no third-party code copied).
