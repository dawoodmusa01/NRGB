# Legacy Python research scripts — not shipped

These files are the original 2026-12-12 probe-era research scripts.
They are kept for history and reference only. They are **not** part of
the N/RGB app, are not packaged in the installer or the portable
build, and do not have the app's safety gates (ownership/conflict
checks, safe mode, packet validation, auto-stop).

| File | What it is | Sends commands? |
|---|---|---|
| `probe.py` | Read-only AURA firmware/config + mouse config probe | No LED writes (reads only) |
| `hidwin.py` | Minimal Windows HID helper used by the probe scripts | Library only |
| `devices.py` | Early device catalogue for the prototype | No |
| `noor_argb.py` | Superseded v1 tkinter prototype (its internal version string is stale and unrelated to the app version) | **Yes** — it is a full prototype controller |
| `aura_test.py` | One-off colour test from the probe session | **Yes** — real colour commands plus EC3F 0x55 save-to-board, which the current app never sends on an ordinary apply |

Rules:

- Do not run `aura_test.py` or `noor_argb.py` casually. `aura_test.py`
  refuses to run without `--owner-present-i-understand`; only the
  hardware owner, physically present, may run it as a deliberate
  experiment.
- New work goes in the C++ core (`cpp/`), never here.
- Nothing in this folder may be used to claim hardware support.
  Hardware status lives in `docs/HARDWARE-MATRIX.md`.
