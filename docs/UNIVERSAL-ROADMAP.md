# N/RGB — Universal Engine Roadmap P1–P10

ASUS-first, universal-later. Compatibility statuses are exactly
five: **VERIFIED / COMPATIBLE / DETECTED ONLY / UNSUPPORTED /
NOT VERIFIED**. A phase moves up only with exact-hardware physical
verification; detection alone never enables a write.

| Phase | Scope | Status | Truth today |
|---|---|---|---|
| P1 | ASUS verified HID controller (TUF B850M-E WIFI) | VERIFIED | Static/breathing hardware-verified, both ARGB headers; streamed effects await owner Apply test |
| P2 | Streaming lighting engine (Wave/Comet/Gradient/Color Cycle/per-LED/custom) | COMPATIBLE | Implemented + software-tested; hardware look NOT VERIFIED |
| P3 | ASUS board profiles (PRIME X570-P, X570-P/CSM, X570-PRO, X570-PRO/CSM) | COMPATIBLE | Profiles from published specs (1x ARGB Gen2, 2x RGB 12V); physical test NOT VERIFIED, control disabled |
| P4 | Automatic protocol engine (HID > verified SMBus > licensed SDK > detection only) | COMPATIBLE | Selection logic implemented/tested; only USB HID verified; no blind SMBus writes |
| P5 | Safety manager (conflict/ownership/SAFE MODE/rollback) | COMPATIBLE | Implemented; vendor apps never terminated; unknown = READ-ONLY |
| P6 | MSI adapter verification | DETECTED ONLY | Exact-controller physical verification pending |
| P7 | Gigabyte adapter verification | DETECTED ONLY | Exact-controller physical verification pending |
| P8 | ASRock adapter verification | DETECTED ONLY | Exact-controller physical verification pending |
| P9 | Colorful adapter identification | NOT VERIFIED | No verified identification/control path |
| P10 | Universal release | NOT VERIFIED | Pending P6–P9; labels stay truthful until then |

GPU sits beside the roadmap: detection is real (SetupAPI), the
EVGA GeForce GTX 960 is DETECTED ONLY, and GPU lighting control
needs an exact model + documented/official interface + physical
test before any claim.
