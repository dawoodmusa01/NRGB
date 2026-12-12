# N/RGB — Security Regression Report (v0.14.0)

Last updated: 2026-12-13 · Version 0.14.0 · Owner: Musa01

Copyright (C) 2026 Dawood Musa. Licensed under the terms in `LICENSE`.

## Purpose

v0.14.0 adds a software-level ecosystem layer (core `ecosystem`
module: sync groups, effects, designer model, profiles, conflict
handling). This report records the security and safety gates that
layer must not weaken, and the regression checks that guard them.
It is a statement of the gates and of what was **not** done — it
does not invent test results.

Stated plainly at the start:

- **No PC hardware test was done for this release.** Physical
  testing is still pending with Musa01 present.
- **No unsafe SMBus access exists in this build**: no SMBus/I2C
  register write, no PawnIO, no admin service, no driver install.
- **Currently works with ASUS motherboards only. Support for other
  motherboards is coming soon.** No other motherboard receives
  commands.
- Benchmark/performance numbers are reported separately and appear
  nowhere in this report.

## Safety model that must not regress

1. **One eligible controller.** Only the identity-verified ASUS
   AURA controller (`0B05:19AF`) may receive commands, and only
   after identity, ownership and payload validation. Every other
   backend is identification-only. The ecosystem layer plans and
   previews for ineligible devices; it never upgrades one into a
   command target. A registry/database entry is not support, and
   the loader still downgrades any unsupported "supported" claim.
2. **Unknown ownership means no write.** A verified conflict or
   unknown ownership puts only that device into safe mode /
   read-only; queued writes for it are cancelled and ownership is
   released. Other devices keep working. There is no automatic
   resume — the user selects the device again explicitly after
   ownership is verified free.
3. **Vendor apps are never touched.** N/RGB never closes, disables
   or uninstalls Armoury Crate / Aura Sync, iCUE, MSI Center,
   Synapse, G.SKILL Trident Z Lighting Control or any other vendor
   app, and never force-acquires ownership. Companion apps that do
   not control RGB (for example MSI Afterburner / RTSS) are not
   conflicts and are never interfered with; their sensors and GPU
   settings are never touched.
4. **Motherboard fault handling.** A transport/protocol fault on
   the motherboard controller halts motherboard writes with no
   automatic retry and is reported. Ownership failures (conflict /
   ownership doubt) are device-scoped and must not be escalated
   into the global motherboard halt, and a global halt must not be
   used to mask a device-scoped conflict. Reset after a halt is
   Musa01's decision, not an automatic retry loop.
5. **Selection is a safety boundary.** Deselected, undetected,
   DETECTED ONLY, UNSUPPORTED, UNKNOWN and conflicted channels
   never enter an apply/sync plan. Select All, sync groups and
   profile restore cannot open a channel that direct selection
   cannot. Invalid settings (unknown effect, out-of-range
   brightness/speed, unknown direction, malformed colour input)
   reject the whole plan; nothing partial is sent.
6. **Deselect and shutdown are safe.** Deselect cancels pending
   writes and restores previous/default lighting where supported
   (with a warning where it is not); it never turns RGB off as a
   side effect. Shutdown cancels queued writes.
7. **5V and 12V are never interchanged**, in code paths, plans or
   documentation. Header occupancy is never claimed, because it
   cannot be detected electrically.

## RAM-specific gates

- RAM detection reads SMBIOS Type 17 memory-device records
  (manufacturer, part number, capacity, locator) on Windows. No
  admin rights, no register access, no SMBus polling or probing.
- **No RAM brand or module is VERIFIED**, and no physical RAM test
  has been done. Statuses stay exact: CORSAIR is COMPATIBLE only
  through the official iCUE SDK path with iCUE running and owning
  the modules (the SDK is not bundled, as no redistribution licence
  was verified); G.SKILL, Kingston, ADATA, TEAMGROUP, GeIL and
  Patriot are DETECTED ONLY; Crucial and KLEVV are UNSUPPORTED;
  unknown modules are never declared compatible and plain modules
  are not assumed to have LEDs.
- Every physical RAM apply is refused with a clear reason until a
  protocol is verified and physically tested. Simulated applies in
  tests are labelled simulated and are never presented as hardware
  results. The RAM toggle stays disabled with its status shown.
- The ecosystem layer must not become a side door around these
  gates: a sync group, designer look or profile containing RAM
  discloses that N/RGB is not lighting the RAM instead of implying
  control.

## Code-loading, update and input gates

- N/RGB is an offline, per-user Windows app: no account, no
  telemetry, no network features, no auto-update, no plugin system,
  no administrator rights, no installed driver or service.
- No vendor SDK DLL is bundled for any brand; no redistribution
  licence was verified, so the bundling gate stays closed.
- DLL loading is restricted to the application directory and
  System32 (system DLLs loaded with the System32 search flag), so a
  DLL planted beside the EXE or in the working directory is never
  picked up. The security policy module refuses unsigned/unpinned
  DLL loads, relative/UNC/temp/download paths, and unsigned remote
  code; any future updater must pass HTTPS + valid signature +
  pinned SHA-256 + user-initiated gates, or it does not ship.
- Profile/settings file handling refuses path traversal, absolute
  escapes, drive-relative paths, NTFS alternate data streams and
  reserved device names; profile names are validated before they
  become file names. Writes are atomic (temp file + rename) with a
  backup copy for recovery. Text from files or devices is bounded
  and control-character-free before use.
- Legacy research scripts in `src/` are not shipped and are not
  covered by these gates; see `src/README.md`. No OpenRGB code is
  included or linked.

## Regression checks for this release

The following are the checks that guard the gates above. They are
software-level checks (unit tests, mock transports, fake-controller
simulation); passing them proves software behaviour only, never
hardware compatibility.

- Apply/sync planning: only detected + selected + eligible channels
  are planned; RAM, deselected, DETECTED ONLY, UNSUPPORTED,
  UNKNOWN, conflicted and duplicate channels are skipped with
  reasons; invalid settings produce an empty plan with errors.
- Command refusal: skeleton/identification-only backends refuse
  apply/restore without opening a transport (counting mock
  transport); the verified ASUS controller is never claimed by a
  skeleton driver.
- Conflict behaviour: vendor-app-running-only is not a conflict;
  companion apps are never conflicts; verified conflict and unknown
  ownership isolate only the affected device; no automatic resume;
  repeated conflict/recovery cycles behave the same each time.
- Safety faults: motherboard transport/protocol faults halt with
  no retry; ownership failures stay device-scoped and do not halt
  unrelated devices.
- Profiles: strict validation rejects out-of-range/unknown values
  instead of clamping; corrupt profile recovers from backup;
  restore order is detect → validate → selection → ownership →
  apply, and ineligible devices stay ineligible through restore.
- RAM: detection never probes SMBus; physical applies are refused
  with reasons; statuses match the compatibility matrix exactly.
- Security policy: library/plugin/update gates refuse unsigned,
  unpinned, relative, UNC, temp/download and non-HTTPS inputs;
  path helpers refuse traversal and reserved names; hash comparison
  is constant-time.
- UI truthfulness: only detected devices shown, header count equals
  detected count, control-active shown only for eligible control,
  previews labelled as approximations, skips disclosed.

This report deliberately does not state pass counts or timings:
test counts change as suites grow, and the current result is
whatever `ctest` reports when run on the release build. The parent
task records the actual run; a number copied into this document
would go stale and could be mistaken for a fresh result. Likewise,
no benchmark figure is claimed here.

## Still pending / not verified

1. Physical hardware test with Musa01 present (colour/effect/sync
   output, restore, conflict behaviour on the real ASUS board and
   headers) — pending; no PC test was done for v0.14.0.
2. Running this exact build on Windows (including a Defender /
   antivirus scan of the installer before installing) — pending.
   Builds are unsigned; SmartScreen may warn about an unknown
   publisher. Verify `SHA256SUMS.txt`.
3. Real ownership verification behind Check Again on the PC
   backend — until then unknown ownership is reported and safe
   mode stays in place.
4. CORSAIR/iCUE physical test — pending and only with Musa01's
   approval; CORSAIR remains COMPATIBLE (iCUE-dependent), never
   VERIFIED, until then.
5. Non-ASUS motherboard support — coming soon, not in this release,
   no date promised.

## Reporting a problem

Open an issue on the project repository with the app version and
what was observed. Do not include personal data, licence keys or
dumps of other vendors' software, and please do not experiment with
unverified commands on hardware you cannot afford to reset. See
`SECURITY.md`.
