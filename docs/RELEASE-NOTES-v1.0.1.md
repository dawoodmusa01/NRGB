# N/RGB v1.0.1 — Release Notes (2026-12-13)

Backend audit release. Design and backend protocol (1.0) unchanged.

## Fixes
- No phantom onboard zone: the onboard channel is listed only when
  a discovered probe counted mainboard LEDs. On a board with
  0 onboard LEDs only the probed ARGB headers are exposed, and the
  driver starts with nothing selected.
- 12V RGB headers are detected-only in the ASUS header-command
  gate: counting a 12V header never authorizes a 12V command.
- Packet safety: EC35 mode channel is range-checked, a fifth
  header key cannot alias the onboard direct channel, an unprobed
  header has no effect channel, and all packets are validated
  before the device opens — failures send nothing instead of a
  partial write or a silent skip reported as success.
- Implausible probe topology lists no controllable channels.

## Verification status
- Backend unit tests: ctest 17/17 (mock/fake-controller tests prove
  software behaviour only, not hardware compatibility).
- Physical fan colour: NOT VERIFIED. No PC test and no colour
  command were done for this build; the owner Apply test is still
  pending. ASUS-only truth, RAM detected-only/grey, MSI/Gigabyte/
  ASRock detected-only and Colorful unknown are unchanged.
