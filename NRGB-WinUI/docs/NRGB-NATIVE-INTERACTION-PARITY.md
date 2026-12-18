# N/RGB Native — Interaction Parity Audit (Electron vs Native WinUI)

GPL-3.0 · © Dawood Musa

- **Date / snapshot:** 2026-12-15 16:57 PKT (11:57 UTC). Read-only audit; no code was edited.
  Concurrent workers were editing `~/workspace/NRGB-WinUI/` during the audit
  (e.g. `Models/LightingTruth.cs` appeared mid-audit and is included; new docs
  appeared in `docs/`). Line numbers are the snapshot read; re-check before acting.
- **Electron (reference, READ ONLY):** `~/workspace/nrgb-electron/project/`
  (renderer `components/nrgb/`, `lib/`, main process `electron/main.js`) and
  `~/workspace/argb-app-v1.1/` (backend source tree; not re-audited line by line —
  interaction behaviour is defined by the Electron app above).
  Below, `E:` = `nrgb-electron/project/`.
- **Native:** `~/workspace/NRGB-WinUI/` (below, `N:`).
- **Method:** every interactive control found by grepping handlers
  (`onClick/onChange/disabled`, XAML `Click=/Toggled=/ValueChanged=` plus
  code-created controls and `PointerPressed` rows) was traced to its handler,
  backend call, error path and persistence. Status is judged on the Native side
  against Electron behaviour:
  **IMPLEMENTED** (same purpose, enabled logic, backend action, error behaviour,
  persistence) · **PARTIAL** (works, behaviour differs) · **UI ONLY** (visual
  state only, no real action where Electron has one, or Native-only extra) ·
  **MISSING** (Electron control absent in Native) · **DEAD** (present, does
  nothing / unreachable) · **FAKE-RISK** (can claim success/state the backend
  never confirmed, or label promises behaviour the code does not do).
- **ZERO version rule:** Native must carry no version number. See §11 — no
  displayed/branded version found; `0.0.0.0` assembly version only.

## 0. Headline verdict

Native is **not yet at interaction parity**. The core lighting loop
(select → immediate apply → confirmed-only "Synced", deselect → restore,
power off/on, profiles, drivers, diagnostics) is genuinely wired to the
engine in both apps — this is not a mock. But Native diverges in ways a user
will feel, and several Native labels promise behaviour the code does not do:

1. **Compile break in the snapshot:** `N:Pages/PageHelpers.cs:641` declares
   `ProfileProfileMirrorPath` but lines 649/651/665/666 use `ProfileMirrorPath`
   (undefined). As read, Native does not compile. (Concurrent edit; may already
   be fixed by the time this is read — verify first.)
2. **FAKE-RISK labels:** "Minimise to tray — Closing the window keeps N/RGB in
   the system tray" (only *minimise* hides; close exits), "Turn lights off on
   sleep … back on at wake" (no resume handler exists), "Launch at startup —
   Start N/RGB minimised" (Run entry has no hidden/minimised flag, window
   shows), "Auto-profile switching — Re-apply the automatic last profile when
   devices are detected again" (implementation actually polls the foreground
   app name and applies a profile of that name). Details §7, §10.
3. **"Synced" can go stale in Native:** changing draft effect/colour/sliders
   never clears `Applied` (Electron clears it on any applied-lighting patch,
   `E:components/nrgb/app-shell.tsx:534-548`), so zone/device/sidebar "Synced"
   labels survive edits that were never applied. The confirmed snapshot also
   omits gradient stops and all colour-engine values
   (`N:Models/AppState.cs:139-141`), so `PreviewSynced` can be true after
   hue/saturation/gamma/stop changes. §9.
4. **Extra Native-only controls** Electron does not have (Sync profiles +
   master sliders, Settings Device-setup/Diagnostics cards, Minimise-to-tray,
   Auto-profile, About Help button/Publisher/Licence, duplicate Studio
   brightness). Extra is not parity; each needs Dawood's keep/remove decision.
5. **Missing Electron controls:** Home "Lighting Studio" shortcut + custom
   colour picker, Studio numeric RGB/HSV/HSL/OKLCH fields, per-header
   backend LED-count write, per-peripheral LampArray/SDK "Apply colour",
   draft persistence, window-bounds persistence, single-instance lock,
   hidden startup. §3–§8, §10.
6. **Defaults differ:** Electron all four settings default OFF
   (`E:lib/nrgb-backend.ts:174-179`); Native Restore defaults ON and
   Minimise-to-tray defaults ON (`N:Services/SettingsStore.cs:12-17`).

---

## 1. Shell: navigation, header, banner, sidebar status

Initial state both: Home/Dashboard, lighting enabled, Rainbow, colour
`#A020F0`, brightness 100, speed 50, hue 0, saturation/lightness 50,
gamma/gains 100, gradient `#A020F0 → #00E5FF`
(`E:lib/nrgb-data.ts:166-181`, `N:Models/AppState.cs:145-163`). IMPLEMENTED.

| Control | Electron: purpose / initial / enabled / interaction / backend / error / persistence | Native | Status |
|---|---|---|---|
| Nav ×6 (Dashboard, Sync Center, Lighting Studio, Compatibility, Settings, About) | Sidebar buttons, active = current page, always enabled, click switches page (state kept in shell), no backend, no persistence (`E:components/nrgb/sidebar.tsx:45-62`, `app-shell.tsx:80`) | Sidebar + narrow-window top pill nav (<900px), same six, `MainFrame.Navigate` creates a **new page instance every navigation** (`N:MainWindow.xaml.cs:281-320,373-378`; breakpoint `162-174`) | PARTIAL — page-local state (expanded hub, catalogue open, driver confirm, scroll, Studio dismissed message/applied-stops memory) resets on every navigation in Native; Electron keeps component state while mounted per page render and shell state always |
| Mobile/top nav | Pills under header below `lg` (`E:sidebar.tsx:88-118`) | Top pills below 900px (`N:MainWindow.xaml:171-207`) | IMPLEMENTED (breakpoint differs) |
| Power pill "Lighting enabled/disabled" (every page header) | Click toggles master power; disabled while `powerBusy \|\| applying`; OFF sends real `effect:'off'` payload to union of selected+applied+last-applied+controllable channels; optimistic flip **rolls back** on failure/partial; ON re-applies last backend-confirmed payload (or draft if changed while off); no persistence except via "last" profile on apply (`E:app-shell.tsx:676-822`, `page-header.tsx:34-51`) | Click toggles; disabled only while `PowerBusy` (**not** while Applying — handler itself returns if applying, `N:Services/AppController.cs:199-202`, so click is silently ignored); OFF channels = selected∩authorised, else all authorised (**applied-but-deselected channels are not switched off**); flip only after engine confirms OFF; ON applies **current draft** to selected/authorised, not last-confirmed; if apply yields no snapshot, flips back off (`AppController.cs:199-245`) | PARTIAL + FAKE-RISK (deselected-but-lit channel stays lit while pill says disabled; ON can light a never-confirmed draft) |
| Global banner dismiss (×) | Only for user notices; persistent safe-mode/controller banners have no dismiss (`E:app-shell.tsx:1040-1078,1289-1298`) | Dismiss hidden only when title is exactly "Safe mode is on"/"Controller not detected" (`N:MainWindow.xaml.cs:212-230,275-279`) | IMPLEMENTED (title-string coupling is fragile) |
| Global banner "Retry detection" | Re-runs detect, **preserves** selection/applied filtered to still-controllable channels; disabled while detecting (`E:app-shell.tsx:200-241,1003-1006,1299-1310`) | `BootAsync()` **resets** selection to all controllable, clears Applied/Snapshot/Truth, clears last-apply message (`N:Services/AppController.cs:14-42`); button never disabled during the retry | PARTIAL — retry destroys confirmed-state bookkeeping while hardware may still be lit; double-click queues two detects (engine serialises, §10) |
| Sidebar preview + "N of M synced" | Draft preview strip, synced = selected∩applied count, version + "ASUS only" (`E:sidebar.tsx:69-82`) | Draft preview strip, synced = applied∩controllable, "ASUS only", **no version** (ZERO rule) (`N:MainWindow.xaml.cs:192-207`) | PARTIAL — count semantics differ; Native count inherits stale-Applied problem (§9); version omission is correct per ZERO rule |
| Window minimise/maximise/close | Native frame buttons; bounds saved/restored (760–work-area clamp, min 980×640); single-instance lock, second launch focuses window; `--hidden` startup stays hidden; close quits, backend stopped (`E:electron/main.js:43,854-1001`) | Fixed 1280×800, min 720×520, **no bounds persistence, no single-instance lock (NOT FOUND), no hidden-start handling**; close disposes engine; minimise hides to tray if that setting is on (§8) (`N:MainWindow.xaml.cs:45-99`, `N:App.xaml.cs:17-29`) | PARTIAL / MISSING (bounds, single-instance, hidden start) |

## 2. Splash / boot

| Control | Electron | Native | Status |
|---|---|---|---|
| Splash (logo, rainbow wave, bold LOADING, status line) | Shown until settings + detect resolve **and** 3.5 s minimum from first paint, then 500 ms fade; statuses "Initializing Neuro Engine → Detecting hardware → Preparing dashboard" (`E:app-shell.tsx:97-109,243-348`, `lib/splash-timing.ts:14-15`) | Polls `App.State.Detect` every 200 ms; 3.5 s minimum from construction, 500 ms fade; statuses only "Detecting hardware / Preparing dashboard" (no "Initializing Neuro Engine" state — poll starts at Detecting) (`N:Views/LoadingScreen.xaml.cs:66-165`) | PARTIAL |
| Splash error + Retry | Boot exception (settings/detect throw) shows error immediately, Retry re-runs whole boot incl. settings + restore (`E:app-shell.tsx:289-348,1225-1242`, `splash-screen.tsx:287-292`) | Error only when `BackendUnavailable`; absent controller/safe-mode complete boot to dashboard banner; Retry clears Detect and re-runs `BootAsync` only — **restore-last-look is not re-attempted after a splash retry** (restore runs once from `MainWindow` boot and once from SettingsStore watcher, both may have already passed) (`N:Views/LoadingScreen.xaml.cs:107-185`, `N:MainWindow.xaml.cs:101-105`) | PARTIAL |
| Boot sequence | Settings load → detect (select all controllable) → restore "last" profile once if Restore on and user hasn't touched anything (`E:app-shell.tsx:289-480`) | `BootAsync` (detect, select all controllable) → `RestoreLastLookAsync`; **plus** SettingsStore's own one-time restore watcher can fire the same restore (`N:Services/SettingsStore.cs:325-368`) — two callers, no shared guard flag between them (`_restoreAttempted` only guards the watcher) | PARTIAL — possible double restore apply at startup |
| Draft restore on open | Unapplied draft lighting + selection restored from `localStorage 'nrgb-draft-state'` before detect (`E:app-shell.tsx:136-165`) | NOT FOUND — only last **confirmed** look persists (`last-look.json`); unapplied draft is lost on close | MISSING |

## 3. Dashboard (Home)

Electron composition: LED preview, device cards (Motherboard / ARGB Headers /
RAM) + expandable Peripherals hub, Quick lighting, Device Zones
(`E:app-shell.tsx:1118-1145`). Native mirrors the layout
(`N:Pages/HomePage.xaml`, 427 lines).

| Control | Electron | Native | Status |
|---|---|---|---|
| LED preview strip + caption | Draft animation; Low-CPU steps to ~15 fps; caption Preview/Synced/N selected; paused when lighting off (`E:components/nrgb/led-preview.tsx`, `app-shell.tsx:1079-1085`) | Same intent; Low-CPU cap in control (`N:Controls/LedStripControl.xaml.cs:178-195`); caption from `PreviewSynced` | PARTIAL — caption truth weaker (§9) |
| Motherboard card click + switch | Enabled iff device supported (controllable channels exist); toggle selects/deselects its channels; **select applies immediately** with current draft (queued if an apply is in flight), deselect restores previous lighting, failure rolls selection back + banner (`E:device-cards.tsx:42-72`, `app-shell.tsx:564-660`) | Card click flips switch; switch enabled iff motherboard channels exist; select → `SelectChannelsAsync` (immediate apply), deselect → restore; **select during an in-flight apply is not queued and not rolled back** — `ApplyAsync` returns silently (`N:Services/AppController.cs:44-47,153-166`), switch stays ON, zone never lit, no message | PARTIAL + FAKE-RISK (silent no-op select) |
| ARGB Headers card click + switch | As above, header channels | As above (`N:Pages/HomePage.xaml.cs:267-288,733-743`) | PARTIAL (same queue gap) |
| RAM card + switch | Detected-only, switch disabled, click does nothing, honest subtitle | Switch always disabled/off, card click explicitly no-op (`N:Pages/HomePage.xaml.cs:35-38,291-316`) | IMPLEMENTED |
| Peripherals hub header (expand/collapse) | Button toggles list; trio tiles show detected categories; sync chip only when controllable (`E:peripheral-hub.tsx:119-188`) | Header pointer-press toggles; same chip logic (`N:Pages/HomePage.xaml.cs:380-467,745-749`) | IMPLEMENTED (pointer-only: no keyboard focus/Enter path found in Native — accessibility PARTIAL) |
| Hub "Sync with master effect" switch | Enabled iff grouped `peripherals` channel controllable; toggles that channel (immediate apply/restore) (`E:peripheral-hub.tsx:220-225`) | Same (`N:Pages/HomePage.xaml.cs:451-459,751-761`) | IMPLEMENTED |
| Hub per-device "Apply colour" | Enabled if device `controllable` **or** has LampArray/SDK path; SDK/LampArray path sends per-device static colour+brightness via `peripheral-apply`, success only on backend confirmation, refused with notice while lighting off; grouped-controllable-only path opens Studio with channel selected (`E:peripheral-hub.tsx:272-306`, `app-shell.tsx:594-660`) | Enabled iff grouped channel controllable; click selects grouped channel (immediate apply of **current effect to all selected**) or applies current draft to **all selected channels** — not per-device, not static colour, no LampArray/SDK command, no lighting-off guard message (`N:Pages/HomePage.xaml.cs:668-713`) | PARTIAL + FAKE-RISK (button labelled per-device "Apply colour" actually re-applies master draft everywhere); LampArray/SDK path MISSING |
| Quick lighting: "Lighting Studio" shortcut button | Opens Studio page (`E:quick-lighting.tsx:48-56`) | NOT FOUND on Home | MISSING |
| Quick effect dropdown | Effects not offered by engine are **disabled** in the list; picking sets effect + preset mode, draft only (`E:effect-select.tsx:96-117`, `quick-lighting.tsx:63-70`) | Preview-only effects are **selectable** (labelled "· preview only", dimmed); picking one sets draft, Apply then disabled with explanation (`N:Pages/HomePage.xaml.cs:84-105,319-347,763-770`) | PARTIAL — deliberate-looking divergence; also inconsistent with Native Studio, where the same items are disabled (`N:Pages/LightingStudioPage.xaml.cs:154-160,595-610`) |
| Quick colour swatches (×8) | Shown only for picked-colour effects; effective (colour-engine-transformed) fill; click sets draft colour (`E:quick-lighting.tsx:72-96`, `lib/nrgb-data.ts:234-250`) | Shown for everything except Rainbow/Spectrum — **including gradient effects**, where Electron hides them; click sets colour and clears CustomMode (`N:Pages/HomePage.xaml.cs:319-328`, `N:Pages/PageHelpers.cs:264-315`) | PARTIAL |
| Quick custom colour picker + effective hex | Native colour input + effective hex readout (`E:quick-lighting.tsx:97-118`) | NOT FOUND on Home (hex only, no picker; Studio has picker) | MISSING |
| Quick brightness slider 0–100 | Draft only, label "Brightness (software)", % readout (`E:quick-lighting.tsx:120-146`) | Draft only, label "Brightness", % readout (`N:Pages/HomePage.xaml:354-387`, `HomePage.xaml.cs:772-779`) | IMPLEMENTED (label differs) |
| Quick Apply button | Enabled iff lighting on, not applying, ≥1 selected; label cycles Applying…/result message (3.5 s)/Select a device first/Lighting is disabled/Apply to devices; backend apply/custom-apply; partial/skipped handled; success also saves "last" profile (`E:quick-lighting.tsx:148-170`, `app-shell.tsx:824-1001`) | Enabled iff not applying and effect not preview-only — **enabled with 0 selected and while lighting off** (click then produces banner / applies while off? `ApplyAsync` has no lighting-enabled check, `N:Services/AppController.cs:44-152`); label Apply/Applying… only; result message under button, never auto-clears; no "last" profile save (last-look JSON instead) | PARTIAL + FAKE-RISK (Apply while "Lighting disabled" can light zones while pill says disabled) |
| Device Zones rows (per header) | Row button toggles zone channels (immediate apply/restore); status Synced/Selected/Off/Not verified; non-controllable rows inert (`E:device-zones.tsx:55-82`) | Row pointer-press flips a real ToggleSwitch (extra control vs Electron); same select/restore path; status logic mirrors (`N:Pages/PageHelpers.cs:338-575`) | PARTIAL (queue gap as cards; keyboard path only via switch) |
| Zone LED-count input (ARGB rows) | Per-header input, default = configured/max LEDs; on blur validates 1..max and sends **`set-led-count` to backend for that channel**, success message + re-detect, failure banner (`E:device-zones.tsx:83-105`, `app-shell.tsx:1108-1125`) | Input edits the **global** `LedsPerHeader` setting (same value on every row), persisted locally, **no backend command, no re-detect, no success/failure message** (invalid input silently reverts) (`N:Pages/PageHelpers.cs:455-527`) | PARTIAL + FAKE-RISK (looks per-header, is global; hardware never told) |
| Zone LED-limit info (i) button | Hover/focus/click toggles "Maximum N LEDs on this header" tooltip (`E:device-zones.tsx:106-138`) | Button with tooltip only, **no Click handler** — click does nothing (`N:Pages/PageHelpers.cs:509-527`) | DEAD (click); hover tooltip works |

## 4. Sync Center

Electron Sync is deliberately minimal: device list + "Select all supported"
only (`E:components/nrgb/secondary-pages.tsx:38-108`). Native adds Profiles
and Master-effect cards that Electron does not have on this page.

| Control | Electron | Native | Status |
|---|---|---|---|
| Select all supported | Enabled iff ≥1 supported and not all selected; selects all controllable (immediate apply of newly added) (`E:secondary-pages.tsx:45-70`) | Same enabled logic incl. help text; channels = motherboard+ARGB (+peripherals if switch enabled) (`N:Pages/SyncCenterPage.xaml.cs:195-211,332-341`) | IMPLEMENTED (queue gap §3 applies) |
| Device switches ×4 (Motherboard/ARGB/RAM/Peripherals) | One row per detected device from hardware view; switch disabled if unsupported; toggle = select/deselect with immediate apply/restore (`E:secondary-pages.tsx:71-105`) | Four fixed rows; RAM always disabled; Peripherals switch only when every present peripheral reports "verified" **and** grouped channel authorised — stricter than Electron's supported flag, so a controllable grouped channel can show disabled here while Home hub enables it (Home uses channel-only check, `N:Pages/PageHelpers.cs:223-226` vs `SyncCenterPage.xaml.cs:166-193`) | PARTIAL (inconsistent controllable definition across Native pages) |
| Profiles card: row click (select), per-row Apply | NOT FOUND on Sync (profiles live in Settings) | Row click selects profile (visual only); Apply sends `profile-apply` **with currently selected channels**, sets Applied from confirmation, restores look from local mirror if present, else banner "look not restored"; **Snapshot/Truth not updated** (`N:Pages/SyncCenterPage.xaml.cs:260-330,548-587`) | UI ONLY extra + FAKE-RISK (Applied set without snapshot → preview caption/synced logic disagree; §9) |
| Save profile button → dialog (name, Save/Cancel, overwrite confirm) | NOT FOUND on Sync | ContentDialog, name validation (≤40 chars, no `<>:"/\|?*`), overwrite confirm, refuses preview-only effect, saves via engine + mirror (`N:Pages/SyncCenterPage.xaml.cs:465-546`) | UI ONLY extra (real backend action; note Settings save allows 80-char names, Sync 40 — inconsistent) |
| Delete profile button | NOT FOUND on Sync | Enabled iff a profile row selected; two-click confirm; engine delete + mirror removal (`N:Pages/SyncCenterPage.xaml.cs:589-616`) | UI ONLY extra |
| Master effect strip + "N of M synced" | NOT FOUND on Sync | Draft strip + applied∩controllable count (`N:Pages/SyncCenterPage.xaml.cs:220-232`) | UI ONLY extra |
| Master Brightness / Speed sliders | NOT FOUND on Sync (draft sliders live Home/Studio; no auto-apply anywhere in Electron) | Draft sliders + **400 ms debounce auto-apply to currently-synced channels**; silently does nothing if none synced / lighting off / applying (`N:Pages/SyncCenterPage.xaml.cs:410-463`) | UI ONLY extra + FAKE-RISK (only auto-apply surface in either app; silent no-op when nothing synced; speed slider shown even for Static/Custom where Studio hides it) |

## 5. Lighting Studio

Electron: tabs, effect dropdown, gradient editor **or** swatches, brightness,
speed (animated only), Advanced Colour Engine panel, Apply
(`E:components/nrgb/lighting-studio.tsx`, `colour-engine-panel.tsx`).
Native: two-column Effects + Advanced Colour (`N:Pages/LightingStudioPage.xaml`).

| Control | Electron | Native | Status |
|---|---|---|---|
| Tabs Preset effect / Custom gradient | Draft mode switch; visibility matrix per effect (`E:lighting-studio.tsx:139-180`) | Same (`N:Pages/LightingStudioPage.xaml.cs:585-593,134-150`) | IMPLEMENTED |
| Effect dropdown | Unavailable effects disabled; draft only | Items disabled when engine doesn't offer them; handler also refuses (`LightingStudioPage.xaml.cs:154-165,595-610`) | IMPLEMENTED (but see Home divergence §3) |
| Gradient stops: picker per stop, remove (min 2), Add stop (max 8), count | Colour input per stop, effective-colour display (`E:lighting-studio.tsx:182-262`) | ColorPicker flyout per stop, remove/add with same limits (`LightingStudioPage.xaml.cs:683-702,1106-1260`) | IMPLEMENTED |
| Gradient presets ×4 (Purple Haze/Ocean/Sunset/Forest) | Replace stops, mode unchanged (`E:lighting-studio.tsx:243-262`) | Replace stops **and force Custom mode** if current effect isn't gradient-driven (`LightingStudioPage.xaml.cs:657-681`) | PARTIAL |
| Swatches ×8 + custom picker + effective hex | Picked-colour effects only (`E:lighting-studio.tsx:263-317`) | Same visibility via `ShowSwatches`; custom picker flyout updates draft live, history on close (`LightingStudioPage.xaml.cs:855-962`) | IMPLEMENTED |
| "This effect generates its own colours" note | Rainbow/Spectrum (`E:lighting-studio.tsx:318-322`) | Same (`AppState.cs:228-231`) | IMPLEMENTED |
| Brightness slider | One, "Brightness (software)" (`E:lighting-studio.tsx:323-330`) | **Two** synced sliders (Effects column + Advanced column), label "Brightness" (`LightingStudioPage.xaml:159-170,429-440`) | PARTIAL (duplicate control, Electron has one) |
| Speed slider | Animated preset effects only (`E:lighting-studio.tsx:331-338`) | Same visibility (`ShowSpeed`) | IMPLEMENTED |
| Hue 0–360 / Saturation 0–100 / Lightness 0–100 sliders | Draft colour-engine values, sent on Apply, persisted in profiles/last (`E:colour-engine-panel.tsx:243-273`) | Same ranges/defaults (`LightingStudioPage.xaml.cs:611-645`) | IMPLEMENTED (snapshot omission §9) |
| Illumination Output | Disabled slider at 100 with "Not available…" hint (`E:colour-engine-panel.tsx:274-286`) | Static "Not supported by hardware" box, no slider (`LightingStudioPage.xaml:477-492`) | PARTIAL (honest both ways; Native removes the dead slider — arguably better, still a divergence) |
| Saturation presets Muted/Natural/Vivid/Max (30/50/75/100) | Set draft saturation (`E:colour-engine-panel.tsx:288-310`) | Same (`LightingStudioPage.xaml.cs:646-655`) | IMPLEMENTED |
| Reset engine / Reset colour | Resets hue/sat/light/gamma/gains (`E:colour-engine-panel.tsx:311-326`) | Same values, label "Reset colour", full-width at column bottom (`LightingStudioPage.xaml.cs:723-737`) | IMPLEMENTED |
| Colour editor HEX input | Draft text, commit on blur if valid `#RRGGBB`, else revert; commit also records history (`E:colour-engine-panel.tsx:340-356`) | Commit on Enter **or** focus loss, invalid reverts; history recorded (`LightingStudioPage.xaml.cs:739-800`) | IMPLEMENTED |
| Favourite button | **Toggle**: adds/removes current base colour, heart fills when favourited (`E:colour-engine-panel.tsx:357-372`) | "Add current": always inserts **effective** colour, no remove/toggle, no filled state (`LightingStudioPage.xaml.cs:825-837`) | PARTIAL |
| Numeric fields R/G/B, HSV, HSL, OKLCH (12 fields) | Editable, commit converts back to base colour (`E:colour-engine-panel.tsx:374-400`) | Read-only text readouts (Rgb/Hsv/Hsl/Oklch TextBlocks) (`LightingStudioPage.xaml:524-538`) | MISSING (editing); display IMPLEMENTED |
| History swatches (≤12) | Click picks colour; persisted localStorage (`E:colour-engine-panel.tsx:146-180,402-403`) | Click picks; persisted `colour-favourites.json`; also stop-picker picks enter history (Electron: only colour-editor picks) (`LightingStudioPage.xaml.cs:793-845,1198-1200`) | PARTIAL |
| Favourites swatches (≤12) | Click picks base colour as-is (`E:colour-engine-panel.tsx:402-403`) | Click picks **and resets whole colour engine to neutral** (`LightingStudioPage.xaml.cs:803-823`) | PARTIAL |
| Save gradient (palette) + saved palette pills (≤8) | Save stops; click pill replaces stops only (`E:colour-engine-panel.tsx:404-428`) | Save stops; click pill replaces stops **and may force Custom mode** (`LightingStudioPage.xaml.cs:1010-1064`) | PARTIAL |
| Gamma / Red / Green / Blue correction 50–150 | Draft calibration, sent on Apply (`E:colour-engine-panel.tsx:430-446`) | Same (`LightingStudioPage.xaml:615-670`) | IMPLEMENTED |
| White balance Warm/Neutral/Cool | Sets gains 110/100/88, 100/100/100, 90/100/112 (`E:colour-engine-panel.tsx:447-466`) | Same values + active highlight (`LightingStudioPage.xaml.cs:704-721`) | IMPLEMENTED |
| Apply button + message | Enabled iff on/not-applying/selected; label explains disabled reason; result message on button 3.5 s (`E:lighting-studio.tsx:337-366`) | Enabled iff on/not-applying/selected/not-preview-only; label explains reason incl. preview-only; separate message bar with dismiss × (extra), persists until dismissed/changed (`LightingStudioPage.xaml.cs:178-197,559-583,774-789`) | PARTIAL (message lifetime; dismiss extra) |
| Studio message dismiss × | NOT FOUND (message auto-clears) | Dismisses current composed message text; same text won't re-show (`LightingStudioPage.xaml.cs:577-583`) | UI ONLY extra |

## 6. Compatibility

Electron: Detected hardware rows, Lighting drivers card, collapsed
unsupported catalogue, Diagnostics card
(`E:secondary-pages.tsx:400-685`). Native mirrors plus a Safe-Mode banner
with its own Check again button.

| Control | Electron | Native | Status |
|---|---|---|---|
| Detected hardware rows/badges | Dynamic rows from detect (motherboard, headers, RAM, peripherals…), honest badges, empty state (`E:secondary-pages.tsx:424-455`) | Four fixed cells (Motherboard/ARGB/RAM/Peripherals) filled from detect; peripherals cell badge never above DETECTED ONLY even when controllable (`N:Pages/CompatibilityPage.xaml.cs:81-240`) | PARTIAL |
| Safe-mode banner + Check again | No page-local banner/button; global banner + Diagnostics cover it | Banner when SafeMode; Check again = full `BootAsync` reset (§1 retry problem) (`CompatibilityPage.xaml.cs:54-79`) | UI ONLY extra + PARTIAL (destructive re-detect) |
| Driver row select (name button) | Selectable drivers only; highlight (`E:secondary-pages.tsx:268-282`) | Same (`CompatibilityPage.xaml.cs:379-395`) | IMPLEMENTED |
| Driver zone picker (multi-zone drivers) | Select element, draft choice (`E:secondary-pages.tsx:283-302`) | ComboBox, draft choice (`CompatibilityPage.xaml.cs:406-430`) | IMPLEMENTED |
| Driver Apply | Enabled iff canApply and nothing busy; VERIFIED applies directly; EXPERIMENTAL opens confirmation; sends current effect/colour/brightness/speed + LED count from detect (default 60); result message per driver (`E:secondary-pages.tsx:186-241,303-325`) | Same flow; LED count = global setting (§3); effect name from registry, refuses if not offered (`CompatibilityPage.xaml.cs:504-530,618-688` approx.) | IMPLEMENTED (LED-count source differs) |
| EXPERIMENTAL confirmation: owner-present checkbox, opt-in checkbox, Confirm and apply, Cancel | Inline panel; Confirm disabled until both checked; volatile-only wording (`E:secondary-pages.tsx:326-391`) | Inline panel, same gating/wording (`CompatibilityPage.xaml.cs:527-617`); **plus** unused `Views/DriverConfirmationDialog` ContentDialog class that nothing instantiates (`N:Views/DriverConfirmationDialog.xaml.cs:6-24`, grep: no other references) | IMPLEMENTED; dialog class DEAD |
| Unsupported catalogue toggle (board profiles + vendor adapters) | Collapsed by default, count shown, expand lists profiles/adapters with status pills (`E:secondary-pages.tsx:457-568`) | Same, plus Expanded/Collapsed text (`CompatibilityPage.xaml.cs:689-780`) | IMPLEMENTED |
| Run diagnostics | Parallel getStatus/getConflicts/getCapabilities, sections rendered, button disabled+Checking… while running, **no re-detect, no state reset** (`E:secondary-pages.tsx:571-660`) | Sequential diagnostic calls via engine client, same sections (`CompatibilityPage.xaml.cs:849-933`) | IMPLEMENTED |
| Release ownership (two-click confirm) | First click arms + explains, second sends `releaseOwnership`, result message (`E:secondary-pages.tsx:600-645`) | Same two-click; if engine unavailable, honest refusal (`CompatibilityPage.xaml.cs:900-933`) | IMPLEMENTED |

## 7. Settings

Electron: Preferences (4 toggles), Lighting profiles, Mouse & Keyboard
(`E:secondary-pages.tsx:687-692,1000-1105`). Native adds Minimise-to-tray,
Auto-profile, Device setup and Diagnostics cards.

| Control | Electron | Native | Status |
|---|---|---|---|
| Launch at startup | Default OFF; save via main process, `setLoginItemSettings({openAtLogin,args:['--hidden']})`; failure reverts toggle + banner; toggles disabled while saving (`E:secondary-pages.tsx:1014-1032`, `app-shell.tsx:482-502`, `electron/main.js:94-100,643-684`) | Default OFF; HKCU Run value `"<exe>"` **without `--hidden`** — hint says "Start N/RGB minimised when Windows boots" but window will show; verified by registry read-back, failure reverts + message (`N:Services/SettingsStore.cs:143-172`, `Pages/SettingsPage.xaml:33-44`) | PARTIAL + FAKE-RISK (minimised claim) |
| Minimise to tray | NOT FOUND (no tray in Electron) | Default **ON**; hint "Closing the window keeps N/RGB in the system tray" but implementation hides only on **minimise**; close exits (`N:Services/TrayService.cs:254-265`, `Pages/SettingsPage.xaml:54-65`) | UI ONLY extra + FAKE-RISK (closing claim false) |
| Restore last effect | Default OFF; on open re-applies backend "last" profile once, UI state from backend-confirmed channels (`E:app-shell.tsx:348-480`) | Default **ON**; re-applies local `last-look.json` via normal Apply; off-state look sends real power-off (`N:Services/SettingsStore.cs:254-313`) | PARTIAL (default + storage differ; behaviour equivalent when on) |
| Low CPU mode | Default OFF; preview ~15 fps (`E:secondary-pages.tsx:691`, `led-preview.tsx`) | Default OFF; preview controls cap ~66 ms (`N:Controls/LedStripControl.xaml.cs:187-195`, `SidebarPreviewControl.cs:74-76`) | IMPLEMENTED |
| Lights off on sleep / Turn lights off on sleep | Default OFF; suspend: off (last-applied channels, or detect+off if never applied), stream-stop if setting off; **resume re-applies exact payload / restores firmware** (`E:electron/main.js:384-520`) | Default OFF; suspend: `TogglePowerAsync` off with 2 s wait; **no resume handler at all** — hint "back on at wake" does not happen; also TogglePower uses selected/authorised, not last-applied union (`N:Services/SettingsStore.cs:448-497`, `Pages/SettingsPage.xaml:117-128`) | PARTIAL + FAKE-RISK (wake claim false) |
| Auto-profile switching | NOT FOUND | Default OFF; hint says re-apply last profile on re-detect, implementation polls foreground process every 1 s and applies profile named after the app after 1.5 s (`N:Services/SettingsStore.cs:499-573`, `Pages/SettingsPage.xaml:138-149`) | UI ONLY extra + FAKE-RISK (hint ≠ behaviour; also sets Applied/Selected with no snapshot/look update) |
| Toggle save behaviour (all) | Optimistic flip, disabled while saving, revert + banner on failure (`E:app-shell.tsx:482-502`) | Synchronous save, immediate revert-from-disk + inline message on failure; toggles not disabled during save (save is sync) (`N:Pages/SettingsPage.xaml.cs:76-126`) | IMPLEMENTED (equivalent outcome) |
| Device setup: LEDs-per-header NumberBox 1–120 + Save setup | NOT FOUND in Settings (LED count is per-zone on Home, §3) | Saves global setting; message claims "will be used on the next experimental driver apply"; disabled when backend unavailable — although it is only a local setting (`N:Pages/SettingsPage.xaml.cs:128-172`) | UI ONLY extra |
| Diagnostics card: Run diagnostics / Check again | NOT FOUND in Settings (Diagnostics is on Compatibility) | Both buttons run full `BootAsync` re-detect (resetting selection/applied, §1) and print a summary incl. **engine version** (`N:Pages/SettingsPage.xaml.cs:174-235`) | UI ONLY extra + PARTIAL (destructive; engine-version display vs ZERO rule §11) |
| Profile name input (max 80) + Save current + Refresh | Save captures draft+selected; overwrite two-step; refuses no-selection / unavailable effect; busy disables buttons; Enter saves (`E:secondary-pages.tsx:758-918`) | Same, plus local mirror save (`N:Pages/SettingsPage.xaml.cs:352-412`) | IMPLEMENTED |
| Profile row Apply / Delete (two-click) | Apply via backend profile (stored channels), UI/synced state updated from confirmed profile; delete two-click (`E:secondary-pages.tsx:825-873,938-978`, `app-shell.tsx:1010-1045`) | Apply sends **currently selected channels** (not stored), sets Applied, restores look from mirror or leaves draft; **Snapshot/Truth not set**; delete two-click + mirror removal (`N:Pages/SettingsPage.xaml.cs:414-470`) | PARTIAL + FAKE-RISK (§9) |
| Mouse & Keyboard rows + switch | Present peripherals, badge, switch only when controllable, toggles grouped channel (`E:secondary-pages.tsx:1040-1105`) | Rows derived by excluding motherboard/RAM/GPU from device list, category guessed from name, switch only when **all** present peripherals "verified" + channel authorised (`N:Pages/SettingsPage.xaml.cs:472-660`) | PARTIAL (stricter/inconsistent controllable definition) |

## 8. About, dialogs, tray

| Control | Electron | Native | Status |
|---|---|---|---|
| About info rows | Version (backend/app), Support, Controller (firmware or Detected/Not detected) (`E:secondary-pages.tsx:1110-1130`) | Support, Controller (Detected/Not detected, **no firmware**), Publisher "Musa01", Licence "GPL-3.0 · © Dawood Musa"; **no Version row** (ZERO rule) (`N:Pages/AboutPage.xaml:40-95`, `AboutPage.xaml.cs:33-42`) | PARTIAL (firmware MISSING; Publisher/Licence extra; version omission correct) |
| Check for updates | GitHub latest release, compares to current, "You are on the latest version" / "Version X is available"; disabled+Checking… while running (`E:secondary-pages.tsx:1130-1155`, `electron/main.js:827-845`) | GitHub latest release, reports tag only, no comparison (ZERO rule), honest 404/error messages (`N:Pages/AboutPage.xaml.cs:50-110`) | PARTIAL (by ZERO-rule design; user cannot tell if update is newer) |
| Help & troubleshooting button | NOT FOUND (help list is static below) | Scrolls help card into view + 1.2 s border highlight (`N:Pages/AboutPage.xaml.cs:112-120`) | UI ONLY extra (works as labelled) |
| Help list ×6 | Static text (`E:secondary-pages.tsx:1158-1195`) | Same six topics (`N:Pages/AboutPage.xaml:117-188`) | IMPLEMENTED |
| Dialogs overall | No modal dialogs; inline confirmations (driver, delete, overwrite, release) | Inline confirmations **plus** modal ContentDialogs for Sync save-profile/overwrite (§4); dead DriverConfirmationDialog (§6) | PARTIAL |
| Tray icon, double-click Open, right-click Open/Exit | NOT FOUND — Electron has no tray; close quits | Tray icon always added at startup (even if Minimise-to-tray off); double-click restores; menu Open/Exit; minimise hides only if setting on and icon added (`N:Services/TrayService.cs:144-309`) | UI ONLY extra (real behaviour; Exit closes window → engine disposed) |
| Keyboard shortcuts / accelerators | NOT FOUND either side (Enter in profile/hex fields only) | NOT FOUND | — (parity by absence) |

## 9. State-sync analysis (preview vs saved vs requested vs confirmed)

**Electron model.** Draft `lighting`+`selected` (persisted as draft),
`applied` channel list, full `appliedSnapshot` (entire LightingState incl.
stops + colour-engine), `lastAppliedRef` payload, generation counter.
Any draft patch that changes applied lighting clears `applied`
(`E:app-shell.tsx:517-548`, `lib/nrgb-data.ts:266-410`); apply captures
generation, and if the user changed anything mid-apply the result is **not**
marked synced and deselected channels are restored
(`E:app-shell.tsx:824-1001`). Select-during-apply is queued
(`app-shell.tsx:564-592,1003-1008` in snapshot numbering). Profile apply and
restore set draft+selected+applied+snapshot+lastApplied together.
"Synced" caption = all selected applied **and** draft matches snapshot
field-by-field incl. stops/colour-engine (`lib/nrgb-data.ts:269-310`).

**Native model.** Draft fields on `AppState`, `Selected`, `Applied`,
`Snapshot` (effect/colour/brightness/speed/enabled/channels only,
`N:Models/AppState.cs:139-141`), plus new `LightingTruth`
(Preview/Saved/Requested/Confirmed/Failed/Conflict with generation tokens,
`N:Models/LightingTruth.cs`) wired into Apply/Deselect/Power/Boot
(`N:Services/AppController.cs`). Requested is never shown as success;
stale/conflict answers cannot confirm. That part is sound and in one respect
stricter than Electron.

**Gaps (Native):**

1. **Draft edits never invalidate `Applied`.** No code path clears Applied on
   effect/colour/slider/stop change (grep: Applied is written only in
   Boot/Apply/Deselect/Power/profile-apply/auto-profile). Zone "Synced",
   device "Synced/Partially synced", sidebar count and hub chip therefore
   survive unapplied edits. FAKE-RISK. Electron clears on patch.
2. **Snapshot is incomplete.** Gradient stops, CustomMode and all
   colour-engine values are absent from `AppliedSnapshot`/`LightingRequest`.
   `PreviewSynced` (`AppState.cs:195-203`) ignores them. Studio compensates
   with page-local `_appliedCustomMode/_appliedStops`, but only when Apply
   was pressed **on the Studio page** (`LightingStudioPage.xaml.cs:774-789`);
   Home/Sync/profile/restore applies leave it stale, and navigating away
   destroys it (new page instance, §1). Colour-engine edits are compensated
   nowhere.
3. **Profile apply bypasses Truth/Snapshot.** Settings/Sync/auto-profile set
   `Applied` (and sometimes `Selected`) directly
   (`SettingsPage.xaml.cs:425`, `SyncCenterPage.xaml.cs:567`,
   `SettingsStore.cs:564-565`) without `Truth.Confirm` or Snapshot. Result:
   channels labelled Synced while preview caption says not synced, and
   SettingsStore's last-look watcher (keyed on Snapshot) does not record the
   profile look. Electron sets all five together.
4. **Saved vs confirmed conflation in last-look.** `SaveLastLook` persists the
   **current draft fields** whenever Snapshot is non-null and the signature
   changed (`SettingsStore.cs:325-368`) — including draft edits made after
   the apply. Restore then applies a look that was never confirmed as-is.
   Electron's "last" profile is saved from the exact applied payload
   (`E:app-shell.tsx:930-970` approx.).
5. **No generation guard on draft change during apply.** Truth generation
   guards request-vs-request, but if the user deselects/edits mid-apply,
   Confirm still records the request and `Applied` includes deselected
   channels; no restore is issued. Electron restores deselected channels and
   withholds Synced. Select-during-apply silently no-ops (§3) instead of
   queueing.
6. **Partial failure discards partial confirmation.** `result.Ok == false`
   with some `appliedChannels` → Native marks Apply failed, keeps old
   Applied, rolls back newly-added selection entirely
   (`AppController.cs:170-186` approx.). Electron marks the confirmed subset
   synced. Power-off partial failure similarly leaves Applied untouched
   while some channels are now dark.
7. **Re-detect resets truth without touching hardware.** Every
   Boot/Retry/Check-again/diagnostics-in-Settings clears
   Selected→all-controllable, Applied, Snapshot, Truth
   (`AppController.cs:14-42`). Lights keep showing the old look while UI
   claims nothing synced and everything selected. Electron retry preserves
   filtered selection/applied/snapshot.
8. **Banner is a single slot.** Notice vs persistent banner share
   `App.State.Banner`; a new notice overwrites safe-mode/controller state
   and dismissing it loses the persistent warning until next detect.
   Electron keeps `notice ?? persistentBanner` separate
   (`E:app-shell.tsx:1040-1078`).

## 10. Device-specific dynamic controls, reliability, recovery

**Dynamic controls gap list (Native):**

- Fixed 3 device cards / 4 sync rows / 4 compat cells vs Electron's
  data-driven device/zone/row lists. A second controller, GPU row, or
  extra header group has nowhere to appear except zones list. PARTIAL.
- Zones list is per-header (good) but LED input is global (§3); onboard
  motherboard zone vs ARGB grouping logic (`PageHelpers.MotherboardChannels/
  ArgbChannels`) should be verified against Electron `buildHardwareView`
  on Dawood's board (headers-only board: Motherboard row covers ARGB).
  NOT VERIFIED on hardware.
- Peripherals: category and presence guessed from device **names**
  (keyboard/mouse/headset/MS68/Model O substring rules,
  `PageHelpers.cs:205-245`, `SettingsPage.xaml.cs:472-530`) vs Electron's
  structured peripheral view (category, controllable, lampArray, sdkApply).
  Mousepad/headset LampArray path MISSING; SDK apply MISSING.
- Controllable definition differs per Native page (channel-only on Home,
  all-verified+channel on Sync/Settings). Same device can be switchable on
  Home and disabled on Sync. FAKE-RISK/inconsistency.
- Driver rows are dynamic (good); zone picker, badges, reasons mirror
  Electron. LED count source differs (§6).
- Effects list is registry-driven with backend capability (good); Home
  allows selecting preview-only, Studio disables — inconsistent (§3/§5).

**Reliability / recovery:**

| Area | Electron | Native | Status |
|---|---|---|---|
| Engine process | Spawn + ping (5 s), serial FIFO queue, urgent restore/off jumps queue, 20 s command timeout → restart backend, stdout cap 1 MB → restart, crash fails pending with stderr tail, next command respawns (`E:electron/main.js:110-380`) | Serial semaphore, 20 s timeout, bounded reply 4 MB, stderr drained, timeout/crash kills only own child, next call restarts (`N:Services/NeuroEngineClient.cs:33-180`, `NeuroEngineService.cs:13-57`) | IMPLEMENTED (no ping, no urgent queue — off/restore can wait behind a 20 s apply) |
| Apply failure | Banner + message, selection rollback for select-triggered, partial subset kept synced, safe-mode/halted distinguished (`E:app-shell.tsx:824-1001`) | Banner + "Apply failed", newly-added rollback, partial subset **not** kept (§9.6), safe-mode marks Truth conflict | PARTIAL |
| Safe Mode / conflict | Detect banner, apply refused with reason, diagnostics show conflicts | Same + Truth conflict freeze until fresh detect (`AppController.cs`, `LightingTruth.cs`) | IMPLEMENTED |
| Corrupt settings/profile/look files | Settings read/write errors reported, toggle revert; draft JSON corrupt → clean start | Atomic write + `.bak` + quarantine recovery for settings/last-look (`N:Services/AtomicFileStore.cs`); colour store/profile mirror plain write with try/catch (mirror write is non-atomic, `PageHelpers.cs:661-675`) | IMPLEMENTED (mirror weaker) |
| Sleep/resume | §7 | Off only, no resume | PARTIAL + FAKE-RISK |
| Startup | Hidden if `--hidden`, single-instance, bounds restored | Visible, multi-instance possible (two engines → conflict risk), fixed size | PARTIAL |
| Shutdown | before-quit stops backend (stdin end, kill after 1.5 s) | Window Closed disposes engine; tray Exit closes window (`MainWindow.xaml.cs:92-96`, `TrayService.cs:297-303`) | IMPLEMENTED |
| Auto-retry of hardware writes | None (honest failure) | None (explicit no-auto-repeat) | IMPLEMENTED |

## 11. ZERO version rule

- No displayed/branded Native version found in XAML/C# (grep for version
  strings): About has no Version row, sidebar shows "ASUS only",
  `NRGB.WinUI.csproj` sets `Version/FileVersion/AssemblyVersion = 0.0.0(.0)`
  with an explicit ZERO-rule comment. **No violation.**
- Borderline: Settings Diagnostics prints `engine version {detect.Version}`
  (`N:Pages/SettingsPage.xaml.cs:203-205`) — that is the **engine's**
  reported version, not Native branding; flag for Dawood's decision.
  About update check displays the latest GitHub **tag** (a version number
  of the published release) without comparing (`AboutPage.xaml.cs:88-95`) —
  also flag; it is arguably necessary for the feature.
- Package references carry dependency versions (WindowsAppSDK 1.5…) — not
  product version, not a violation.

## 12. Performance: measured (Linux) + Windows measurement plan

**Measured in this audit — environment: Linux x86_64 VM
(`htch-runtime`, kernel 7.0.0-56-generic), 2026-12-15. These are NOT
Windows/app performance numbers; WinUI cannot build or run here.**

| Measurement | Result |
|---|---|
| Native static test suite `python3 tests/run_tests.py` | 506 passed, **1 failed** — `[capability-safety] no Electron/Chromium/Node artifacts in Native tree` because concurrent doc `docs/NRGB-ELECTRON-NATIVE-VISUAL-COMPARISON.md` now exists in the tree; wall time 0.54 s |
| Native `python3 tools/validate.py` | 120 PASS, **1 failure** — same doc artifact check; wall time 0.48 s |
| Electron `npm test` (node --test, 6 files) | 60/60 pass; test duration 2.29 s, wall 3.52 s |
| Native tree size (source, incl. engine+db+fonts+mocks) | 7.1 MB (`du -sh ~/workspace/NRGB-WinUI`) |
| Electron `dist/win-unpacked` size | 314 MB |
| Engine binary size | Native `neuro-engine.exe` 2.1 MB; Electron `nrgb-backend.exe` 2.1 MB |

No startup time, frame rate, CPU, memory, apply latency or input latency
could be measured for Native (no Windows, no build — and §0.1 compile break
must be fixed first). Any such number claimed today would be invented.

**Windows measurement plan (Dawood's PC, same hardware, both apps):**

1. Cold start: process launch → splash first paint → dashboard interactive
   (screen recording timestamps or ETW/WPR), 5 runs each, median; include
   3.5 s splash minimum separately from real boot time.
2. Idle: CPU % and working set after 60 s on Dashboard, Studio, minimised,
   tray-hidden; Low CPU on/off.
3. Preview smoothness: frame time histogram (PresentMon) on Dashboard +
   Studio, Low CPU on/off, during slider drag.
4. Interaction latency: click Apply → engine confirmation message;
   switch toggle → lights change (phone slow-motion); page navigation
   time; slider drag → preview update.
5. Engine round-trip: detect/apply/restore/profile timings from engine
   logs or added timing output, incl. timeout behaviour with engine killed.
6. Install size: published Native folder vs Electron install folder;
   memory of engine child process in both.
7. Soak: 30 min with auto-profile on/off, sleep/resume ×3, tray
   minimise/restore ×10, check for orphan engine processes.

## 13. Acceptance checklist (parity gate)

Fix/verify each; do not claim parity until all pass on Dawood's PC:

- [ ] Native compiles clean (PageHelpers mirror path, §0.1) and publishes;
      clean-install check passes.
- [ ] Every FAKE-RISK label either implemented or reworded: minimise-to-tray
      closing claim, sleep wake claim, startup minimised claim, auto-profile
      hint, per-device Apply colour, per-header LED input.
- [ ] Draft edit after Apply immediately un-syncs zone/device/sidebar/
      caption (all fields incl. stops + colour engine).
- [ ] Profile apply (Settings/Sync/auto) updates Snapshot/Truth/look
      exactly like a normal Apply; stored channels vs selected channels
      decided and consistent.
- [ ] Select during apply queues or rolls back with a message — never
      silent ON-but-not-lit. Deselect/edit during apply cannot leave
      Applied claiming deselected channels.
- [ ] Partial apply/power-off records the confirmed subset.
- [ ] Retry/Check-again/diagnostics preserve selection+confirmed state
      (or explicitly warn before resetting).
- [ ] Power OFF covers applied-but-deselected channels; Power ON
      re-applies last confirmed unless draft changed while off; Apply
      disabled while lighting off / nothing selected on Home too.
- [ ] Controllable definition identical on Home/Sync/Settings; Home
      preview-only effect behaviour matches Studio (decide one).
- [ ] Extra Native controls (Sync profiles/master sliders, Settings
      device-setup/diagnostics, tray, auto-profile, About extras,
      duplicate brightness, Studio dismiss) explicitly kept or removed
      by Dawood — not silently divergent.
- [ ] Missing Electron controls restored or explicitly waived: Home
      Studio shortcut + custom picker, numeric colour fields, per-header
      backend LED count, LampArray/SDK peripheral apply, draft +
      window-bounds persistence, single-instance, hidden startup.
- [ ] Defaults match Electron (all OFF) or Dawood approves Restore/
      Minimise default ON.
- [ ] Sleep/resume, startup-hidden, tray minimise/close/exit, second
      launch, engine kill/timeout recovery — tested on the real PC.
- [ ] ZERO rule: engine-version line and update-tag display approved
      or removed; no other version anywhere in UI.
- [ ] Performance plan §12 executed on Windows; numbers recorded with
      environment; no Linux number presented as app performance.
- [ ] Static suites green again (`run_tests.py`, `validate.py`) after
      resolving the docs-artifact failure.

*End of audit. Evidence is file:line in the snapshot above; anything not
found is marked NOT FOUND rather than assumed.*

---

## 14. Addendum — interaction-parity fixes (2026-12-15, Pages/MainWindow/Views track)

Scope of this pass: `Pages/`, `MainWindow.xaml(.cs)`, `Views/`, `Styles/`
only. `Services/`, `Models/`, `tests/` were read, not edited (concurrent
production worker). Anything below marked SERVICES is therefore still
open for that track, with the exact change needed.

**Version correction (Dawood, 2026-12-15 16:59 PKT) supersedes the
ZERO rule in §0/§11:** Native version is **0.1**. Sidebar now shows
"v0.1 · ASUS only", About heading "N/RGB v0.1" with a Version row "0.1",
and the update check compares the latest GitHub tag against 0.1 (only
claiming newer/latest when the tag parses as a version). 0.0.0.01,
1.00 and 1.1 are not used on Native; Electron V1.1 is unchanged.
Tray text lives in `Services/TrayService.cs` (SERVICES: may reference
0.1 there). The Settings diagnostics line now says "engine-reported
version" to keep it distinct from the Native 0.1.

### Fixed in this pass

1. **Compile break (§0.1):** `ProfileProfileMirrorPath` renamed to
   `ProfileMirrorPath`, consistent at declaration and all uses.
2. **FAKE-RISK labels (§0.2), reworded to match behaviour:**
   minimise-to-tray hint now "Minimising the window hides N/RGB in the
   system tray. Closing the window exits."; sleep hint "…They stay off
   at wake until you turn lighting back on." (no resume handler is
   claimed); startup hint "Start N/RGB when Windows boots. The window
   opens normally, not minimised."; auto-profile hint now describes the
   real foreground-app-name matching; per-device "Apply colour" renamed
   **"Apply master effect"** with a tooltip stating it applies the
   master effect to all selected zones via the grouped channel and
   sends no per-device command, disabled while lighting is off;
   per-header LED input relabelled "LEDs (local)" with tooltip, zone
   caption, Settings setup hint and save message all stating one
   global local value, not sent to hardware, used on the next
   experimental driver apply; invalid LED input now shows a red border
   + explanatory tooltip instead of silently reverting. Settings
   device-setup controls are no longer disabled when the backend is
   down (it is a local setting).
3. **Stale Synced (§0.3/§9):** `PageHelpers` keeps the full confirmed
   draft signature (effect, colour, brightness, speed, CustomMode,
   gradient stops, hue/saturation/lightness/gamma/RGB gains, enabled),
   captured only when a new engine-confirmed snapshot appears with
   matching basic fields and no mid-apply draft edit. Every Synced
   surface (zone rows, Home hub chips, Sync group state + master count,
   sidebar count, Studio caption) is gated on the draft still matching
   that signature, so any draft edit un-syncs immediately.
   `App.State.Applied` is deliberately kept as the lit-channel record
   (deselect-restore / power-off still cover those channels; Electron
   keeps `lastApplied` separately) — the labels, not the record, are
   cleared. Studio's page-local applied-stops memory is removed.
   `Applied` changing without a new snapshot (e.g. auto-profile)
   clears the signature: no snapshot, no Synced claim.
4. **Profile apply (§9.3):** one shared `PageHelpers.ApplyProfileAsync`
   for Settings + Sync Center: engine-confirmed channels only, partial
   confirmation keeps exactly the confirmed subset, mirror look
   restored then confirmed through Truth + Snapshot + full signature;
   no-mirror profiles record applied channels but fabricate no
   snapshot/signature and say the preview may not match.
5. **Select-during-apply (§3/§9.5):** all page select/deselect/apply
   paths go through a queue gate with an honest "Apply in progress —
   queued" banner and a 30 s busy timeout message; never a silent
   ON-but-not-lit switch. Power pill is disabled while Applying
   instead of silently ignoring clicks. Home Apply is disabled while
   lighting is off / nothing selected / preview-only, with the reason
   on the button. Sync master sliders queue behind an in-flight apply
   and show an honest message when nothing is synced or lighting is
   off instead of silently doing nothing.
6. **Retry / Check again / diagnostics (§9.7):**
   `PageHelpers.RedetectPreservingAsync` captures selection, applied,
   snapshot, signature and last-apply message, re-detects, and
   restores them filtered to still-authorised channels through Truth
   confirm + Snapshot. Safe mode / backend down / no controller keeps
   the fresh banner and restores no Synced claim; a failed prior boot
   keeps the fresh select-all-controllable. Wired into the global
   banner Retry (with double-click guard), Compatibility Check again,
   Settings diagnostics/Check again, and splash Retry (which also
   re-attempts restore-last-look on success).
7. **Dead controls:** zone LED info (i) button now opens a dialog with
   the honest global/local explanation (tooltip kept);
   `Views/DriverConfirmationDialog` (unused; inline confirmation is
   the real path) removed.
8. **Missing controls added:** Home Quick lighting "Lighting Studio"
   shortcut (shell navigation via `MainWindow.NavigateTo`, nav/header
   state stays correct) and custom colour picker + hex readout
   (same ColorPicker flyout as Studio; draft edit only).

### Defaults (§0.6) — evidence verified, SERVICES change still needed

Electron `DEFAULT_SETTINGS` is all OFF
(`nrgb-electron/project/lib/nrgb-backend.ts:174-179`: startup, restore,
sleep, lowcpu all `false`; Electron has no minimise-to-tray setting).
Native `Services/SettingsStore.cs` still defaults `MinimiseToTray =
true` and `Restore = true`. That file is outside this track's
ownership, so the alignment is **not** done here: the production
worker must flip both defaults to `false` (existing saved settings
files keep the user's saved values), or Dawood must explicitly approve
the deviation. No Dawood-approved deviation is recorded in this audit.

### Remaining gaps (not fixed here, with owner)

- **SERVICES — partial apply/power-off subset (§9.6):**
  `AppController.ApplyAsync` still discards `result.AppliedChannels`
  when `result.Ok` is false; page layer cannot recover it. Profile
  partials are retained (above); normal apply/power partials need the
  controller to confirm the subset through Truth.
- **SERVICES — auto-profile (§7):** still sets `Applied`/`Selected`
  directly with no Snapshot/look restore. Page layer now refuses to
  label that Synced, but the look/snapshot update belongs in
  `SettingsStore.PollForegroundAsync` via the same Truth route.
- **SERVICES — power OFF/ON channel set (§1), sleep resume, hidden
  startup (`--hidden`), single-instance lock, window-bounds
  persistence, draft persistence, last-look saved-from-draft (§9.4),
  double-restore guard (§2):** unchanged, controller/store/main-window
  backend scope.
- **Backend invention required, not attempted:** Studio numeric
  RGB/HSV/HSL/OKLCH editable fields (read-only readouts remain),
  per-header backend LED-count write, per-peripheral LampArray/SDK
  apply, firmware readout in About. No guessed packets or commands
  were added; PENDING CAPTURE stays zero-write, RAM/GPU blocked,
  ASUS only VERIFIED.
- **Controllable definition inconsistency (§10):** Home uses the
  grouped-channel check; Sync/Settings additionally require every
  present peripheral to report "verified" (existing tests assert the
  stricter gate). Left as-is pending a Dawood/backend definition;
  same device can still be switchable on Home and disabled on Sync.
- **Extra Native-only controls (§0.4)** (Sync profiles/master sliders,
  Settings device-setup/diagnostics, tray, auto-profile, About
  extras, duplicate Studio brightness, Studio message dismiss) are
  kept and now honestly labelled where they were misleading; keep /
  remove remains Dawood's decision.
- **Not verified:** no Windows build/run in this environment; compile
  and behaviour on Dawood's PC remain the proof. Static suites after
  this pass: `tests/run_tests.py` 600 passed, 0 failed;
  `tools/validate.py` 151 PASS, 0 failures (concurrent edits included;
  counts will move with the production track).
