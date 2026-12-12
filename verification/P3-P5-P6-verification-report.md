# NRGB Independent Verification — P3 + P5 + P6

Date: 2026-12-12 (PKT). Version file: `0.9.0`. Method: `file`, `objdump -x/-p/-h/-f`,
`strings` (ASCII + UTF-16LE), `sha256sum`, `unzip -l`, Python `zipfile` (testzip + hashes),
installer script inspection, settings/profile code-path inspection.
PC test nahi kiya, RAM out of scope raha, koi code change nahi kiya.

Status matlab: VERIFIED = tool output se sabit. FAILED = check kiya, kami mili.
UNVERIFIED = check nahi ho saka. BLOCKED = is environment mein mumkin nahi (Windows/Wine nahi).

---

## P3 — EXE verification

### NRGB-Setup.exe (installer)
- VERIFIED file type: `PE32 executable (GUI) Intel 80386, for MS Windows, Nullsoft Installer
  self-extracting archive, 7 sections` (NSIS stub). Manifest string: `Nullsoft Install System
  v3.09-4`, `requestedExecutionLevel level="asInvoker"`.
- FAILED (x64 expectation par): Setup stub x64 **nahi** hai, 32-bit i386 PE32 hai. Ye NSIS ka
  normal stub hai aur 64-bit Windows par chalta hai, lekin "PE architecture x64" wali baat
  Setup.exe ke liye sach nahi — x64 andar wale app EXEs hain (neeche). Payload andar se nikaal
  kar verify nahi ho saka (7z/extractor nahi, payload solid-LZMA compressed hai, filenames
  plain strings mein nahi milte), is liye embedded payload ka dist EXEs se exact match
  UNVERIFIED/BLOCKED hai.
- VERIFIED size: 1,340,082 bytes (1,308.7 KiB / 1.278 MiB). `your_files/NRGB-Setup.exe`
  symlink hai `../goals/n-rgb-lightweight-pc-argb-controller-app/files/NRGB-Setup.exe` par,
  aur `dist/NRGB-Setup.exe` se byte-identical hai (`cmp` pass, same SHA256).
- VERIFIED SHA256: `2534e2acb40af0181e388f49b66aa01af5db6fb35e4b33c7f60282b221b29951`
- VERIFIED version resource (UTF-16 strings): CompanyName `Musa01`, FileDescription
  `N/RGB Setup - Universal RGB Ecosystem Controller`, FileVersion `0.9.0`,
  LegalCopyright `Copyright (C) 2026 Dawood Musa. Licensed under GPL-3.0.`,
  ProductName `N/RGB`, ProductVersion `0.9.0`.
- VERIFIED imports (7 DLLs, sab Windows system): ADVAPI32, COMCTL32, GDI32, KERNEL32,
  ole32, SHELL32, USER32. Koi third-party DLL nahi.
- VERIFIED unsigned: PE Security Directory (Entry 4) = 0/0, Authenticode signature nahi.
  Windows SmartScreen warning aa sakti hai — ye runtime behaviour UNVERIFIED hai.
- Note: PE timestamp 2024-04-11 NSIS exehead ka hai, build date nahi.

### dist/windows/NRGB.exe (app)
- VERIFIED: `PE32+ executable (GUI) x86-64, for MS Windows, 20 sections`,
  subsystem Windows GUI, DllCharacteristics HIGH_ENTROPY_VA + DYNAMIC_BASE + NX_COMPAT.
  PE timestamp Sat Dec 12 16:24:12 2026.
- VERIFIED size: 3,686,697 bytes (3,600.3 KiB / 3.516 MiB).
- VERIFIED SHA256: `7f4d013d963fff036d9b0ea0a6a109ea261ebecc565b7d81842efeba7009046e`
- VERIFIED version resource: CompanyName `Dawood Musa` (Setup ke `Musa01` se mukhtalif —
  inconsistency note), FileDescription `N/RGB - Universal RGB Ecosystem Controller`,
  FileVersion `0.9.0`, InternalName `NRGB`, OriginalFilename `NRGB.exe`,
  ProductName `N/RGB`, ProductVersion `0.9.0`, LegalCopyright GPL-3.0 wala.
- VERIFIED imports (8 DLLs, sab Windows system): ADVAPI32, GDI32, HID.DLL, KERNEL32,
  msvcrt, SETUPAPI, SHELL32, USER32. Qt ya koi third-party DLL nahi — standalone claim
  static level par VERIFIED.
- VERIFIED unsigned (Security Directory 0/0). Manifest mein requestedExecutionLevel
  string nahi mili (default asInvoker, admin nahi mangta — static inference).
- Note: 9 `.debug_*` sections binary mein mojood hain (size barha hua hai, strip nahi hua).
  Strings mein `github.com/dawoodmusa01/NRGB` mila — public naam wali rule ke hisaab se
  parent ko flag.

### dist/windows/NRGB-core.exe (console core)
- VERIFIED: `PE32+ executable (console) x86-64, for MS Windows, 19 sections`,
  subsystem Windows CUI. PE timestamp Sat Dec 12 16:23:41 2026.
- VERIFIED size: 3,184,059 bytes (3,109.4 KiB / 3.037 MiB).
- VERIFIED SHA256: `4691d2b6198fe174e07693fb1674ba6a60224281bdd858ae893689f5ce9ecd13`
- FAILED version info: `.rsrc` section hi nahi, koi VS_VERSION_INFO / FileVersion /
  ProductName string nahi mili. Windows Properties mein version khaali dikhega.
- VERIFIED imports (sirf 2): KERNEL32, msvcrt. HID/SETUPAPI import nahi — core binary
  direct HID import nahi karta (static fact; runtime behaviour UNVERIFIED).
- VERIFIED unsigned (Security Directory 0/0), debug sections mojood.

### Launch / runtime
- BLOCKED/UNVERIFIED: Wine available nahi (`wine`, `wine64`, `wine32` — command not found,
  `/usr/bin/wine*` mojood nahi). Is liye launch, window khulna, device detection,
  settings persistence ka **runtime** test nahi hua. Fake claim nahi: ye sab UNVERIFIED hai,
  sirf Windows par (owner ke saamne) sabit hoga.

---

## P5 — Installer scripts

### NSIS `installer/NRGB.nsi` (shipped Setup isi se bana hai, stub v3.09-4 match karta hai)
- VERIFIED licence pehle: page order Welcome → License (`..\LICENSE`) → Components →
  Directory → InstFiles → Finish (lines 63–68). Koi choice licence se pehle nahi.
- VERIFIED desktop/startup optional default OFF: `Section /o "Desktop shortcut"` (line 114),
  `Section /o "Start with Windows"` (line 118) — `/o` matlab unchecked by default.
  Startup tick ho to HKCU Run value `N/RGB` = `"$INSTDIR\NRGB.exe" --minimized`.
- VERIFIED per-user, no admin: `RequestExecutionLevel user` (line 32),
  `InstallDir "$LOCALAPPDATA\Programs\NRGB"` (line 30), registry sirf HKCU,
  `SetShellVarContext current`. Manifest asInvoker bhi match karta hai.
- VERIFIED uninstall user data preserve (script level): Uninstall section sirf installer ki
  files/shortcuts/Run entry delete karta hai; `RMDir` bina `/r` ke hai, is liye
  `nrgb-settings.json` (+.bak), `profiles\`, logs reh jayein to folder bhi reh jata hai —
  intentional. User data delete karne wala koi command script mein nahi.
- VERIFIED script mein process-kill, driver, PawnIO, RAM/SMBus, service install karne wala
  koi code nahi (grep: ye alfaz sirf comments mein hain).
- Note (minor): `MUI_FINISHPAGE_RUN` hai lekin `MUI_FINISHPAGE_RUN_NOTCHECKED` nahi, is liye
  Finish page par "Launch N/RGB" tick pehle se laga hota hai (user untick kar sakta hai).
  "Nothing turns on by itself" ke saath ye chhoti si tension hai — script fact VERIFIED,
  asal UI behaviour UNVERIFIED.
- UNVERIFIED/BLOCKED asal install: install, shortcuts, registry, uninstall ka asal
  Windows par chalna is environment mein test nahi ho saka (Windows/Wine nahi, PC test mana).

### Inno `installer/NRGB.iss`
- VERIFIED script mojood hai, `MyAppVersion "0.9.0"` VERSION file se match karta hai,
  LicenseFile set hai, dono tasks `Flags: unchecked` (desktopicon, autostart),
  `CloseApplications=no`, `RestartApplications=no`, koi `[UninstallDelete]` nahi
  (user data preserve), DefaultDirName `{localappdata}\Programs\NRGB`,
  ArchitecturesAllowed/InstallIn64BitMode `x64compatible`, MinVersion 10.0.
- FAILED/flag per-user sakhti par: `PrivilegesRequired=lowest` ke saath
  `PrivilegesRequiredOverridesAllowed=dialog` (line 48) hai — user ko admin install
  chunne ka dialog mil sakta hai, jo "per-user, no admin" wali sakht rule ko kamzor karta hai.
- UNVERIFIED Inno binary: `dist/` mein koi `NRGB-Setup-Inno.exe` mojood nahi, sirf NSIS
  `NRGB-Setup.exe` hai. Inno script se bana installer ship nahi hua / verify nahi ho saka.
- UNVERIFIED/BLOCKED asal Inno install bhi Windows ke baghair mumkin nahi.

---

## P6 — Portable zip + project zip

### NRGB-portable.zip
- VERIFIED size 2,159,471 bytes (2,108.9 KiB / 2.059 MiB), SHA256
  `dfe47a7f3e74384710744e09584c358a02600c6994d5c79d8ce52a3266327f64`.
- VERIFIED contents: 11 files, uncompressed total 7,624,864 bytes, `testzip` = None
  (koi corrupt entry nahi):
  `NRGB/NRGB.exe` (3,686,697), `NRGB/NRGB-core.exe` (3,184,059), `NRGB/README.txt` (3,107),
  `NRGB/LICENSE` (35,864), `NRGB/VERSION` (6), `NRGB/CHANGELOG.md` (15,770),
  `NRGB/data/device-database.json` (484,172), `NRGB/data/research-catalog.json` (193,556),
  `NRGB/docs/USER-MANUAL.md` (12,255), `NRGB/docs/KNOWN-LIMITATIONS.md` (7,304),
  `NRGB/docs/RELEASE-NOTES-v0.9.0.md` (2,074).
- VERIFIED andar wale dono EXE dist walon se byte-identical hain: zip ke andar
  NRGB.exe SHA256 `7f4d013d…9046e` aur NRGB-core.exe `4691d2b6…cd13` — dist hashes se exact match.
- VERIFIED missing DLL check (static): zip mein 0 DLL files; dono EXE ke imports sirf
  Windows system DLLs hain (NRGB.exe 8, core 2 — upar list). Koi Qt/third-party DLL
  missing nahi. Runtime DLL load phir bhi Windows par hi sabit hoga = runtime UNVERIFIED.
- VERIFIED relative paths: saari entries `NRGB/…` relative hain; absolute path, drive
  letter ya `..` traversal koi nahi.
- VERIFIED dev directory dependency nahi (static): EXE strings mein `/home/…`, `argb-app`
  ya `workspace` path nahi mila. Data path code mein pehle `g_exeDir/data/device-database.json`
  hai (win32_main.cpp:516), phir exe ke saath, phir `../data` aur cwd-relative fallbacks —
  primary path exe-relative hai, dev folder par dependency nahi.
- VERIFIED settings/profile persistence code path (code level): `g_exeDir`
  `GetModuleFileNameA` se exe ke folder se banta hai (win32_main.cpp:3363–3367);
  settings `g_exeDir/nrgb-settings.json` (line 429, `.bak` recovery app_settings.cpp mein),
  profiles `g_exeDir/profiles/` ProfileStore (line 725), log `g_exeDir/nrgb.log` (line 222).
  Zip mein pehle se koi settings/profile file nahi — pehle run par banti hai.
  Asal likhna/parhna (runtime persistence) UNVERIFIED/BLOCKED (Windows/Wine nahi).
- VERIFIED portable README contents se match karta hai (11 files wali list, settings
  exe ke saath, Program Files mein na rakhne ki warning).

### NRGB-project.zip
- VERIFIED size 466,409 bytes (455.5 KiB / 0.445 MiB), SHA256
  `afea6882d138e4baf9febe085bed2920a3fc943a6ba8980183f88cdb53df5aff`.
  Symlink hai goals files wale asal file par.
- VERIFIED contents count: 102 files, uncompressed 2,067,763 bytes, `testzip` = None,
  koi EXE/DLL nahi, absolute/traversal path koi nahi. Source, tests, docs, installer
  scripts, data, assets sab shaamil hain.

---

## Checksums
- VERIFIED `verification/checksums.txt` likha gaya: teeno deliverables
  (NRGB-Setup.exe, NRGB-portable.zip, NRGB-project.zip) + dist ke dono EXE,
  `sha256sum -c` se 5/5 OK.

## Khulasa (sach, bina barha charha kar)
- VERIFIED: dono app EXE x64 PE32+, version 0.9.0 (core ke ilawa), sirf system DLLs,
  portable zip saaf/relative/hash-match, project zip 102 files saaf, NSIS script ke
  licence-first / optional-off / per-user / user-data-preserve rules script level par theek.
- FAILED: Setup stub x64 nahi (i386 NSIS stub, payload andar se unverified);
  NRGB-core.exe mein version resource hi nahi; Inno script mein admin-override dialog
  allowed hai; teeno binary unsigned hain; CompanyName Setup mein Musa01, app mein Dawood Musa.
- UNVERIFIED/BLOCKED: launch, window, device detection, settings persistence runtime,
  asal install/uninstall, embedded NSIS payload ka exact match, Inno-built installer —
  ye sab Windows par owner ke saamne test ke baghair sabit nahi ho sakte. Wine is machine par nahi.
