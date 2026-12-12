# Stage 3 — Device Selection System

## State model (no ambiguous state)
Every device has two clear states:
- **desired (tick ON/OFF)** — the user has selected it; saved in the profile.
- **active** — ownership is actually ours; only then are commands sent
  and the device included in global sync.

On disconnect, active turns off immediately and desired is remembered.
When reconnected, ownership recovers automatically (if there is no
conflict). On profile restore, a device that is not plugged in stays
**pending** — never a false active state.

## Select
- Only devices with a verified, command-allowed status can be selected.
- On select: exclusive ownership, configuration available, global sync included.
- RAM selection is always disabled until Musa01 himself says otherwise —
  this gate is on category/connection and does not open when the status changes.
- The mouse (write test pending), keyboard (unsupported), and unknown
  hardware cannot be selected; the reason is given in clear words.

## Deselect
1. Commands stop first, ownership is released.
2. Previous/firmware-default lighting is restored where supported.
3. If restore is not supported or fails, a clear warning is shown; the
   lighting stays as it is — not turned off without reason, never a
   reset/firmware erase.
4. No interference with manufacturer software; there is no path in the
   code at all to stop a vendor app.

## Bulk and category
Select All / Deselect All and category select/deselect report each
device's result separately: changed, refused (with the reason), warnings.
If one device is refused, the rest do not stop.

## UI names and headers (Musa01's instruction, 2026-12-12)
- Specific model names never appear in the UI: only **Motherboard, Mouse,
  RAM, Keyboard, ARGB Header 1...** Actual model names exist only in the
  database/logs.
- As many ARGB headers as are actually detected: 1 detected means 1 in
  the UI, 4 detected means 4. If none are detected, not even one header
  appears, only the clear line "ARGB headers could not be detected". A
  fixed count is never shown.
- Whether a fan is plugged into a header cannot be detected electrically;
  the state is written as "could not be detected", not a guess.

## Layout-ready structure
`ui_model.hpp/.cpp` is a view-model separate from the layout (cards,
zones, state, reason). When Musa01's layout arrives, only the presentation
will change; the selection and hardware logic will not be touched.
