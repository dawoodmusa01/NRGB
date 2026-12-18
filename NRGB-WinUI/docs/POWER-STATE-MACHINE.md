# Lighting Power Control + State Machine (Slice E)

Dawood, 2026-12-15 17:44 PKT: the lighting power control is
redesigned and overrides the ditto/Electron pill for this control
only. Version stays **0.1**. Windows compile/run is **NOT
VERIFIED** (no Windows build in this environment); everything
below is source-level evidence.

## Component

One component in the shell title row (`MainWindow.xaml`), visible
on every page, driven only by `App.State.Power`:

- Height 46, min width 116, radius 11, border 1, padding 15.
- Centred 21px power icon (stroke 2, `IconPower` geometry from
  slice D: r9 centre (12,12), stem (12,3)–(12,11)) + label, gap 10.
- Dark-purple family (`Power*` semantic tokens in
  `Styles/Colors.xaml`). No status dot, no glow/neon, no icon
  circle, no switch-in-button, no system look.
- Hover 140ms, press 100ms (template), state colours 180ms
  ease-in-out (`MainWindow.SyncPowerControl`), reduced motion
  (`UISettings.AnimationsEnabled`) settles instantly. No
  permanent pulse. Focus ring 2px primary from the template;
  Space/Enter are the native Button keys.
- Pending swaps the icon for a 20px progress ring and disables
  the button, so repeats cannot queue a second command.

## States

Single authoritative source: `Models/LightingPower.cs`
(`LightingPowerMachine`, owned by `AppState.Power`). Pages read
it; `AppController` is the writer. Navigation preserves it
(it lives in `App.State`, not in a page). `AppState.LightingEnabled`
and `AppState.PowerBusy` are read-only mirrors derived from the
machine, so they can never disagree with the displayed state.

| State | Label | Meaning |
|---|---|---|
| `Unknown` | Lighting unknown | No reliable confirmation (boot, disconnect, transport failure). Never dressed as on/off. |
| `ConfirmedOff` | Lighting Off | Engine confirmed off in `appliedChannels`. Neutral surface. |
| `ConfirmedOn` | Lighting On | Engine confirmed on. Restrained purple surface. |
| `TurningOn` | Turning On… | Command sent, awaiting answer. Disabled + progress. Last confirmed preserved. |
| `TurningOff` | Turning Off… | Same, for off. |
| `Error` | Lighting On/Off (restored) | Explicit failure/partial. Last confirmed restored for display, reason in banner + tooltip + screen-reader name, click retries only the failed direction. |
| `Unavailable` | Lighting unavailable | Nothing controllable (backend down, no controller, safe mode, zero authorised channels). Disabled; recovery is a fresh detect, never a blind write. |

Screen-reader names are per state (`LightingPowerMachine.AutomationName`),
e.g. "Lighting on. Activate to turn lighting off." /
"Turning lighting on, please wait." / error name carries the
reason and the retry action. The button also has
`AutomationProperties.LiveSetting="Polite"`.

## Transitions

```
                 click / restore-on
   Unknown ───────────────────────▶ TurningOn ──all channels confirmed──▶ ConfirmedOn
      ▲                                │  │                                    │
      │ transport failure              │  └─ refusal / partial ─▶ Error ─retry─┘ (same direction only)
      │ (no reliable confirmation)     │                                       │ click
      │                                ▼                                       ▼
   Unavailable ◀─ zero controllable / safe mode                        TurningOff ──all confirmed──▶ ConfirmedOff
      ▲                                                                        │  │
      └──────────────────────────── fresh detect ──────────────────────────────┘  └─ refusal/partial ─▶ Error ─retry─▶ TurningOff
```

- `Begin(direction)` is guarded: refused while pending or
  unavailable, from `Error` for any direction except the failed
  one, and for the direction already confirmed. Repeated clicks
  therefore cannot start a second hardware command.
- A generation counter makes stale answers harmless: if a
  lifecycle event or redetect resets the machine while a command
  is in flight, the late answer does not move the state.
- Fresh detect (`BootAsync`): the engine does not report power
  state, so power becomes `Unknown` (controllable channels exist)
  or `Unavailable` (they do not). Nothing is re-applied
  automatically. `RedetectPreservingAsync` returns to
  `ConfirmedOn` only when a confirmed snapshot is restored onto
  channels the fresh detect still authorises.
- Disconnect/resume/suspend (`HandleLifecycleAsync`): confirmed
  truth clears, power resets the same way, saved look survives.

## Power is not Apply

- **Turn on** (`AppController.PowerOnAsync`) validates device,
  channels, safety and the effect draft first, then applies only
  the intended config: the last engine-confirmed look if one
  exists, else the seeded saved/restore look, else — only when
  nothing has ever been confirmed — the validated current draft.
  An unconfirmed draft never overwrites a confirmed look.
  `ConfirmedOn` requires every intended channel in the backend
  `appliedChannels`; a partial confirmation records exactly the
  confirmed subset and lands in `Error` with a safe retry.
- **Turn off** (`AppController.PowerOffAsync`) is a safe disable
  of the confirmed-lit plus selected authorised channels. The
  last confirmed look, the selection and profiles are preserved;
  no unconfirmed draft is committed. Partial off keeps the
  unconfirmed remainder as applied and lands in `Error`.
- **Apply** (`AppController.ApplyAsync`, profile apply, Sync
  master auto-apply, driver apply, auto-profile) writes only
  from `ConfirmedOn`. From `ConfirmedOff` every Apply surface is
  disabled with the exact label **"Turn lighting on before
  applying"** and nothing is sent; Apply never turns lighting on
  silently. Zero controllable selected is explained ("Select a
  device first" / "No controllable device selected"); the shared
  wording lives in `PageHelpers.ApplyDisabledReason`.
- Selecting a zone while off/unknown is local only (selection
  preserved, nothing sent). Deselecting writes only for channels
  confirmed lit.
- Detection-only devices are never controllable: channels come
  from the engine-authorised list and pass `SafetyGate` in the
  service layer (ASUS verified controller only; PENDING CAPTURE
  zero-write; RAM/GPU/12V/fan/pump blocked). No colour is sent to
  the PC by this slice; no GitHub action.

## Failure honesty

- Explicit refusal, gate refusal, zero confirmed channels, or
  partial confirmation → `Error`, last confirmed restored, reason
  shown, safe retry only.
- Transport failure (backend unavailable, timeout, crash,
  malformed/oversized reply, cancelled) → `Unknown`: no reliable
  confirmation exists, the command is not repeated, and the
  banner offers re-detect.
- Safe mode mid-command → `Unavailable` with the conflict reason;
  writes stay paused until a fresh conflict-free detect.
- No path claims ON, OFF or success from a click, a request, or
  `ok:true` alone — only from `appliedChannels`.

## Switches

Zone/profile/settings switches are authoritative: they show the
requested position only while disabled/pending, then refresh from
confirmed truth. A failed select removes the newly added zones, a
failed deselect-restore re-selects, a failed settings save
reverts the toggle with the reason. RAM/peripheral switches stay
disabled (detected only / PENDING CAPTURE). A switch is never
left ON after a failure it did not confirm.

## Refresh icon (slice D deviation)

RefreshCw rotates only during an actual refresh: Settings profile
refresh spins while profiles load (1s linear, reduced-motion
aware, stops on completion); the Sync Center select-all icon no
longer rotates on hover (select-all is not a refresh); the
Compatibility diagnostics spin already complied and is unchanged.
