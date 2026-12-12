# N/RGB — OpenRGB Clean-Room Gap Analysis

Owner: Musa01 · 2026-12-12 · Status: study only, no hardware touched

## Method and boundaries

This is a clean-room, concept-level study. No OpenRGB code was copied,
read, decompiled, or disassembled, and no binary was inspected beyond
listing file names.

Sources used:

- The supplied OpenRGB 1.1 Windows 32-bit zip, file names only. It
  contains the executable and Qt/runtime DLLs; it contains no bundled
  readme, manual, or license text to read.
- Public web documentation and guides describing OpenRGB concepts:
  device detection, zones, zone resize, segments, modes, Direct mode,
  per-LED control, LED view, profiles, Save to Device, plugins, SDK,
  and scheduler-style automation.
- N/RGB's own documents: `README.md`, `docs/KNOWN-LIMITATIONS.md`,
  `docs/aura-deep-analysis.md`, and the public headers in
  `cpp/include/urgb/`.

Hard rules applied to every recommendation below:

- **RAM is out of scope.** No RAM control, no SMBus writes, no PawnIO,
  no admin service for RAM access, until Musa01 explicitly says
  otherwise.
- **Guessed commands are never sent.** Identification is not support.
  A device or mode receives commands only after its protocol behaviour
  is verified; everything else stays DETECTED ONLY, UNSUPPORTED, or
  UNKNOWN HARDWARE.
- **Motherboard safety first.** Identity, ownership, conflict state,
  effect, limits, LED count, payload, and voltage are validated before
  every command. A motherboard-controller transport/protocol safety
  fault halts all motherboard-controller writes with **no automatic
  retry**; recovery needs explicit user confirmation after ownership
  is verified. A verified conflict on one independent device puts only
  that device in SAFE MODE.
- **Low resources and better UX are the goal**, not feature parity.
  Anything that needs continuous polling, streaming, a background
  service, a plugin host, or a network server must justify its cost or
  stay out.

Classification key used in the gap table:

- **Safe to add now** — code and simulation/mock tests only; sends no
  new hardware command.
- **Needs hardware verification** — plausible and in scope, but must
  not ship as working until tested on real hardware with Musa01
  present.
- **Out of scope** — conflicts with the rules above, or costs more
  (resources, risk, complexity) than it returns for N/RGB.

## 1. Concepts studied

### Detection and device model

OpenRGB scans USB and internal buses, lists every controller it
recognises, and lets the user rescan. Detection can run in the
background with progress and cancellation. Each device exposes its
zones, LEDs, and the modes its controller supports, including which
controls each mode accepts (colour, speed, direction, brightness).

N/RGB equivalent today: dynamic detection showing only actually
detected devices, a 494-record identification database plus a
387-entry research catalog, exact-identity verification before any
write (firmware + config table for the verified AURA controller), and
honest status labels. Only the verified ASUS AURA `0B05:19AF`
controller may receive commands.

### Zones, resize, and segments

A zone is an addressable section of a device (for example one ARGB
header, a keyboard's main keys, or underglow). ARGB headers cannot
report how many LEDs are attached because the data line is one-way, so
OpenRGB asks the user to **resize** the zone: set the LED count on
first launch or later through an Edit Zone dialog. **Segments** split
one addressable zone into sub-groups (for example daisy-chained fans
on one header) that can be handled independently. A graphical **LED
view** shows each LED and allows selecting individual LEDs.

N/RGB equivalent today: onboard RGB plus exactly as many ARGB headers
as the config table reports (3 verified), each with its own toggle;
per-header LED count as a user setting (`setHeaderLedCount`) bounded
by the header ceiling, mirroring the controller-configured count
before any resize; `ZoneSpan` (offset/count/enabled/phase) inside the
effects engine. There is no persistent segment model, no LED view,
and header occupancy honestly cannot be detected.

### Modes, Direct mode, and per-LED control

OpenRGB lists each device's built-in (firmware) modes — Static,
Breathing, spectrum/rainbow variants, and so on — with per-mode
speed/direction/colour controls. **Direct mode** streams per-LED
colours from the PC in real time and is the basis for software
effects. **Save to Device** stores the current mode in device memory
where supported, so lighting survives power-off and runs with no app.

N/RGB equivalent today: a 15-mode AURA catalogue (14 effects + Off in
the engine), firmware modes preferred so nothing streams in the
background, direct per-LED frames already implemented at packet level
(20-LED chunks, apply bit on the final packet), and an explicit
`saveToBoard()` API that is deliberately never sent on ordinary apply
or restore, to avoid flash wear. All effects are still marked
"testing pending"; none is visually confirmed on hardware yet.

### Profiles and automation

OpenRGB profiles save the full state of all devices and reload in one
action; newer versions can load profiles on startup, exit, sleep, and
resume, and a scheduler plugin switches profiles by time. An Effects
plugin adds audio/screen-reactive effects, and an SDK/network server
lets other apps drive lighting.

N/RGB equivalent today: a complete profile backend (create, rename,
duplicate, delete, import, export, default, atomic write with backup
and corrupt-file recovery, strict validation, restart-restore plan
with ownership checks) — but the full profile UI is not built yet,
per `docs/KNOWN-LIMITATIONS.md`. There is no scheduler, plugin host,
or SDK, by design.

### Where N/RGB is already ahead

These are strengths to keep, not gaps: per-device/per-header
select/deselect with restore-on-deselect, conflict SAFE MODE that
never closes vendor software, motherboard auto-stop with no retry,
optional-off-by-default tray/startup, no account/telemetry/polling,
generic device names in the UI, and honest "testing pending" /
"could not be detected" wording instead of guessed claims.

## 2. Gap table

| OpenRGB concept | N/RGB current state | Classification |
|---|---|---|
| Background detection with progress, cancel, and manual Rescan | Detection exists; no progress/cancel/rescan surface in the UI model | Safe to add now (UI model + mock transport) |
| Device info page (firmware, zones, LED counts, mode list) | Firmware/config parsed in the driver; UI shows generic names and status only | Safe to add now (read-only display of already-probed data; generic names kept) |
| Per-mode capability metadata (uses colour / speed / direction / brightness, colour count) | `AuraEffect` has `usesColor` + `tested` only; speed slider exists although this controller has no verified speed byte | Safe to add now (metadata + disable/hide unsupported controls with honest note) |
| First-run resize prompt for uninitialized ARGB zones | LED count is a user setting mirroring the configured count (60, ceiling 120); no guided prompt, and the value lives in the driver, not in profiles/settings | Safe to add now (prompt UI model, persistence, ceiling/configured warnings) |
| Segments: split one header into named sub-groups | `ZoneSpan` exists in the effects engine only; no persistent segment model, naming, or profile storage | Safe to add now (model + validation + simulation); hardware effect of segments needs verification |
| Graphical LED view / per-LED selection | No LED view; per-LED frames exist at packet level | Safe to add now as a simulation/preview; sending per-LED colours needs hardware verification |
| Per-zone independent effect and colour | One global Lighting Control; profile stores one `EffectSettings` per device; on this controller the firmware mode is selected per channel type (onboard vs. all ARGB headers together), while colour can be masked per header | Model/UI safe to add now; per-header colour needs hardware verification; per-header firmware mode is a hardware limit, not a software gap — UI must say so |
| Apply to Selection vs. Apply All Devices | Selection toggles + global apply exist; no explicit two-button semantics | Safe to add now (wording + behaviour in simulation) |
| Save to Device button | `saveToBoard()` API exists and is correctly never sent on apply/restore; no UI surface, no flash-wear warning | UI + confirmation flow safe to add now; actual save behaviour needs hardware verification |
| Shutdown / power-off lighting choice | Deliberately never written; only explicit user action may change it | Needs hardware verification, and only behind an explicit, warned user action |
| Profile UI (create/rename/duplicate/delete/import/export/default) | Backend complete (`ProfileStore`); full UI not built | Safe to add now (wire existing backend into pages model + Qt UI) |
| Profile load on startup / exit / sleep / resume | Restart-restore plan exists with ownership checks; sleep/resume and exit-profile triggers do not | Startup path safe to finish in simulation; sleep/resume behaviour needs hardware verification |
| Colour swatches, recent colours, hex/RGB entry | Hex/RGB parse/format helpers exist; no swatch/recent-colour model | Safe to add now |
| Effect preview before apply | Effects engine renders deterministic frames; no preview strip in UI model | Safe to add now (render engine frames in UI; zero hardware writes) |
| Command-line control (list devices, load profile, set colour, off) | No CLI | Safe to add now for read-only/dry-run commands; any write command must reuse the same safety path and needs hardware verification |
| Broad multi-brand device support | 494 identification records; only one verified controller may receive commands | Needs hardware verification per device — never by guessing; identification stays read-only until verified |
| Per-key keyboard control / keyboard layout manager | Keyboard is UNSUPPORTED; protocol undocumented; capture plan pending | Needs hardware verification (protocol capture first); no commands before that |
| Mouse lighting writes | Detected only; config read verified; writes touch EEPROM | Needs hardware verification with Musa01 present |
| Software-streamed reactive / temperature / music / screen effects | Engine can render reactive/temperature/music frames; deliberately not shipped because they need polling/streaming | Out of scope for now (low-resource promise); revisit only as an explicit opt-in with a measured cost |
| Effects plugin, plugin host, SDK / network server | None | Out of scope (resource, security, and complexity cost; offline single-instance design) |
| Scheduler plugin (time-based profile switching) | None | Out of scope for now; a simple built-in schedule is possible later only if it stays event-driven and off by default |
| Visual Map / matrix editor joining devices into one canvas | None | Out of scope (heavy UI for a single-controller reality; LED preview covers the real need) |
| RAM control over SMBus with a kernel driver (PawnIO) | RAM not shown, not controlled, select disabled in code | Out of scope — hard rule |
| GPU / AIO / headset / mousepad control | Research catalog only, unknown status | Needs hardware verification per device; no claim until verified |

## 3. Prioritized safe additions (code + simulation only)

Ordered by user value divided by risk. Every item below can be built
and proven with unit/mock tests and a fake controller, sending no new
hardware command and touching no PC.

1. **Per-mode capability metadata and honest controls.** Extend the
   effect catalogue with `supportsColor`, `supportsSpeed`,
   `supportsDirection`, `supportsBrightness`, and colour count per
   mode. The UI disables or hides controls a mode cannot use — in
   particular speed on this controller, which has no verified speed
   byte — with a short honest note instead of a slider that does
   nothing. Acceptance: simulation tests assert the correct control
   set for every catalogue mode.

2. **Profile UI wiring.** Connect the finished `ProfileStore` backend
   to the Profiles page: create, rename, duplicate, delete, import,
   export, set default, active-profile indicator, corrupt-profile
   warnings. Acceptance: mock-backed tests for each action, including
   refusing to delete the default and recovering from a corrupt file.

3. **Resize guidance and persistence.** First-run prompt when a header
   still mirrors the controller-configured count, an Edit Zone dialog
   showing ceiling vs. configured vs. user-set counts, a plain warning
   that firmware effects may stop at the configured count while direct
   frames use the user-set count, and persistence of per-header counts
   in settings/profiles. Acceptance: validation tests (0, negative,
   over-ceiling, non-numeric) and profile round-trip tests.

4. **Effect preview strip.** Render the existing deterministic effects
   engine into a small LED strip preview in Lighting Control, using
   the selected header's LED count, before anything is applied.
   Preview is pure simulation: zero writes, timer only while the
   window is visible, capped frame rate. Acceptance: frame tests at
   fixed timestamps; test that preview never calls the driver.

5. **LED view (simulation) and segment model.** A read-only LED grid
   per header showing simulated colours with index labels, plus a
   persistent segment model (name, header, offset, count) stored in
   profiles and validated against the header's LED count, rendered
   through the existing `ZoneSpan` engine support. Sending segment or
   per-LED colours to hardware stays gated behind verification.
   Acceptance: segment overlap/bounds validation tests and simulated
   frame tests.

6. **Per-header colour model.** Extend profile storage from one
   `EffectSettings` per device to optional per-header colour overrides
   (mode remains shared per channel type on this controller, and the
   UI says so plainly). Migration must keep old profiles loading.
   Acceptance: schema migration and round-trip tests; apply path in
   simulation proves only selected headers are addressed.

7. **Save to Device UI flow (no new command).** A clearly separated
   "Save to board" action with a confirmation explaining flash wear
   and that ordinary Apply never saves, wired to the existing
   `saveToBoard()` API but exercised only against the mock transport
   until hardware verification. Acceptance: tests prove apply/restore
   never save, and save requires explicit confirmation.

8. **Detection UX: rescan, progress, cancel.** Add rescan with
   progress and cancellation to the UI model over the existing
   detection engine, keeping event-driven hot-plug as the default and
   polling off. Acceptance: mock transport tests for cancel mid-scan
   and for a device disappearing during detection.

9. **Device info page (read-only).** Show already-probed facts —
   generic name, status, firmware version, header count, per-header
   ceiling/configured/user LED counts, supported modes with
   "testing pending" marks — without exposing model names in the main
   UI. Acceptance: page-model tests with mock probe data, including
   the zero-header and unknown-firmware cases.

10. **Colour swatches and recent colours.** A small persistent swatch
    palette plus recent-colour history on top of the existing
    hex/RGB helpers. Acceptance: persistence, deduplication, and cap
    tests.

11. **Read-only CLI.** `--list`, `--status`, `--profile <name>
    --dry-run`, and `--version`, reusing the same detection, profile,
    and safety code; no write command until the hardware path is
    verified. Acceptance: CLI tests against mock data; dry-run proves
    zero transport writes.

Explicitly not in this list, by rule: RAM/SMBus/PawnIO work, guessed
commands for any unverified device, automatic retry after a
motherboard safety fault, plugin/SDK/network features, and
polling/streaming reactive effects. Each of those needs either a new
explicit decision from Musa01 or hardware verification first — most
need both.

## Summary

N/RGB already matches or exceeds the studied concepts where it
matters for its purpose: verified-only control, per-header selection,
conflict safe mode, motherboard auto-stop, firmware-first effects,
and a complete profile backend. The real gaps are presentation and
guidance — mode-capability honesty, profile UI, resize guidance,
preview, LED/segment visualisation, and detection UX — and all of
them can be closed safely in code and simulation, at lower resource
cost and with a simpler interface than the reference design, before
any further hardware test.
