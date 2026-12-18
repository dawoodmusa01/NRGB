# N/RGB Native WinUI 0.1 — Ultimate P1–P5 + Release

15 December 2026. Scope of this slice: `Services/*.cs`,
`Models/*.cs`, `docs/*`, `README.md`, release configuration in
`NRGB.WinUI.csproj`, and the new `installer/` foundation.
Pages, MainWindow, Styles, Controls, Views, mocks and tests
were not edited; UI-side hooks still needed are listed at the
end. Version stays **0.1**. No GitHub action, no colour sent
to any PC. Only ASUS TUF GAMING B850M-E WIFI, USB HID
`0B05:19AF`, is VERIFIED.

Statuses: IMPLEMENTED (code in this tree) / DOCUMENTED /
PARTIAL / BLOCKED / NOT RUN / NOT VERIFIED. A Linux contract
check is never converted into a Windows or hardware PASS.

## P1 — Unified authoritative state

IMPLEMENTED:

- One snapshot joining every authoritative fact:
  `Models/UnifiedState.cs` (`AuthoritativeState` +
  builder) — device, availability
  (Unknown/Available/NotDetected/Disappeared/
  ConflictPaused/BackendUnavailable), detection, capability
  channels, power state + last-confirmed, applied vs draft,
  selected/unavailable/applied channels, apply/request
  pending + pending operation label, connection/backend,
  error kind, banner, page. Owners stay single: `AppState`
  (draft/selection), `LightingTruth` (saved/requested/
  confirmed), `LightingPowerMachine` (power), last
  `DetectResult` (engine report). No private copies.
- Retry Detection preservation (`DetectReconciler` +
  `AppController.BootCoreAsync`): first answering detect
  initialises selection from authorised channels; every
  later detect preserves selection (including a deliberate
  empty selection), confirmed state, draft, profiles, power
  look and page. Disappeared zones stay selected-but-
  unavailable (`AppState.UnavailableSelected`), are explained
  in the banner, are never written (SafetyGate refuses any
  unauthorised channel whole), and recover by themselves
  when a later detect re-authorises them — no re-selection,
  no automatic re-apply. Confirmed state becomes last-known
  (`LightingTruth.ConfirmedStale`) instead of being deleted;
  it is never presented as current and never counts as
  synced (`PreviewSynced` requires non-stale + no
  unavailable zones). Lifecycle disconnect/resume follows
  the same rule (selection/confirmed preserved as
  unavailable/last-known).
- Apply queue/locking ownership (`Services/OperationQueue.cs`):
  detect, apply (user + power-on), deselect-restore and
  auto-profile apply serialise through one bounded queue
  (max 8 pending, explicit QueueFull refusal, current-owner
  label). Lock and `Applying` release on every path,
  including exceptions (apply wrapper catches, fails the
  pending request, shows a banner, never repeats the write).
  Cancellation: queued = clean zero-write cancel; started =
  awaited and recorded, never abandoned or repeated — this
  limitation is inherent to a request/reply channel with no
  request ids and is stated in code and here, not hidden.
  State-change subscribers are exception-isolated so a
  throwing page cannot wedge flags.
- Startup restore staged (`Models/DraftHistory.cs`
  `StartupRestoreGate` + `SettingsStore`): load → detect →
  validate (authorised channels, no conflict/backend
  failure, power not already confirmed) → UI → one
  authorised hardware write. Prerequisites unmet = deferred,
  not consumed; the write stage is claimed exactly once per
  process, so shell boot + state watcher cannot restore
  twice. Partial restore (some saved zones unavailable) is
  explained as partial. Existing selection is preserved
  (restored zones join it). Saved look is written only from
  an engine-confirmed look — an unapplied draft edit can no
  longer overwrite it.
- Failure recovery: backend down, disconnect, USB removal,
  conflict, invalid input, apply failure, engine restart,
  corrupt/missing files each surface a friendly banner/text
  label plus a redacted diagnostics entry; nothing is
  silently swallowed in the paths this slice touched
  (detect exception, apply exception, auto-profile failure,
  log-flush failure requeues bounded entries). Uncertain
  writes are never auto-repeated; `_needsRedetect` gates
  further writes until a fresh detect.
- Data integrity: atomic temp+flush+replace with `.bak`
  (corrupt main never overwrites a good backup; backup
  parse-check is now size-bounded and object-only),
  versioned internal schemas with deterministic legacy
  migration after pre-migration backup, future-schema files
  preserved untouched with saves refused, corrupt files
  quarantined (bounded retention), oversize refused whole,
  whole-document profile validation, invalid import writes
  nothing (see P3). Valid data is never overwritten with
  corrupt/default data in settings, last look, profile
  documents, colour favourites or window state.

PARTIAL / flagged: PowerOff still calls the engine outside
the operation queue (power slice owns that section; toggle
guards + queue ordering make the interleaving honest — a
queued user apply re-checks CanApply when it runs — but
routing PowerOff through the queue is the clean finish).

## P2 — Shell contracts (service level)

IMPLEMENTED (service level): navigation persistence
(`WindowStateStore.SavePage`, called from
`AppController.OnPageChanged`; validated enum, atomic,
future/corrupt preserved), window-bounds store with sane
bounds validation (shell must still clamp to the current
work area), single-instance contract
(`Services/SingleInstance.cs`: per-user mutex + activation
signal, second launch signals and exits without starting
the engine; abandoned mutex = acquired), tray lifecycle
fix (`TrayService`: `IsAvailable`, idempotent initialise,
Remove unsubscribes handlers and clears state so
re-initialise works; minimise-to-tray must check
`IsAvailable` so the window is never hidden with no icon).
Dialogs/notifications accuracy: banners carry title/detail/
retry from the actual result; success text only from
engine-confirmed channels; partial is labelled partial;
errors are text, never colour alone
(`EngineHealthText`, `AccessibilityContract`).
Accessibility contracts in code: reduced-motion gate,
declared focus order, error announcements.

DOCUMENTED / UI-side NOT VERIFIED: shell hooks for
single-instance acquire, window/page restore at launch,
bounds save on close, tray-availability check before hide,
visible focus, keyboard traversal, screen-reader names and
dialog focus management live in MainWindow/Pages/Styles —
outside this slice, listed below, not claimed done.

## P3 — Lighting Studio engine

IMPLEMENTED (model/service level):

- Colour input (`Models/ColourInput.cs`): strict
  HEX/RGB/HSV/HSL/OKLCH parsers + formatters. Invalid,
  out-of-range, alpha (`#RGBA`, `#RRGGBBAA`, `rgba()`,
  `hsla()`, `oklch(.../alpha)`) and RGB decimals are
  refused with a reason and the previous colour is kept —
  never clamped, stripped or silently rounded. Ranges:
  RGB 0–255 integers; hue 0–360; S/V/L 0–100%; OKLCH
  L 0–1 or 0–100%, C 0–0.4, H 0–360. Display precision:
  HSV/HSL 1 decimal, OKLCH L/C 3 decimals, H 1 decimal;
  conversion rounds half-up. Out-of-gamut OKLCH returns the
  nearest hex plus `gamutClipped` so the UI must say so.
- Gradient/effect catalogue: single registry
  (`EffectRegistry`), 2–8 stops refused whole, presets
  Purple Haze / Ocean / Sunset / Forest with exact ordered
  stops. Parameter ranges (single contract, refused not
  clamped): brightness 0–100, speed 0–100, hue shift
  0–360, saturation/lightness 0–100, gamma 50–150, gains
  50–150. Backend mapping is the engine-reported name
  verbatim via the evidenced alias table; unreported
  effects (incl. Aurora/Plasma/Fire/Ocean and Custom when
  `custom` is unreported) are preview-only, Apply disabled,
  never substituted.

  | Effect | Colour source | Speed | Backend names accepted |
  |---|---|---|---|
  | Rainbow Wave | generated | yes | rainbow, rainbow-wave |
  | Static | picked | no | static, solid, fixed |
  | Breathing | picked | yes | breathing, breath, pulse, fade |
  | Spectrum Cycle | generated | yes | spectrum-cycle, cycle, spectrum, color-cycle, colour-cycle |
  | Comet | picked | yes | comet |
  | Gradient | gradient stops | yes | gradient |
  | Custom Rainbow | gradient stops | yes | custom-rainbow |
  | Multi-colour | gradient stops | yes | multi-colour, multi-color |
  | Aurora/Plasma/Fire/Ocean | generated | yes | exact name only, else preview-only |
  | Custom gradient tab | gradient stops | no | custom (engine-reported only) |

- Profiles (`ProfileDocumentStore`): save/remove existed;
  added rename, duplicate, favourite marker, export and
  import of the local look document — each one atomic
  whole-collection write, name collisions refused (import
  overwrite only when explicitly confirmed), invalid
  import writes nothing, favourite is an optional on-disk
  field (older documents parse as not-favourite). The
  engine protocol has no evidenced rename/duplicate/
  favourite command, so none is invented or sent; these
  operations are local-document only and the UI must label
  them as such. Engine profile save/load/apply/delete stay
  gated and confirmation-based as before.
- Undo/redo/reset (`Models/DraftHistory.cs`): bounded
  (50) draft history, dedup push, redo cleared on new
  edit, reset point = first recorded draft, restore is
  all-or-nothing validated and preview-only (no command,
  no power/confirmed/selection change). UI wiring flagged.

## P4 — Performance

See `docs/PERFORMANCE-AUDIT-2026-12-15.md`. Measured-only:
Linux static counts, no invented Windows numbers. Fixes in
this slice: compiled normalisation regex, bounded
backup-parse read, log-flush requeue, queue bounds,
subscriber isolation. Baselines/targets are Windows
measurements still to take (BLOCKED/NOT RUN).

## P5 — Security / safety

See `docs/SECURITY-SAFETY-2026-12-15.md`. Headlines:
capability stages separate; EXPERIMENTAL needs per-device
owner-present + opt-in and passes the independent
SafetyGate identity/zone/range checks; PENDING CAPTURE is
zero-write; VERIFIED enables a control only for the exact
`0B05:19AF` identity in both capability model and gate;
protocol frames bounded both ways, malformed/duplicate-key/
wrong-type/oversize replies rejected whole, no checksum
exists in the protocol and none is invented; protected
operations have no command path at all; no admin, no
secrets, no network/listener, redacted bounded logging.

## Release

See `docs/BUILD-RELEASE-0.1.md`, `installer/README.md`,
`docs/LIMITATIONS-0.1.md`. Release config audited
(deterministic, optimise, trim/single-file/R2R deliberately
off, portable symbols). Installer/uninstaller foundation is
honest: per-user, digest-verified before extraction,
previous version kept for rollback, user data preserved,
**unsigned** and **NOT RUN** on Windows. Update contract:
never execute unverified; startup validation before any
"working" claim. Logging: structured, bounded ring/file/
generations, redacted, explicit export only.

## Acceptance gates 1–12

| # | Gate | Status |
|---|---|---|
| 1 | Windows compile (Release, win-x64) | BLOCKED — no Windows/.NET here |
| 2 | Clean install from publish folder | NOT RUN |
| 3 | First launch, splash, detect | NOT RUN |
| 4 | Detect exact ASUS `0B05:19AF`, channels authorised | NOT VERIFIED in WinUI (engine/Electron evidence only) |
| 5 | Apply confirmed in appliedChannels, partial honest | NOT RUN on hardware |
| 6 | Power on/off confirmed, error/unknown honest | NOT RUN on hardware |
| 7 | Retry Detection / disappeared-device recovery | IMPLEMENTED (contract), NOT RUN on Windows |
| 8 | Profiles save/apply/rename/duplicate/import/export | IMPLEMENTED (local doc), NOT RUN on Windows |
| 9 | Studio colour input/gradient/undo | IMPLEMENTED (model), UI wiring flagged, NOT RUN |
| 10 | Tray, single-instance, window/page restore | PARTIAL (service), shell hooks flagged, NOT RUN |
| 11 | Installer, update verify, rollback | Foundation DOCUMENTED, NOT RUN, unsigned |
| 12 | Uninstall preserves user data | Foundation DOCUMENTED, NOT RUN |

No gate is converted from a Linux check into a Windows PASS.

## UI-side hooks still needed (other slices)

1. MainWindow/App: `SingleInstance.TryAcquire` at launch
   (second instance exits), restore page/bounds from
   `WindowStateStore.Load()` (clamp to work area), save
   bounds on close, check `TrayService.IsAvailable` before
   hiding to tray.
2. Power slice: route PowerOff through
   `AppController.Queue` like apply/detect.
3. Studio page: wire `ColourInput` parsers (keep previous
   colour + show refusal; show gamut-clipped note), wire
   `DraftHistory` undo/redo/reset buttons.
4. Sync/Settings pages: wire profile rename/duplicate/
   favourite/import/export, labelled local-document where
   the engine has no such command.
5. Pages: show unavailable-selected zones as
   selected-but-unavailable with the recovery explanation;
   pending-operation label from `AppController.Queue`.
