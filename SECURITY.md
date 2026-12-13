# Security policy

N/RGB is an offline Windows app by Musa01. It has no account, no
telemetry, no network features and no auto-update. It runs per-user
without administrator rights and installs no driver or service.

## Safety model (summary)

- Only the verified ASUS AURA controller (`0B05:19AF`) may receive
  commands, and only after identity, ownership and payload
  validation. Every other backend is identification-only.
- Unknown ownership means no write. There is no automatic resume
  after a conflict; the user selects the device again explicitly.
- Vendor RGB applications are never closed, disabled or uninstalled.
- A motherboard-controller transport/protocol fault halts all
  motherboard writes with no automatic retry.
- RAM/SMBus control is out of scope: no RAM writes, no PawnIO, no
  admin service.
- No vendor SDK DLL is bundled (no redistribution licence verified).
  DLL search is restricted to the application directory and System32.
  Unsigned remote code, plugins and updates are refused by policy
  gates (signature + pinned SHA-256, HTTPS, user-initiated only).
- Legacy research scripts in `src/` are not shipped and are not
  covered by these gates; see `src/README.md`.

## Reporting a problem

Open an issue on the project repository describing the problem, the
app version (see the `VERSION` file / About page) and what you
observed. Do not include personal data, licence keys or dumps of
other vendors' software. Hardware behaviour reports should state the
exact motherboard/controller and whether a vendor RGB app was
running; please do not experiment with unverified commands on
hardware you cannot afford to reset.

## Supported versions

Only the latest release is supported. Pre-release builds are not
hardware-verified until `docs/HARDWARE-MATRIX.md` says so with a
date; treat colour control on real hardware as an experiment until
then.
