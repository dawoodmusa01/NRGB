# OpenRGB Aura method vs N/RGB — gap analysis (2026-12-13)

Source read as text only: OpenRGB public source (GitLab
CalcProgrammer1/OpenRGB), `Controllers/AsusAuraUSBController/`,
HEAD 8e12f5b (2026-12-12). No OpenRGB code was copied (GPL-2.0-or-later);
only the protocol/method was understood and reimplemented in our own code.
This supersedes the effect-channel claim in `aura-deep-analysis.md`.

Board in question: ASUS TUF GAMING B850M-E WIFI, AURA controller
0B05:19AF (usage FF72/00A1), firmware AULA3-AR32-0309, 3 ARGB headers,
60 LEDs configured / 120 max per header, 0 onboard LEDs.

## Gaps found and fixed

1. **Onboard zone with 0 LEDs blocked everything.**
   OpenRGB only creates the mainboard/fixed zone when total mainboard
   LEDs > 0; a zone with 0 LEDs is skipped in update. We selected a
   phantom onboard channel and refused the whole apply.
   Fix: backend partitions selected channels into effective/skipped,
   driver skips the empty onboard zone, UI aliases the Motherboard
   card/zone toggle to the header channels when onboard is absent.
   Banner only when no selected channel has lights.
   Side-effect check: mock flow onboard 0 + 3 headers applies to the
   3 headers, Synced on headers only; onboard-only selection still
   sends nothing.

2. **Effect-channel numbering was wrong (main suspect for stuck fans).**
   OpenRGB: channels are per zone and firmware-dependent. AULA3-AR32:
   headers 0,1,2, onboard after them. Other firmware: onboard 0,
   headers follow; no onboard, headers from 0. We sent every header's
   effect mode to channel 1 (per-type), so on Dawood's AR32 board all
   headers' modes landed on header 2's channel.
   Fix: firmware-aware `auraEffectChannel()`.
   Side-effect check: simulation asserts mode packets on channels
   0,1,2 for the 3 headers, never channel 3 (absent onboard), for
   both AR32 and non-AR32 numbering cases.

3. **Direct-mode apply bit was wrong.**
   OpenRGB: apply flag 0x80 on the final EC40 packet; 0x10 is the
   >255-LED offset-overflow flag. We used 0x10 as apply.
   Fix: 0x80 in both direct packet builders.
   Side-effect check: direct at configured 60 LEDs covers all 60
   (not half), exactly one apply bit, on the last packet.

4. **Missing Gen1 select packet.**
   OpenRGB sends EC 52 53 00 01 once when the mainboard controller is
   opened, before effect/direct packets. We never sent it.
   Fix: sent at the start of every apply/restore/save session (our
   sessions are short-lived, open-per-apply).
   Side-effect check: simulation counts exactly one Gen1 per apply.

5. **Colour packet (EC36) skipped for colourless modes; slot offset.**
   OpenRGB SetMode always sends EC35 then EC36 for the zone, colour
   bytes zero for colourless modes; EC36 slots are global (onboard
   zone occupies the first slots, header i at slot
   mainboardLeds + i - 1). We skipped EC36 for rainbow-type modes and
   always used header slot i - 1.
   Fix: per-zone EC35 + EC36 always, global slot offset, per-header
   colour overrides kept.
   Side-effect check: rainbow sequence is Gen1 + EC35 + zero-colour
   EC36; static colour lands only in the selected header's slot.

6. **Missing firmware effects 0x10–0x13.**
   OpenRGB mode table includes Gentle Transition (16), Wave
   Propagation (17), Wave Propagation Pause (18), Red Pulse (19).
   Added to our effect table (UI still shows the design's four).

## Compared, already correct / deliberate differences

- **Commit/save:** OpenRGB sends EC 3F 55 only on manual save
  (DeviceSaveMode), never on ordinary apply. Same in ours; explicit
  `saveToBoard()` only. No flash wear from normal apply.
- **Shutdown effect:** OpenRGB sets it only on the fixed/onboard zone
  during save. Dawood's board has no onboard zone; not sent. The
  Electron UI has no save button (design unchanged), so save/shutdown
  remain backend-only — disclosed, not faked in UI.
- **LED count / resize:** OpenRGB addressable zones default to 0 LEDs
  and are resized manually in its UI; there is no hardware resize
  packet — the count only shapes direct frames. Ours uses the
  controller-configured count (60) by default, user resize stored
  locally, direct frames follow it. If the configured count were
  wrong (the earlier 5-LED half-lit state), the Electron design has
  no resize control; backend resize exists but is not wired to UI
  because the design must not change. Disclosed gap.
- **Speed/direction:** OpenRGB exposes no speed/direction for Aura
  mainboard modes. Ours sends no guessed speed byte. Same result.
- **Direct mode:** EC35 0xFF then EC40 frames, 20 LEDs/packet,
  direct channels onboard 4, header i = i - 1. Matches.
- **Config table:** response+4, ARGB count at 0x02, mainboard LEDs
  at 0x1B. Matches. RGB-header count: OpenRGB reads 0x1D and zeroes
  it when total mainboard LEDs are fewer; we read the physical count
  at 0x03 (1 on this board). No command depends on it; display only.
- **Restore:** rainbow firmware effect on selected zones only, empty
  onboard skipped, never EC3F, unselected headers untouched (we do
  not overwrite vendor lighting on deselected zones).

## Verification (no PC colour command sent)

- ctest 16/16 on native build, including new side-effect simulation
  checks (onboard 0 + 3 headers, direct 60-LED coverage, Gen1 once,
  no EC3F on apply, deselect sends nothing, write failure stops
  without retry).
- Electron typecheck + build pass; mock-backend flow test with
  onboard 0 + 3 headers passes.
- Windows backend cross-built (MinGW), Electron Windows portable
  rebuilt. Real fan colour remains for Dawood's own PC test.
