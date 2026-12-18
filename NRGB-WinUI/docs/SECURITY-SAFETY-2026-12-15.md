# N/RGB Native 0.1 — Security & safety

15 December 2026. Safety is absolute and unchanged. This
document is the evidence map; the code is the authority.

## Capability stages stay separate

Detection ≠ identification ≠ controllability ≠ verified.
`CapabilityModel` decides what the UI may enable from the
engine report; `SafetyGate` independently re-checks every
write in the service layer; the engine re-checks again.
Catalogue board profiles/adapters are information only and
are never enabled from the profile alone.

- VERIFIED: only ASUS TUF GAMING B850M-E WIFI motherboard
  LED controller, USB HID `0B05:19AF`, physically tested.
  Both the capability model and SafetyGate require the exact
  normalised identity before enabling/allowing a write; a
  VERIFIED label on any other identity is detected-only.
- EXPERIMENTAL: per-device owner-present confirmation AND
  explicit opt-in on every attempt, exact reported identity
  and zone, bounded LED count; no confirmation = zero
  writes. Authorisation is never cached across devices.
- PENDING CAPTURE (incl. MS68 keyboard, Model O mouse):
  zero writes, always, whatever label a report attaches.
- BLOCKED / detected-only (RAM, GPU, 12V RGB, fan/pump,
  peripherals): zero writes; blocked zone names are refused
  whole and never remapped.

## Protected operations have no path

Firmware flashing, RAM/SPD writes, GPU writes, fan/pump
configuration and unrelated keyboard/mouse/peripheral
configuration are disabled constants with no command in the
service layer at all. Detection-only boards and undocumented
protocols receive nothing. No guessed packets, registers,
effect names, channels or identities; oversize input
(gradient stops, LED counts, frames, documents, packages)
is refused whole, never truncated or clamped into validity.

## Protocol hardening

Line-JSON over stdin/stdout to our own engine process only,
serialised one command at a time, session-isolated.
Outgoing frames ≤ 64 Ki chars, replies ≤ 4 Mi chars.
Malformed JSON, non-object replies, duplicate top-level
keys, wrongly-typed known fields, oversize string/array
fields and truncated/absent replies are rejected whole and
the desynced child is stopped (only our own child); the
command is never repeated and writes pause until a fresh
detect. The protocol carries no checksum field — integrity
is frame bounds + strict shape + exact identity gates, and
no checksum is invented. Conflicting writers: safe mode
pauses every write; ownership is never seized and no other
program is closed, killed or overridden. Exclusive access
is the engine's claim to make; this layer never forces it.

## Privilege, files, import, interop, update

No administrator elevation anywhere (per-user install,
per-user Run key, `Local\` single-instance objects, data in
`%LOCALAPPDATA%\NRGB-WinUI`). No network listener, no
HttpClient, no telemetry/auto-upload in Services/Models
(static check: the only `Process.Start` is our engine).
Profile names cannot become paths (`SafePath`: separators,
traversal, reserved names, trailing dot/space refused;
resolution proves containment). Imported profile documents
are size-bounded, strictly parsed and whole-validated;
invalid imports write nothing and never apply lighting.
Diagnostics export refuses destinations inside the app-data
folder. Interop is limited to tray/power/foreground P/Invoke
with handles released on shutdown. Updates: exact
unversioned package name + SHA-256 digest required before
anything is extracted; unverified code is never executed;
no silent download. Installer scripts are unsigned —
stated everywhere they are mentioned.

## Logging

Structured (UTC, severity, category), bounded ring/file/
generations, redacted before storage (password/token/key
values, bearer/basic credentials, long hex, user-profile
and UNC paths), local only, explicit export with a contents
explanation. No secrets are stored by the app; settings and
profiles contain lighting values only.

## Evidence rule

VERIFIED is claimed only with physical evidence on the
exact hardware (ASUS `0B05:19AF` today). Integration claims
in docs/README must name their evidence (engine report,
owner PC test, contract test) or be marked NOT VERIFIED /
NOT RUN / BLOCKED. A contract test never becomes a
hardware claim.
