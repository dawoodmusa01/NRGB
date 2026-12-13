# N/RGB Independent Clean-Room Audit (2026-12-13)

OpenRGB was used only as a functional reference in earlier work
(`openrgb-gap-analysis-2026-12-13.md`). No OpenRGB source, functions,
classes or algorithms were copied, modified or reused; all N/RGB code
is original. Only the features listed in Dawood's clean-room command
were implemented — no extra OpenRGB features.

Design unchanged. No colour command was sent to Dawood's PC; he will
Apply and test himself.

## Scope audit — the 13 required features

| # | Feature | Before this pass | After |
|---|---------|------------------|-------|
| 1 | Motherboard RGB/ARGB control | ASUS AURA driver + safety gate; onboard-skip, firmware-aware channel numbering, direct apply bit, Gen1 select, EC36 always (previous fix) | Unchanged, re-verified by simulation tests |
| 2 | 5V ARGB / 12V RGB separate | Type-level separation in C++; 12V count probed but never surfaced | Detect now reports `rgb12vHeaders` + `rgb12vStatus: detected-only`; Compatibility shows a grey 12V row when present. No 12V write path claimed (unverified) |
| 3 | Fans / LED strips | ARGB header channels with configured LED counts | Unchanged |
| 4 | ASUS/MSI/Gigabyte/ASRock/Colorful | Registry records; UI hard-coded ASUS wording | Detect reports real `motherboard.manufacturer` + `vendor` (SMBIOS/DMI) and a `vendors[]` status array; Compatibility shows honest vendor rows |
| 5 | RGB RAM brands | SMBIOS detection, per-brand backends, no SMBus write | Detect adds `ramBrands[]` with per-brand status + note; Compatibility shows grey brand rows |
| 6 | Global sync | Sync Center select-all + one Apply to selected channels | Unchanged (selected channels receive the same effect; unsupported never falsely synced) |
| 7 | Individual / group control | Device cards + zone toggles | Unchanged |
| 8 | Lighting Studio + effects | 4 design effects wired to backend firmware effects | Unchanged (design shows four; backend offers the full verified-mode list) |
| 9 | Custom effect creation | Designer logic in C++ ecosystem module, not reachable from Electron | New backend `custom-apply`: 2–8 colour stops, gradient per-LED direct frame through the same safety gate; Electron IPC `customApply` validated |
| 10 | Profiles save/load/apply | C++ profile store, not wired to Electron | Backend `profile-save/list/load/apply/delete` (atomic JSON in `NRGB_DATA_DIR`), Electron IPC wired; successful Apply auto-saves profile `last`; Restore-last-effect setting re-applies it once on launch |
| 11 | Detection / compatibility | Real detect, honest statuses | Extended with vendor, 12V, RAM-brand data (above) |
| 12 | Conflict Manager / safe mode | Vendor-app re-check on apply, ownership safe mode, halt on motherboard error, no retry | Unchanged |
| 13 | Restore / default lighting | Restore = firmware rainbow on listed channels only | Unchanged; deselect/master-off restore only synced channels |

## Dummy/fake behaviour removed

- Settings page toggles were dummy local state, three defaulting ON.
  Now: real persisted settings (`userData/nrgb-settings.json`), all
  default OFF, save failure shows the real error and rolls the toggle
  back. Startup uses the OS login item (`--hidden` starts minimised),
  Lights-off-on-sleep sends effect `off` to the applied channels on
  suspend and re-applies on resume, Low CPU caps the preview at
  ~30 updates/sec.
- Apply IPC response dropped `skippedChannels`; it is now returned, so
  partial applies are reported honestly.
- Profile-apply now echoes the full applied profile (sleep/resume
  replay works for profile applies too).

## Vendor / RAM status (honest, no unverified claim)

Motherboards: ASUS **partially supported** (only the verified AURA
controller 0B05:19AF receives commands; visual colour confirmation on
Dawood's PC still pending). MSI, Gigabyte, ASRock **detected only**
(identified, no verified control path, grey). Colorful **unknown**
(no verified controller information, grey).

RAM: CORSAIR **compatible** via the official iCUE SDK path only —
iCUE must be running, SDK not bundled, physical test pending, no
command sent today. G.SKILL, Kingston, ADATA, TEAMGROUP, GeIL,
Patriot **detected only**. Crucial, KLEVV, Other **unsupported**.
No RAM model is VERIFIED. No SMBus/I2C register write exists.

Peripherals: Glorious Model O detected only, Bloody MS68 unsupported.

## Verification (no PC colour command sent)

- C++ ctest **17/17 pass** (new `nrgb_backend_tests`: custom gradient
  packets/channel/LED coverage, profile save/load/refuse, vendor
  classification, 12V status), plus existing simulation side-effect
  checks (onboard 0 + 3 headers, direct 60-LED coverage, Gen1 once,
  no EC3F on apply, deselect sends nothing, write failure stops
  without retry).
- Real Linux backend protocol flow: ping/detect (vendors + ramBrands
  arrays correct), profile save/list/load round-trip, profile-apply /
  custom-apply / apply all refuse honestly with "controller not
  found" (no controller on this machine), bad custom colours refused
  before the gate.
- Electron: `node --test electron/nrgb-core.test.js` **10/10 pass**
  (settings defaults all OFF, atomic write, corrupt-file error,
  payload validation, mock profile flow), `npm run typecheck` pass,
  `npm run build` pass.
- Windows: backend cross-built MinGW, `nrgb-backend.exe` PE32+ console
  x86-64; Electron portable rebuilt, `NRGB.exe` PE32+ GUI x86-64,
  backend bundled under `resources/backend/`.

## Still unverified

- Actual fan/LED colour change on Dawood's PC (his own Apply test).
- Login-item startup, `--hidden` minimised start, sleep/resume
  behaviour on real Windows.
- 12V RGB header control, MSI/Gigabyte/ASRock/Colorful control, all
  RAM control — detected-only/unsupported until a verified protocol
  and physical test exist.
- NSIS installer not rebuilt (Linux wine32 limitation); portable ZIP
  is the deliverable. GitHub not pushed.
