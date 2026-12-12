# Contributing to N/RGB

N/RGB is GPL-3.0 (see `LICENSE`). By contributing you agree your
contribution is licensed under GPL-3.0 and the copyright/credit
notice is kept.

## Ground rules (non-negotiable)

1. **Honest status.** Implemented, software-tested and
   hardware-verified are three different claims. Never label a
   device supported without a dated entry in
   `docs/HARDWARE-MATRIX.md` from a real hardware test. Identification
   (VID/PID recognition) is not support.
2. **Clean-room only.** Do not copy code from OpenRGB or any vendor
   SDK. Published protocol facts may be studied; code must be
   original. No vendor DLL may be bundled without a verified
   redistribution licence (see `docs/BACKENDS-AND-SDK.md`).
3. **Safety first.** Unknown ownership = no write. No auto-resume
   after conflict. Vendor apps are never terminated. Motherboard
   faults halt writes with no retry. RAM/SMBus stays out of scope.
4. **English only** in the app, installer and public docs. The N logo
   and the name N/RGB everywhere.
5. **Optional means off by default.** Startup, tray, desktop shortcut
   and any new opt-in start disabled.
6. **Tests must not be weakened** to make a change pass. Add checks
   for new behaviour; mock/simulation tests prove software behaviour
   only, never hardware compatibility.

## Building and testing

See `BUILD-WINDOWS.txt` and `docs/DEVELOPER.md`. Before submitting:

```text
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DNRGB_WARNINGS_AS_ERRORS=ON
cmake --build build
ctest --test-dir build --output-on-failure
python3 tools/audit_release.py
```

Run the same in Debug. If you bump the version, follow the checklist
in `installer/README.md` (VERSION file first, then the literal
copies, then release notes) — `tools/audit_release.py` verifies the
copies agree.
