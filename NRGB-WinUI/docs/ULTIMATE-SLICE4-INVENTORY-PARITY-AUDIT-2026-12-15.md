# N/RGB Native WinUI 0.1 — Ultimate Slice 4 Inventory / Parity / Docs / Tests / Mocks Audit

GPL-3.0 · © Dawood Musa · Publisher Musa01 · 2026-12-15

Read-mostly audit. No `.xaml`, `.cs`, `Services/`, `Pages/`, `Styles/` or
`Controls/` file was edited by this slice. Other slices were editing code
concurrently in disjoint areas, so every count/size below is a snapshot of
the tree as read on 2026-12-15 and must be re-checked after integration.
Reference trees were read only: `~/workspace/argb-app-v1.1` (Electron app +
backend source) and `~/workspace/argb-app`.

## Status vocabulary (used exactly, everywhere)

| Status | Meaning |
|---|---|
| IMPLEMENTED | Code path exists end to end in source (UI → service → engine command or local store). Not a Windows-run claim. |
| PARTIAL | Code path exists but a named part is missing, gated, or unverified in a way that limits the feature. |
| UI ONLY | Visible control/surface with no hardware/engine effect, honestly disabled or labelled. |
| MISSING | Present in the Electron reference (or expected) and absent here. |
| UNSUPPORTED | Deliberately not supported on this hardware/track; shown with a reason where surfaced. |
| BLOCKED | Refused for safety; zero writes, always (RAM/SPD/SMBus, GPU, firmware flashing). |
| NOT VERIFIED | Cannot be claimed from Linux source evidence; needs Windows compile/run or owner-PC hardware test. |

Boundaries held throughout: Native version **0.1**; safety absolute; only
ASUS `0B05:19AF` is VERIFIED; RAM and GPU paths are BLOCKED; PENDING
CAPTURE is zero-write; clean-room own code/protocol, no other software's
name in the product; English. Detection is not support. Success is only
what the engine confirms in `appliedChannels`.

---

## 1. Complete inventory (snapshot)

Tree at audit start: 86 files, 10,785,194 bytes. By extension: 31 `.cs`,
14 `.xaml`, 16 `.md`, 10 `.png` (mocks), 3 `.ttf`, 3 `.txt`, 3 `.py`,
1 `.csproj`, 1 `.ico`, 1 `.exe` (own Neuro Engine), 1 `.json` (device
database), 1 `.ps1`, 1 `LICENSE`. This slice adds this document, so the
integrated tree has one more `.md`.

| Area | Files | Contents (evidence) |
|---|---|---|
| Root | `App.xaml(.cs)`, `MainWindow.xaml(.cs)`, `NRGB.WinUI.csproj`, `README.md`, `RELEASE-MANIFEST.txt`, `LICENSE` | App resources/theme overrides, shell (sidebar + top pill nav, header, power pill, global banner, frame), project (net8.0-windows10.0.19041.0, win-x64, unpackaged, self-contained, version 0.1 / 0.1.0.0, Musa01), docs, manifest, GPL-3.0. |
| `Models/` (8) | `AppState`, `Capabilities`, `ColourEngine`, `EffectRegistry`, `EngineHealth`, `LifecyclePolicy`, `LightingTruth`, `PersistenceSchema` | Nav/effect enums, detect/apply DTOs, capability labels, single OKLCH colour engine, effect registry, engine error/state + restart + reply validation, lifecycle + accessibility policy, lighting truth (request/confirm/fail), persistence schemas. |
| `Services/` (11) | `AppController`, `AtomicFileStore`, `DiagnosticsLog`, `LocalizedStrings`, `NeuroEngineClient`, `NeuroEngineService`, `SafePath`, `SafetyGate`, `SettingsStore`, `TrayService`, `UpdateContract` | Orchestration, atomic JSON + recovery/quarantine, redacted rotating log, string table, line-JSON engine client, gated engine service, path safety, safety gates, settings/last-look/startup/tray/sleep/auto-profile runtime, tray icon, update/startup-validation contract. |
| `Pages/` (13) | Home, SyncCenter, LightingStudio, Compatibility, Settings, About (`.xaml`+`.xaml.cs` each) + `PageHelpers.cs` | Six pages; helpers build dynamic rows/cards, profile look mirror, shared controls. |
| `Controls/` (3) | `LedStripControl.xaml(.cs)`, `SidebarPreviewControl.cs` | Animated LED strip + reflection; sidebar preview shapes per effect. |
| `Styles/` (4) | `Colors`, `Controls`, `Icons`, `Typography` (`.xaml`) | Tokens/gradients/dimensions, custom dark control templates + visual states, 30 outline Path icon geometries, Inter/JetBrains Mono type styles. |
| `Views/` (2) | `LoadingScreen.xaml(.cs)` | Splash: aurora/vignette, gradient logo, thin rainbow wave, LOADING, boot status, Retry. |
| `Assets/` | `icon.ico`, `Fonts/` (InterVariable, InterVariable-Italic, JetBrainsMono + 2 licence texts) | Box icon; bundled fonts with licences (see §7). |
| `backend/` (2) | `neuro-engine.exe` (2,102,272 B, PE x86-64), `device-database.json` (510,922 B, schemaVersion 2) | Own engine + database, copied beside the app by the csproj. Never a stub. |
| `docs/` | 14 pre-existing `.md` + this audit + `mocks/` (10 PNG) | See §13 for the doc map. Mocks are MOCK-labelled PIL renders, not screenshots. |
| `tests/` (3) | `run_tests.py`, `windows-clean-install-check.ps1`, `README.md` | Linux contract suite; Windows clean-install script (written, NOT VERIFIED — never run); test readme. |
| `tools/` (2) | `validate.py`, `make_mocks.py` | Static validation; MOCK PNG generator. |

Largest source files (snapshot): `Pages/LightingStudioPage.xaml.cs`,
`Pages/PageHelpers.cs`, `Pages/HomePage.xaml.cs`,
`Pages/CompatibilityPage.xaml.cs`, `Services/NeuroEngineService.cs`.
No file in the tree is an exact duplicate of another (SHA-256 checked).

---

## 2. Feature-parity matrix (Electron reference → WinUI 0.1)

Reference: `argb-app-v1.1/electron-app` (`app/`, `components/nrgb/*`,
`lib/colour-engine.ts`, `lib/nrgb-data.ts`, `electron/`). Statuses are
source-evidence only; every IMPLEMENTED row is still NOT VERIFIED on
Windows until compiled and run on the owner's PC.

| Feature | Status | Evidence / gap |
|---|---|---|
| Splash (aurora, wave, LOADING, boot status, Retry, min display + fade) | IMPLEMENTED | `Views/LoadingScreen.*`; error/Retry path present. Timing/smoothness NOT VERIFIED. |
| Shell: sidebar nav (6), top pill nav (narrow), header title/subtitle, power pill, global banner + dismiss/retry | IMPLEMENTED | `MainWindow.xaml(.cs)`; handlers `Nav_Click`, `PowerPill_Click`, `GlobalBannerDismiss/Retry_Click`. |
| Sidebar animated preview + "PREVIEW OF" + effect name + sync count, `v0.1 · ASUS only` | IMPLEMENTED | `Controls/SidebarPreviewControl.cs`, `MainWindow.xaml`. |
| Home: pulse preview, LED strip, motherboard/ARGB/RAM cards, Peripherals hub + trio + expandable panel | IMPLEMENTED (RAM/peripheral switches UI ONLY, disabled) | `Pages/HomePage.*`; RAM switch `IsEnabled="False"` in XAML. |
| Home Quick lighting: effect box, swatches, custom colour, brightness, Apply + message | IMPLEMENTED | `EffectBox_SelectionChanged`, `CustomColour_Click`, `BrightnessSlider_ValueChanged`, `Apply_Click`. |
| Home Device Zones: per-zone switch rows, immediate select / deselect-restore | IMPLEMENTED | `AppController.SelectChannelsAsync/DeselectChannelsAsync`; zone rows built in code-behind/helpers. |
| Power OFF = real `effect:"off"` apply; ON reapplies look | PARTIAL | Implemented only when engine reports `off`; otherwise refused honestly (`NeuroEngineService`). Hardware result NOT VERIFIED. |
| Sync Center: device rows + switches, Select All, Profiles (save/delete/list), Master effect (strip, brightness, speed) | IMPLEMENTED (RAM/peripherals rows UI ONLY/disabled) | `Pages/SyncCenterPage.*`; handlers incl. `SelectAll_Click`, `SaveProfile_Click`, `DeleteProfile_Click`. |
| Lighting Studio: Preset/Custom tabs, effect flyout list, swatches, gradient presets + 2–8 stop editor, brightness/speed | IMPLEMENTED | `Pages/LightingStudioPage.*`; `Tab_Click`, `EffectButton_Click`, `Preset_Click`, `AddStop_Click`, `Slider_Changed`. |
| Studio Advanced Colour: hue/saturation/lightness, saturation presets, reset, HEX + numeric R/G/B, HSV, HSL, OKLCH editors | IMPLEMENTED | Numeric fields `NumR…NumOklchH`, `HexBox_KeyDown`, `Numeric_KeyDown`, `SaturationPreset_Click`, `ResetColour_Click`. |
| Studio favourites / history / saved gradients / palettes | IMPLEMENTED (local store) | `FavouriteToggle_Click`, `SaveGradient_Click`, `ColourStore` in Studio code-behind. Persistence format is local; cross-track sync MISSING (not claimed). |
| Studio calibration: gamma, R/G/B gains, warm/neutral/cool | IMPLEMENTED (preview + apply fields) | `GammaSlider`, gain sliders, `Temperature_Click`; values gated by `SafetyGate.ColourEngineValues`. |
| Studio Illumination Output slider | UI ONLY | `IlluminationSlider IsEnabled="False"`, fixed 100%; no hardware capability claimed. Correct honest state. |
| Compatibility: Safe Mode banner, detected 2×2 grid, driver rows + badge pills, EXPERIMENTAL zone picker + two-checkbox confirmation, collapsed Unsupported catalogue, board profiles, diagnostics + release ownership | IMPLEMENTED | `Pages/CompatibilityPage.*`; `CatalogueToggle_Click`, `RunDiagnostics_Click`, `ReleaseOwnership_Click`; confirmation built dynamically. |
| Settings: 6 preferences (startup, minimise to tray, restore last effect, low CPU, lights off on sleep, auto-profile) | IMPLEMENTED | `Pages/SettingsPage.*` + `SettingsStore` runtime services; startup verified by registry read-back in code. Behaviour NOT VERIFIED on Windows. |
| Settings: Lighting profiles (save/refresh/apply/delete mirror), Mouse & Keyboard rows, Device setup (LEDs/header), Diagnostics | IMPLEMENTED (peripheral rows PENDING CAPTURE, no switch) | `SaveCurrent_Click`, `RefreshProfiles_Click`, `SaveSetup_Click`, `RunDiagnostics_Click`, `CheckAgain_Click`. |
| About: version 0.1, Support "ASUS motherboards only", Controller/firmware, Publisher Musa01, GPL-3.0, Help card, Check for updates | IMPLEMENTED (update check PARTIAL) | `Pages/AboutPage.*`; update check queries the project's GitHub releases endpoint; install/apply of an update is MISSING — check + message only, no silent install. |
| Profiles via engine (`profile-list/save/load/apply/delete`) + local look mirror | IMPLEMENTED | `NeuroEngineService` profile commands; `PageHelpers` profile-look mirror keeps Sync/Settings consistent. |
| LED count per ARGB header (`set-led-count`, 1..min(maxLeds,120)) | IMPLEMENTED | `SafetyGate.LedCountWrite`; refused whole out of range, never clamped. |
| Tray icon + minimise-to-tray, `--minimised` startup | IMPLEMENTED | `Services/TrayService.cs`, `App.xaml.cs`. NOT VERIFIED on Windows. |
| Diagnostics log (redacted, rotating, export; no auto-upload) | IMPLEMENTED | `Services/DiagnosticsLog.cs`. |
| Localisation-ready strings | PARTIAL | `LocalizedStrings` English table + fallback-to-key; only English ships; UI text is not fully routed through it. |
| Installer (MSI/MSIX/Setup.exe) | MISSING | Source package + self-contained publish folder only; `EnableMsixTooling=false`, unpackaged. Honest gap, not claimed. |
| Auto-update download/install/rollback | MISSING (contract only) | `UpdateContract` defines package/integrity/startup-validation decisions; no downloader/installer is wired. |
| Music/reactive/per-LED direct streaming UI | UNSUPPORTED (v0.1) | Engine database lists such effect names for the ASUS controller, but the WinUI registry exposes 12 effects only; unlisted names are never sent. |
| RAM colour control | BLOCKED | Detected only; no SMBus/SPD write path exists in the UI layer; `RamSpdWritesEnabled=false`. |
| GPU colour control | BLOCKED | `GpuWritesEnabled=false`; no command exists. |
| Firmware flashing | BLOCKED | `FirmwareFlashingEnabled=false`; no command exists. |
| Fan/pump + unrelated peripheral configuration | BLOCKED | `FanPumpConfigEnabled=false`, `PeripheralConfigEnabled=false`. |
| MS68 keyboard / Model O mouse colour | UNSUPPORTED — PENDING CAPTURE | Zero writes; hard-refused in `SafetyGate.IsPendingCaptureDevice` whatever label a report attaches. |
| Windows compile, first run, clean install, tray/startup, real-light Apply | NOT VERIFIED | No .NET/Windows App SDK on this Linux machine. `tests/windows-clean-install-check.ps1` is written, never run. |

---

## 3. Visual comparison matrix

Method: source-level comparison (Electron TSX/CSS tokens vs WinUI
XAML/styles) + MOCK renders. Pixel overlay/diff against Electron is
BLOCKED: no Electron screenshots exist in the reference trees and no
Windows/browser capture was available. Mocks are approximations of the
design, regenerated this slice (§12); code slices may change UI after
this audit, which would make a mock stale — the XAML is the truth.

| Surface | Status | Notes |
|---|---|---|
| Colour tokens, gradients, radius (12), spacing | IMPLEMENTED (source) | `Styles/Colors.xaml` token set; invented colours removed in earlier passes. Rendered result NOT VERIFIED. |
| Typography (Inter UI, JetBrains Mono numbers) | IMPLEMENTED (source) | Bundled fonts via `Styles/Typography.xaml`; fallback behaviour NOT VERIFIED. |
| Icons (30 outline Path geometries, no glyph font) | IMPLEMENTED (source) | `Styles/Icons.xaml`; `<FontIcon` absent from all XAML (comment mention only). Shape fidelity NOT VERIFIED visually. |
| Control templates (button/slider/switch/combo/textbox/checkbox/expander), hover/press/focus/disabled states | IMPLEMENTED (source) | `Styles/Controls.xaml` visual states; 200 ms ease-out transitions in code/styles. Smoothness NOT VERIFIED. |
| Splash, Home, Sync, Studio, Compatibility, Settings, About layouts | PARTIAL | Page-by-page replica passes documented in `docs/REPLICA-*.md`; remaining deltas are listed there and in `NRGB-ELECTRON-NATIVE-VISUAL-COMPARISON.md`. No pixel-perfect claim. |
| Animations (hue-shift, reflection, conic ring, fade-up, pulse, preview shapes) | PARTIAL | Native equivalents in controls/code-behind; frame rate and easing NOT VERIFIED; reduced-motion respected via `AccessibilityContract.AnimationAllowed` + system setting checks in code. |
| Card hover-lift / shadows / glow | PARTIAL | On device cards/buttons (`ApplyCardShadows`), not every card. |
| MOCK PNGs (10 pages/states) | IMPLEMENTED as approximations | MOCK pill on every PNG; 1920 px wide; heights honest per page. Not screenshots. |

---

## 4. Effect matrix

Registry: `Models/EffectRegistry.cs` (12 effects). A backend name is
sent only if the engine reported that exact name in detect
(`IsReportedEffectName`); no substitution, no fallback. Preview colour
maths: `Models/ColourEngine.EffectColourAt`.

| Effect | Colour source | Speed | Backend name | Status |
|---|---|---|---|---|
| Rainbow Wave | generated | yes | `rainbow` (alias `rainbow-wave`) | IMPLEMENTED; streamed smoothness NOT VERIFIED |
| Static | single colour | no | `static` (aliases `solid`, `fixed`) | IMPLEMENTED; hardware-verified on owner ASUS (Electron/engine) |
| Breathing | single colour | yes | `breathing` | IMPLEMENTED; hardware-verified as above |
| Spectrum Cycle | generated | yes | `spectrum-cycle` | IMPLEMENTED; NOT VERIFIED on hardware via WinUI |
| Comet | single colour | yes | `comet` | IMPLEMENTED; capability-gated on reported effects |
| Gradient | gradient stops (2–8) | yes | `gradient` | IMPLEMENTED; oversize refused whole |
| Custom Rainbow | gradient stops (2–8) | yes | `custom-rainbow` | IMPLEMENTED; custom mode resolves its own backend name, never silently `gradient` |
| Multi-colour | gradient stops (2–8) | yes | `multi-colour` (alias `multi-color`) | IMPLEMENTED |
| Aurora | generated palette | yes | `aurora` | PARTIAL — preview-only unless engine reports it; Apply disabled, never substituted |
| Plasma | generated palette | yes | `plasma` | PARTIAL — as Aurora |
| Fire | generated palette | yes | `fire` | PARTIAL — as Aurora |
| Ocean | generated palette | yes | `ocean` | PARTIAL — as Aurora |
| Off | — | — | `off` | PARTIAL — real apply only when engine reports `off` |
| Custom gradient (Studio Custom tab) | gradient stops (2–8) | yes | resolved custom name | IMPLEMENTED via `custom-apply`; capability from `CustomGradientCapability` |
| Music / reactive / per-LED / chase / wave-propagation etc. (database names) | — | — | — | UNSUPPORTED in v0.1 UI; never sent |

Gradient rules: 2–8 stops, each valid `#RRGGBB`; >8 refused whole, never
truncated. Brightness/speed 0–100, refused out of range, never clamped
silently. Advanced colour ranges: hue shift −360..360, saturation/
lightness 0–100, gamma/gains 0–200 (`SafetyGate.ColourEngineValues`).

---

## 5. Hardware capability matrix

UI never talks to hardware; every command goes to the own Neuro Engine
beside the app. Database: `backend/device-database.json`
(schemaVersion 2; 495 identification records — 485 DETECTED ONLY,
10 UNSUPPORTED; 4 owner-PC device records; 4 board profiles, all
`controllable:false`, `physicalTestVerified:false`).

| Hardware | Identity | Status | Writes |
|---|---|---|---|
| ASUS TUF GAMING B850M-E WIFI motherboard LED controller | USB HID `0B05:19AF`, firmware AULA3-AR32-0309 (probe verified) | **VERIFIED** (only verified device; static/breathing + both used ARGB headers, via Electron/engine on owner PC) | Yes, authorised channels only. Third header NOT VERIFIED; streamed effects NOT VERIFIED; WinUI shell NOT VERIFIED. |
| EXPERIMENTAL driver families reported by engine (exact-match identities in `docs/HARDWARE-MATRIX.md`) | per engine `drivers[]` | PARTIAL — implemented in engine, physical test pending per device | Only present + active + zone picked + both owner-present confirmations, re-checked by engine. Never VERIFIED by listing. |
| ASUS PRIME X570 family board profiles (4) | published specifications | UNSUPPORTED for control (COMPATIBLE profile, NOT VERIFIED) | Never from profile alone; catalogue entries always disabled (`CatalogueEntryEnabled => false`). |
| Bloody MS68 keyboard (owner) | `1956:BA11` | PENDING CAPTURE | Zero writes, hard-refused in UI gate. |
| Glorious Model O mouse (owner) | `258A:0036` | PENDING CAPTURE (config read verified in database note; EEPROM write disabled) | Zero writes, hard-refused in UI gate. |
| Colorful motherboard lighting; HP OMEN keyboard | not captured / PID not guessed | PENDING CAPTURE | Zero writes. |
| RAM incl. owner G.Skill Trident Z5 Neo RGB DDR5 | SMBus | BLOCKED / DETECTED ONLY | No SMBus/SPD writes ever; no experiments on owner RAM. |
| GPU lighting | I2C | BLOCKED | No writes; no command exists. |
| 495 identification records | public VID/PID | DETECTED ONLY (485) / UNSUPPORTED (10) | Never commanded; identification is not support. |
| Firmware flashing, fan/pump, peripheral config | — | BLOCKED | Disabled constants; no command in UI layer. |

Capability labels in code (`Models/Capabilities.cs`): VERIFIED /
EXPERIMENTAL (confirmation required) / PENDING CAPTURE (detected only,
no commands) / BLOCKED (control disabled for safety) / detected-only.
Safe Mode (conflict reported) pauses every lighting write; ownership is
never seized and no other program is closed or overridden.

---

## 6. Icon / asset manifest

| Asset | Path | Size (snapshot) | Source / licence | Status |
|---|---|---|---|---|
| Box icon | `Assets/icon.ico` | 40,798 B | Own project icon; wired as `ApplicationIcon`, window/taskbar/tray | IMPLEMENTED (source); rendered sizes NOT VERIFIED |
| Inter variable | `Assets/Fonts/InterVariable.ttf` | 879,708 B | Inter, SIL OFL 1.1 (`Inter-LICENSE.txt`) | Bundled, copied to publish |
| Inter variable italic | `Assets/Fonts/InterVariable-Italic.ttf` | 910,252 B | Inter, SIL OFL 1.1 | Bundled (logo italic) |
| JetBrains Mono | `Assets/Fonts/JetBrainsMono.ttf` | 303,144 B | JetBrains Mono, SIL OFL 1.1 (`JetBrainsMono-LICENSE.txt`) | Bundled (numbers/mono) |
| Outline icons (30) | `Styles/Icons.xaml` | 31,032 B | Own Path geometries: Cpu, Cable, MemoryStick, Keyboard, Mouse, Headphones, Home, Sync, Palette, ShieldCheck, ShieldAlert, Settings, Info, Power, Layers, Fan, Refresh, ChevronDown, Plus, X, Check, Activity, Zap, Sun, Gauge, WandSparkles, SlidersHorizontal, History, Heart, RectangleHorizontal | IMPLEMENTED (source); no glyph-font dependency |
| Neuro Engine | `backend/neuro-engine.exe` | 2,102,272 B | Own C++ engine, GPL-3.0 project | Copied beside app; NOT VERIFIED from WinUI |
| Device database | `backend/device-database.json` | 510,922 B | Own database, schemaVersion 2 | Copied beside app |
| MOCK PNGs (10) | `docs/mocks/winui-*.png` | see §12 | Generated by `tools/make_mocks.py` (PIL, Inter/JetBrains Mono) | Approximations, MOCK-labelled; not shipped in app |
| Raster/SVG logos, photos, Geist font | — | — | None in production tree (see `NRGB-NATIVE-ASSET-MANIFEST.md`) | MISSING by design; logo is text/gradient |

No other image/font assets exist in the tree. Dynamic resource lookups
were checked: every `Application.Current.Resources["…"]` literal key
(CardBrush, GlowCardStyle, MonoFont, MonoText, MutedBrush,
PillNavButtonStyle, SecondaryButtonStyle, VioletGradient) resolves to a
defined `x:Key`; variable-key `Resources[key]` call sites are the known
brush/style helpers in `PageHelpers`, Compatibility, Settings and
Studio code-behind. Every `{StaticResource}`/`{ThemeResource}` reference
resolves (253 keys defined, 72 static references, 0 missing — snapshot).

## 7. Font / licence

- Project: GPL-3.0, © Dawood Musa, publisher Musa01 (`LICENSE`, csproj
  metadata, About page).
- Inter + Inter Italic: SIL Open Font License 1.1, licence text bundled
  and copied to publish output.
- JetBrains Mono: SIL Open Font License 1.1, licence text bundled and
  copied to publish output.
- NuGet: only `Microsoft.WindowsAppSDK 1.5.240311000` and
  `Microsoft.Windows.SDK.BuildTools 10.0.22621.3233` (Microsoft terms;
  see `docs/DEPENDENCY-LICENSE-AUDIT.md`).
- No other third-party code, fonts, icons or images are bundled. Icon
  geometries are own Path data in `Styles/Icons.xaml`. Clean-room: no
  other software's name appears in product code (validated by
  `tools/validate.py`).

---

## 8. Architecture

```
MainWindow (shell) ── Pages (Home/Sync/Studio/Compatibility/Settings/About)
        │                    │  PageHelpers (dynamic rows, profile mirror)
        ▼                    ▼
   AppController ── AppState + LightingTruth (selected vs applied truth)
        │
        ▼
NeuroEngineService ── SafetyGate + Capabilities + EffectRegistry (gates)
        │
        ▼
NeuroEngineClient ── line-JSON over stdin/stdout, one command at a time,
        │            bounded reads, stderr tail, semaphore-serialised
        ▼
neuro-engine.exe + device-database.json  (beside NRGB.exe; own engine)
Local: SettingsStore (settings.json, last-look.json), AtomicFileStore,
DiagnosticsLog, TrayService, UpdateContract, LocalizedStrings.
```

- Single state owner (`AppState`) with `StateChanged` notification;
  pages unsubscribe on unload; navigation sends no command.
- Lighting truth is explicit: `BeginRequest → Confirm/Fail`, conflict,
  off/restored, redetect reset. Optimistic success is not represented.
- Selection ≠ applied: deselect restores firmware rainbow via
  `restore`; failed zone selection rolls back; skipped channels leave
  the synced set.
- Engine process: bounded restart for process start only
  (`EngineRestartPolicy`: max 3 attempts, 250/500/1000 ms backoff);
  a failed/uncertain write is never repeated (`MayRepeat` requires
  `!wasWrite`).
- Lifecycle policy (`LifecyclePolicy`): suspend/hibernate/resume/
  shutdown/sign-out/fast-startup/device removed/arrived/removal-during-
  apply/DPI/close-while-busy each decide block-writes / redetect /
  clear-confirmed / preserve-saved / never-auto-reapply. Saved state is
  never deleted by a lifecycle event.
- Error model (`EngineHealth`): Timeout, Crash, DeviceUnavailable,
  Unsupported, Partial, MalformedResponse, OversizedResponse, Conflict,
  Cancelled, Shutdown, Unknown — distinct end to end, each with a text
  label (status never by colour alone). Malformed/oversized replies are
  rejected whole; unknown extra fields ignored, wrongly-typed known
  fields reject the frame.

## 9. Safety model (absolute)

Checked in the service layer before any command reaches the engine, so
no page can bypass them (`Services/SafetyGate.cs`):

1. Detection is not controllability — only engine-authorised channels/
   drivers may receive commands; duplicates refused.
2. Safe Mode/conflict pauses every write; ownership never seized.
3. EXPERIMENTAL: per-device owner-present confirmation AND explicit
   opt-in, every time; engine re-checks both.
4. PENDING CAPTURE / BLOCKED / detected-only: zero writes. MS68 and
   Model O are hard-refused by identity whatever label is reported.
5. No guessed packets, registers or effect names; exact reported names
   only; no silent substitution or fallback to another effect/device/
   channel.
6. Oversize input (gradient >8 stops, LED count, frames) refused
   whole, never truncated/clamped into range.
7. Firmware flashing, RAM/SPD, GPU, fan/pump and peripheral config:
   disabled constants, no command exists in this layer.
8. Success only from `appliedChannels` (intersected with requested);
   partial is reported as partial; driver success requires the driver
   id in the applied list.
9. Uncertain writes (timeout/crash/removal-during-apply/cancel) are
   never repeated.
10. Profile names are labels, never paths (`SafePath`: reserved names,
    traversal and control characters refused; resolution stays inside
    the target folder).

## 10. Schemas

| Document | Schema | Fields (source) | Rules |
|---|---|---|---|
| `settings.json` | `SettingsSchema = 1` | SchemaVersion, Startup, MinimiseToTray (default off), Restore (off), LowCpu, SleepOff, AutoProfile, LedsPerHeader (default 60, stored clamped 1–120 on load/save) | Future schema preserved untouched (save refused); legacy migrated after backup; corrupt quarantined, defaults used. |
| `last-look.json` | `SavedLookSchema = 1` | SchemaVersion, Effect, Color `#A020F0`, Brightness 100, Speed 50, HueShift, ColourSaturation/Lightness 50, Gamma/gains 100, GradientStops, CustomMode, Enabled, Selected | Range-validated on load; future schema not overwritten. |
| Profile document | `ProfileDocumentSchema = 1` | SchemaVersion, Name, Channels, Effect, Color, Brightness, Speed (+ engine-side profile store) | `IsValid()` gate; name via `SafetyGate.ProfileName` (≤64 chars, safe-path). |
| Device database | `schemaVersion: 2` | note, devices[4], identificationNote, identificationRecords[495], boardProfiles[4] | Identification ≠ support; board profiles `controllable:false`. |
| Any persisted document | — | — | `MaxDocumentBytes = 1 MiB`; atomic write (temp + replace), `.bak` backup before migration, bounded quarantine retention, restore-from-backup. |

Schema inspection (`PersistenceSchema.Inspect`): Current /
LegacyMigrate / FuturePreserve / Corrupt; missing version = legacy;
wrongly-typed version = corrupt. Migration never destroys the original
before a backup exists.

## 11. Engine contract

Transport: flat line-JSON on stdin/stdout, one command at a time, no
id/payload envelope. Commands sent by the UI layer:

| Command | Purpose | Gate |
|---|---|---|
| `detect` | Controller, headers, drivers, devices, board profiles, adapters, effects, firmware, safeMode | read-only |
| `apply` | Effect/colour/brightness/speed/channels + advanced colour fields | ChannelWrite + EffectWrite + ColourEngineValues |
| `custom-apply` | Custom gradient stops | ChannelWrite + GradientWrite |
| `restore` | Deselect → firmware rainbow; returns `restoredChannels` | ChannelWrite |
| `driver-apply` | EXPERIMENTAL/VERIFIED driver zone, `ownerPresentConfirmed` + `experimentalOptIn` | DriverWrite (both confirmations) |
| `set-led-count` | LEDs per ARGB header, 1..min(maxLeds,120) | LedCountWrite |
| `profile-list/save/load/apply/delete` | Engine profile store; load returns colours for look mirror | ProfileName (+ ChannelWrite on apply) |
| `version` / diagnostics commands | Engine/firmware info, diagnostic rows | read-only |

Reply fields trusted only after validation: `ok`, `appliedChannels`,
`skippedChannels`, `restoredChannels`, `controllableChannels`,
`safeMode`, `halted`, error text. `ok` alone is never success.

---

## 12. Build / release / install / test instructions

Build (Windows only; NOT VERIFIED from Linux):

```powershell
dotnet publish NRGB.WinUI.csproj -c Release -r win-x64 --self-contained true
```

Requires Visual Studio 2022 Windows App SDK workload or .NET 8 SDK on
Windows. Publish folder: `NRGB.exe`, `neuro-engine.exe`,
`device-database.json`, `Assets/icon.ico`, fonts + licences, Windows App
SDK support files (self-contained, unpackaged). Keep engine + database
beside `NRGB.exe`. Expected folder size roughly 50–80 MB (estimate from
README; NOT MEASURED — no publish has been produced in this audit).

Install: no installer exists (MISSING). Current release form is the
source package `NRGB-NATIVE-COMPLETE.zip` with `RELEASE-MANIFEST.txt`
(SHA-256 + size per file), or a self-contained publish folder copied as
a whole. Uninstall = delete the folder; settings live in the app data
folder (`settings.json`, `last-look.json`, `diagnostics.log`).

Tests (Linux contract checks; do not compile/run WinUI):

```bash
python3 tests/run_tests.py    # integration + UI regression + contracts
python3 tools/validate.py     # XAML/XML, version, protocol, safety checks
python3 tools/make_mocks.py   # regenerate MOCK PNGs (docs/mocks/)
```

Windows: `tests/windows-clean-install-check.ps1` (publish-folder,
first-start, shutdown, second-start) — written, NOT VERIFIED, never run.

Mocks regenerated by this slice with `tools/make_mocks.py`
(50.1 s wall on this machine, measured): splash 1920×1200, home
1920×1806, sync-center 1920×1086, lighting-studio 1920×3036,
compatibility 1920×2697, driver-confirm 1920×3015, settings 1920×1980,
about 1920×2194, splash-error 1920×1200, home-disabled 1920×1774.
Every PNG carries a "MOCK · render, not a screenshot" pill. The script
also copies each PNG to `~/workspace/your_files/NRGB-WinUI-<Page>.png`
when that folder exists (documented script behaviour; copies were
written). Mocks are approximations from the Electron design tokens;
concurrent code slices may change UI after this audit — regenerate
before any visual claim.

## 13. Limitations / blockers / doc map

NOT VERIFIED / BLOCKED list (complete for v0.1):

- Windows compile of the WinUI project — NOT VERIFIED (no Windows SDK here).
- First run, splash timing, navigation, tray, startup-at-login,
  minimise-to-tray, sleep-off, auto-profile, low-CPU preview — NOT VERIFIED.
- Real-light Apply from WinUI on owner ASUS `0B05:19AF` — NOT VERIFIED
  (static/breathing verified via Electron/engine; WinUI shell unrun).
- Third ARGB header, streamed-effect smoothness — NOT VERIFIED.
- Every EXPERIMENTAL family — NOT VERIFIED per device; confirmation-gated.
- Pixel-perfect Electron match, animation smoothness/frame rate — NOT
  VERIFIED; pixel diff BLOCKED (no Electron screenshots/capture).
- Responsive/DPI behaviour — NOT VERIFIED (see §15).
- Performance on Windows (CPU/RAM/startup/apply latency) — NOT MEASURED
  (see §16).
- Clean install / second start on a real PC — NOT VERIFIED (script unrun).
- Update download/install — MISSING (check only).
- Installer — MISSING.
- RAM/GPU/firmware/fan/peripheral writes — BLOCKED by design.
- MS68 / Model O / Colorful / HP OMEN keyboard — PENDING CAPTURE, zero writes.
- Localisation beyond English — PARTIAL (table + fallback only).
- Illumination Output — UI ONLY (disabled, no capability claimed).

Existing docs (not overwritten by this slice): `DEPENDENCY-LICENSE-AUDIT`,
`HARDWARE-MATRIX`, `NRGB-ELECTRON-NATIVE-VISUAL-COMPARISON`,
`NRGB-NATIVE-ASSET-MANIFEST`, `NRGB-NATIVE-COMPLETION-REPORT`,
`NRGB-NATIVE-INTERACTION-PARITY`, `NRGB-NATIVE-VISUAL-IDENTITY-SPEC`,
`PRODUCTION-READINESS`, `REPLICA-EFFECTS-2026-12-15`,
`REPLICA-PASS2/3/4-2026-12-15`, `REPLICA-PASS3-AUDIT`,
`TEST-REPORT-2026-12-14`. Note: some Pass 2/3 docs record a historical
"no version number" rule; the current boundary for this audit is Native
version 0.1, and the UI/csproj carry 0.1. Those docs were left untouched
as historical record.

## 14. Control-by-control interaction inventory

Every XAML-declared handler (45 distinct, snapshot) is defined in
code-behind (checked mechanically; 0 missing). Dynamic controls
(zone rows, driver rows, confirmation checkboxes, profile rows, swatch/
stop editors) are built in code-behind/`PageHelpers` and wire the same
service paths. 84 `AutomationProperties.Name` attributes across XAML
(snapshot).

| Surface | Controls → handler | Effect |
|---|---|---|
| Shell | NavHome/Sync/Studio/Compat/Settings/About + TopNav* → `Nav_Click`; PowerPill → `PowerPill_Click`; GlobalBannerDismiss/Retry | Navigate (no command on navigation); power off/on apply; banner dismiss / retry detect |
| Splash | RetryButton → `Retry_Click` | Re-run boot/detect |
| Home | Motherboard/Argb switches → `*_Toggled`; RamSwitch disabled; PeripheralsHeader → expand; PeripheralsSyncSwitch; EffectBox → selection; SwatchPanel/CustomColourButton; BrightnessSlider; ApplyButton; StudioShortcutButton; zone switch rows (dynamic) | Select/deselect channels (immediate apply/restore), preview update, gated Apply with confirmed-channels message |
| Sync Center | SelectAllButton; Motherboard/Argb switches; Ram/Peripherals switches disabled; SaveProfile/DeleteProfile; Brightness/Speed sliders (master) | Bulk select, profile save/delete via engine, master look apply path |
| Lighting Studio | Preset/Custom tabs; EffectButton + flyout list; swatches; gradient preset bars, stop editors, AddStop; Brightness/Speed/Hue/Saturation/Lightness sliders; Illumination slider disabled; saturation presets; ResetColour; HexBox + numeric R/G/B/HSV/HSL/OKLCH; Favourite heart; history/favourites/saved-gradient panels; SaveGradient; Gamma/gain sliders; Warm/Neutral/Cool; Apply + message dismiss | Preview maths live; Apply gated; favourites/history/gradients persisted locally |
| Compatibility | CatalogueToggle (+chevron); RunDiagnostics; ReleaseOwnership; dynamic driver rows, zone picker, two confirmation checkboxes, driver Apply | Catalogue expand/collapse (entries never enabled); diagnostics rows; ownership release request; EXPERIMENTAL apply only with both confirmations |
| Settings | Startup/Minimise/Restore/LowCpu/SleepOff/AutoProfile toggles; ProfileNameBox + SaveCurrent/RefreshProfiles; dynamic profile rows; peripheral rows (no switch); LedsBox + SaveSetup; RunDiagnostics/CheckAgain | Persist + runtime services; profile mirror; LED-count setup gated; diagnostics |
| About | CheckUpdatesButton; HelpCard (static text) | GitHub releases check + message; no install |

Disabled-by-design controls: Home RAM switch, Home peripherals sync
switch (XAML-disabled instance), Sync RAM + Peripherals switches,
Studio Illumination slider. Non-authorised rows do not look tappable
(earlier pass); final affordance check NOT VERIFIED on Windows.

## 15. Responsive / DPI audit — BLOCKED / NOT VERIFIED

Source evidence only; nothing here was tested at any size or scaling.

- Present in source: narrow-window top pill nav alongside sidebar
  (`MainWindow.xaml` TopNav*), `SizeChanged` handlers in MainWindow/
  Home/Sync/Settings/LoadingScreen, `ActualWidth`-driven layout in
  Home/Studio/controls, `MaxWidth` content caps on pages, minimum
  window size (README/layout pass), scroll viewers on pages.
- Absent: `AdaptiveTrigger` (0 uses), `RasterizationScale` handling
  (0 uses); DPI appears only as `LifecycleEvent.DpiChanged` policy
  (display-only, no redetect) — no per-monitor DPI code in the UI layer
  beyond WinUI defaults.
- NOT VERIFIED: behaviour at 100/125/150/200% scaling, narrow/short
  windows, sidebar↔pill breakpoint, text truncation/overlap, touch
  targets, multi-monitor move. BLOCKED on a Windows run; never claim
  responsive/DPI tested from this audit.

## 16. Performance audit (measured only)

Measured on this Linux machine during this slice (contract tooling,
not the Windows app):

| Measurement | Result |
|---|---|
| `tests/run_tests.py` wall time | ~0.3–1.0 s per run (603 checks at audit start) |
| `tools/validate.py` | 0 failures; sub-second |
| `tools/make_mocks.py` full regeneration (10 PNGs) | 50.1 s wall (41.4 s user, 6.5 s sys) |
| Tree size | 10,785,194 B / 86 files at audit start; engine 2,102,272 B; database 510,922 B; fonts 2,093,104 B total |
| Source size | ~24,700 lines across `.cs/.xaml/.py/.md` (snapshot) |

NOT MEASURED (no Windows build): app startup time, memory, CPU (incl.
Low CPU mode effect), preview frame rate, apply latency, engine detect
time, publish folder size. Timer/animation inventory from source:
`CompositionTarget.Rendering` in LoadingScreen/LedStrip/SidebarPreview;
timers in LoadingScreen/SyncCenter/SettingsStore (auto-profile poll);
no `DispatcherTimer` in Services; engine client read loop is the only
`while (true)`. No polling/redraw loop was added by this slice. Any
smoothness or resource claim before owner-PC measurement would be
invented — none is made.

## 17. Cleanup audit (candidates listed, nothing deleted)

- Temp/backup/debug files: none (`.tmp/.bak/.orig` — 0 files).
- Exact duplicate files: none (SHA-256 over all 86 files).
- Secrets: no private-key material, no `password=`/`api_key` assignments
  in tree text; the single `secret`-pattern hit is redaction code in
  `DiagnosticsLog`. URLs: XAML namespace URIs, font licence links, and
  the About update-check GitHub API endpoint only.
- Debug leftovers: no `Debug.Write`/`Console.Write` in C#.
  `TODO/FIXME` hits are only in tests/docs discussing the checks
  themselves.
- Broken references: 0 missing static/theme resources, 0 missing
  dynamic literal resource keys, 0 undefined XAML handlers (snapshot;
  re-check after concurrent slices land).
- Candidates for owner decision (NOT deleted by this slice):
  1. Historical replica/pass docs (14 docs, ~204 KB) — keep as record
     or archive; some record superseded version rules (see §13).
  2. `InterVariable-Italic.ttf` (910 KB) — used for logo italic; keep
     unless logo treatment changes.
  3. Mock PNGs in `docs/mocks/` (~4.4 MB) + `your_files` copies —
     regenerate or prune after integration; they go stale when UI changes.
  4. `RELEASE-MANIFEST.txt` hashes go stale on every concurrent edit —
     regenerate at packaging time, not per slice.
- No code or asset was deleted, renamed or moved by this slice.

## 18. Tests expanded by this slice

`tests/run_tests.py` gained `test_ultimate_slice4_audit()` (group
`slice4-audit`), additive only — no existing check weakened or removed.
Coverage added where gaps existed: state truth (phases, selected vs
applied, visibility derivation), colour-engine surface + generated
palettes, effect registry completeness + gradient bounds + custom-name
honesty + profile fallback, profiles/settings/migration/persistence
schemas + atomic recovery, safety absolutes (disabled-write constants,
channel/driver gates, oversize refusal, range refusal, profile-name
gate), capability labels + catalogue-never-enabled, engine contract
(command set, appliedChannels intersection, partial ≠ success,
controller surface, rollback/restore, bounded client), error/lifecycle/
restart/accessibility policy, path/update/diagnostics/localisation/tray
contracts, UI contracts (resource resolution incl. dynamic literal
keys, handler definitions, automation names, disabled illumination,
icon count/uniqueness, no glyph-font element), assets/fonts/licences,
cleanup invariants (no secrets/debug/temp), mock generator labelling +
all 10 mock pages, and this audit document's presence + status
vocabulary. These are Linux contract checks: they pin source invariants
and never claim Windows compile, run, or hardware verification.
