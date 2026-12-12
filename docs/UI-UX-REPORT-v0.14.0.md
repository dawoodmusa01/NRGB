# N/RGB — UI/UX Report (v0.14.0)

Last updated: 2026-12-13 · Version 0.14.0 · Owner: Musa01

Copyright (C) 2026 Dawood Musa. Licensed under the terms in `LICENSE`.

## Scope of this report

This report covers the user-facing side of the v0.14.0 ecosystem
work: sync groups, effects, the effect designer, profiles and
conflict states as the user sees and operates them. The underlying
model lives in the core `ecosystem` module (software level); this
report is about whether the interface tells the truth about that
model and stays usable.

Honesty limits, stated up front:

- **No PC test was done for this build.** The interface has not been
  run against real hardware for v0.14.0, and physical testing is
  still pending with Musa01 present. Design renders or previews are
  not screenshots of the running app and are not evidence that a
  device lit up.
- **Currently works with ASUS motherboards only. Support for other
  motherboards is coming soon.** The UI must never imply otherwise.
- No benchmark or performance numbers appear in this report; those
  are reported separately, and no smoothness or resource claim is
  made here.

## Truthfulness rules the UI follows

These rules outrank visual polish; a prettier screen that breaks one
of them is a bug.

1. **Only detected devices are shown**, under plain generic names
   (Motherboard, ARGB Header, Mouse, Keyboard). Specific model
   names do not appear in the UI, and exactly as many ARGB headers
   are shown as are detected — never a fixed or invented count.
   Whether a fan or strip is plugged into a header cannot be
   detected electrically, and the UI says so instead of guessing.
2. **Status words are never blurred.** VERIFIED, COMPATIBLE,
   DETECTED ONLY, UNSUPPORTED and UNKNOWN mean different things and
   are shown as-is. Identification is not support.
3. **"RGB ON" / control-active is shown only for real, eligible
   control.** A planned, previewed or approximated look is labelled
   as such; it never borrows the visual language of a device that
   is actually being lit.
4. **Skips are disclosed with reasons.** When a sync group or
   profile apply cannot reach a channel — deselected, undetected,
   DETECTED ONLY, UNSUPPORTED, unknown ownership, conflict — the
   user sees which channels were skipped and why, rather than a
   blanket success message.
5. **Deselecting never turns RGB off.** It cancels pending writes
   and restores the previous/default lighting where supported; if
   restoration is unsupported or fails, a warning says so.
   Restoration is not guaranteed on every device and is not
   presented as guaranteed.

## Sync groups in the UI

- A sync group is presented as one look applied to a set of
  channels, with the eligible/ineligible split visible before the
  user applies anything: how many selected channels/devices the
  change will actually reach, and which ones it will not.
- Hardware sync reaches only the verified ASUS AURA controller's
  channels. For everything else in the group the UI shows an
  approximation/disclosure state — what the look would be, and the
  reason that device is not receiving it — visually distinct from
  real control.
- A group that contains RAM must disclose the RAM truth in place:
  CORSAIR is COMPATIBLE only through iCUE (iCUE must be running and
  owns the modules; N/RGB is not lighting the RAM), G.SKILL and the
  other identified brands are DETECTED ONLY, and Crucial/KLEVV are
  UNSUPPORTED. No RAM is VERIFIED, and the RAM toggle stays
  disabled with its status shown; it does not open via a profile,
  a sync group or Select All. There is no unsafe SMBus access
  behind any of these controls.

## Effects and designer in the UI

- Effect, colour (presets, HEX/RGB entry), brightness and speed
  controls act through the same safety-gated apply path as before;
  the designer adds custom-look building (keyframes, zones, timing)
  on top of that path, not around it.
- The designer preview is an approximation. It is labelled as a
  preview, and for ineligible devices it must not look like live
  output. Invalid input (for example a malformed HEX value) is
  rejected with a status message and nothing is sent.
- No effect is presented as hardware-verified. Effects remain
  test-pending until the physical test with Musa01 present.

## Profiles in the UI

- Profile actions (save, new, rename, duplicate, delete with
  confirmation, import, export, set-as-default) keep their existing
  behaviour; v0.14.0 profiles additionally carry the ecosystem look
  (sync groups and designer settings).
- The saved-profile preview shows what is actually in the profile
  file — effect, colour, brightness, speed, saved selection count —
  not the current unsaved look, so the user can tell saved state
  from live state.
- Delete always asks for confirmation with cannot-be-undone
  wording; no keyboard shortcut deletes directly.
- Applying a profile shows the same disclosed-skip summary as a
  manual sync apply, because a profile cannot make an ineligible
  device eligible.

## Conflict and safe-mode states in the UI

- A conflict is shown per device, not as a whole-app failure: the
  affected device shows its safe-mode / read-only state, who owns
  it (vendor app, unknown, or free), the safe resolution steps, and
  a Check Again action; other devices keep working and keep their
  normal states.
- A vendor app merely running is not shown as a conflict.
  Companion apps that do not control RGB (for example MSI
  Afterburner / RTSS) are never flagged as conflicts.
- The UI never offers to close, disable or uninstall a vendor app,
  and never promises simultaneous control. After a conflict clears,
  the device stays deselected until the user selects it again —
  the UI does not silently resume control.
- Until the real ownership check is verified on the PC backend,
  the UI reports unknown ownership and keeps safe mode in place
  rather than claiming a device is free.

## Layout, scaling and accessibility

- The approved minimal layout is preserved: dark navy surfaces,
  sidebar navigation (Home / Settings / About, with the
  Compatibility Center on the About page), status pill, device
  cards with toggles and honest states, and the lighting control
  card. The N logo and app name are unchanged; app text is English.
- Responsive auto-scaling and per-monitor DPI handling carry over;
  new ecosystem elements use the same geometry/scaling systems so
  they scale with the window instead of overlapping at small sizes.
  This still needs visual confirmation on a real Windows run,
  which is part of the pending PC test.
- Keyboard access carries over: page shortcuts, Check Again,
  preset cycling, and slider adjustment through the same debounced
  apply path as pointer input; shortcuts stay inert while the user
  is typing in a text field where they would interfere.
- Known accessibility limits, stated plainly: the custom-drawn
  Win32 UI has keyboard shortcuts but no native tab stops, no
  screen-reader (MSAA/UIA) support and no Windows high-contrast
  theme yet. Those need a Windows runtime to implement and verify
  honestly, and are not claimed as done.

## What still needs a real screen and real hardware

1. Running v0.14.0 on the Windows PC: layout at real DPI settings,
   sync/designer/profile flows end to end, and the disclosed-skip
   summaries against the actual detected devices.
2. Visual confirmation that applied colours/effects/sync looks
   match the preview on the ASUS controller's channels — until
   then the preview is an approximation, however accurate it looks.
3. Conflict/safe-mode behaviour against a real vendor app owning a
   device, including the Check Again ownership result.
4. Any claim about smoothness or resource use, which belongs to
   the separate benchmark report and to measurement on the real
   app — not to this document.

## Bottom line

The v0.14.0 interface presents one ecosystem — sync, effects,
designer, profiles, conflicts — while keeping the hardware truth
visible on every screen: ASUS motherboards only (others coming
soon), RAM statuses exactly as they are with nothing VERIFIED,
previews labelled as approximations, skips disclosed with reasons,
and physical testing still pending.
