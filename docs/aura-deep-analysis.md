# Aura driver deep analysis (2026-12-12, protocol correction)

Method studied from OpenRGB's published protocol behaviour and the
inlart blog's write-up of the same controller family (0B05:19AF,
B850 boards). No third-party code copied; implementation is our own.
Nothing here was tested on Dawood's PC in this pass — code and unit
tests only.

## Verified protocol rules now implemented

1. **EC35 selects the mode per channel type**, not per header:
   fixed/onboard = 0, addressable headers together = 1 (0 only on
   boards with no fixed lights and no RGB header). Static is a
   firmware effect (EC35 mode 0x01), never a direct frame; direct
   (EC35 0xFF + EC40) is only for per-LED streaming and sticks
   until another mode is selected.
2. **EC36 colour only when the mode supports colour.** Static,
   breathing, flashing, chase-fade and chase send EC36 with the
   mask bit of each selected header (Header i = bit i-1, colour
   stored in that same slot, byte 5 + bit*3). Colourless modes —
   rainbow, spectrum-cycle, spectrum-breathing, wave and the other
   spectrum/rainbow variants — send EC35 alone. No EC36 goes out
   for rainbow.
3. **EC3F 0x55 is a save, not a commit.** It preserves the current
   lighting state in board memory so it survives power-off. It is
   not required for an effect change to take effect, and sending
   it on every apply would wear the board flash. Ordinary apply
   and restore therefore never send it; the explicit
   `saveToBoard()` (C++) / `save_to_board()` (Python) API is the
   only sender.
4. **EC40 direct apply bit is 0x10 (1<<4)**, set only on the final
   packet of a channel's frame. It is not 0x80. Byte 2 is
   direct-channel | apply-bit; byte 3 is the start LED (its own
   byte, no offset-high bit in byte 2); byte 4 is the LED count in
   that packet (20-LED chunks). Direct channels: Header i = i-1,
   onboard = 4.
5. **Restore is rainbow via EC35 on both channel types** — no
   EC36 (rainbow is colourless), no EC3F save, no direct frame.
6. **Brightness scales the colour** before sending. Colourless
   firmware effects have no colour to scale, so brightness does
   not change them. **Speed has no verified byte** on this
   controller, so it is never sent blind; firmware effects run at
   controller speed and direct streaming speed is frame rate.

## Config table: ceiling vs configured count

Real B850 table rows (6 bytes each):

```
1e 9f 03 01 00 00
78 3c 00 01 00 00
78 3c 00 01 00 00
78 3c 00 00 00 00
00 00 00 00 03 03
01 f4 00 00 00 00
```

- Byte 0x00–0x01: `1e 9f` Aura magic, verified before any command.
- Byte 0x02 = 3 ARGB headers. Byte 0x03 = 1 RGB (12V) header.
- Byte 0x1B = 0 mainboard (fixed onboard) LEDs on this board.
- Each ARGB header row: **byte 0 = ceiling/max LEDs**
  (`0x78` = 120, stored as `headerMaxLeds`), **byte 1 = LED count
  currently configured on the controller** (`0x3c` = 60, stored as
  `headerConfiguredLeds`). Byte 0 is not the configured count;
  earlier notes claiming a configured count of 5 were wrong.

With the controller configured for 60 LEDs per header, a fan chain
longer than 60 would only light its first part under firmware
effects — consistent with fans lighting only halfway. That cause
is still a hypothesis until confirmed on the PC; no command is
derived from it.

## Resize: what it can and cannot do

- LED count per header is a **user setting saved in the app**
  (the board cannot read strip/fan length). Before any resize it
  mirrors the controller-configured count (60 on this board).
- **Direct/streaming frames use the user-set count**, up to the
  header ceiling (120).
- **Firmware-effect length comes from the controller config**
  (the configured count above). No verified packet exists to push
  a new LED count to the controller for firmware effects, so no
  such packet is invented. If a chain is longer than the
  configured count, firmware effects may still stop at that count
  until a verified way to change it is found.

## Checked and already correct

- Detection: usage page 0xFF72 / usage 0x00A1 only, firmware
  (EC82) + config table (ECB0) identity before any write.
- Mask-slot colour placement (slot N for mask bit N).
- Conflict: Armoury Crate / LightingService / OpenRGB running
  makes the device read-only; companion apps never conflict.
- RAM is never touched; no SMBus code exists.
- The Python driver (`src/devices.py`) mirrors the C++ rules:
  EC36 only for colour modes, EC40 apply bit 0x10, no EC3F on
  apply/restore, explicit `save_to_board()`, same config parse.

## Honest limits

- Header occupancy (fan/strip plugged in) cannot be detected;
  the ARGB data line is one-way.
- Shutdown effect is never written; only explicit user action
  may change power-off lighting.
- Still only a PC test with Dawood present can confirm: that
  EC35-only rainbow visibly moves on his fans, that static colour
  lands on the intended header, whether direct frames past the
  configured 60 LEDs light the rest of a longer chain (the
  half-lit fans), and that `saveToBoard()` really preserves state
  across power-off. No lighting command will be sent until then.
