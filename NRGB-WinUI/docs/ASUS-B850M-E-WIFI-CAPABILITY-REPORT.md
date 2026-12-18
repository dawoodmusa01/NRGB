# ASUS TUF GAMING B850M-E WIFI — V2.2 Capability Report

## Official Motherboard Identification
- **Manufacturer**: ASUS
- **Model**: `TUF GAMING B850M-E WIFI`
- **Form Factor / Platform**: micro-ATX (9.6" x 9.6"), AMD AM5 Socket, AMD B850 Chipset
- **Supported OS (Official Spec)**: Windows 11 (22H2 & later), Windows 10 64-bit (21H2 & later)
- **Official Documentation Source**: `https://www.asus.com/motherboards-components/motherboards/tuf-gaming/tuf-gaming-b850m-e-wifi/techspec/`

## Documented RGB Interfaces & Headers
- **Onboard Headers**: `3x Addressable RGB Gen 2 headers` (5V / Data / Ground)
- **Non-Addressable 12V RGB Headers**: None documented on this model

## Controller & Protocol Verification Status
- **RGB Controller Identity**: USB HID `0B05:19AF`, reported by the
  engine detect on the owner's own PC for this exact board.
- **Capability Status**: `VERIFIED` — owner-tested operations only
  (reconciled 2026-12-16; this supersedes the earlier
  `PENDING CAPTURE` wording, which predated the owner's test).
- **Verified scope**: engine-authorised onboard/ARGB channels on
  this exact board, engine-reported effects, colour, brightness
  and speed, confirmed by `appliedChannels`.
- **NOT VERIFIED**: third ARGB header (unused), streamed-effect
  smoothness, and every other ASUS board — those stay zero-write /
  catalogue-only until separately tested. VID/PID alone never
  promotes another board.
