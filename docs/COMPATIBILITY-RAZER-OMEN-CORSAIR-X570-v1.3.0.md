# N/RGB v1.3.0 — Razer / HP OMEN / Corsair / ASUS X570 compatibility

Date: 2026-12-13 · Owner: Musa01 · Copyright © Dawood Musa, GPL-3.0

Statuses are exactly: VERIFIED / COMPATIBLE / DETECTED ONLY /
UNSUPPORTED / NOT VERIFIED. Detection is never proof of control.
No fake Apply: a command is only reported sent when the official
SDK path accepted it, and VERIFIED still requires a physical test
on the real device with the owner present.

## Summary

| Hardware | Status | Control path today |
| --- | --- | --- |
| ASUS TUF GAMING B850M-E WIFI (Aura 0B05:19AF) | VERIFIED | Direct USB HID driver (unchanged) |
| ASUS PRIME X570-P / -P/CSM / -PRO / -PRO/CSM | COMPATIBLE | Board profiles from ASUS published specs (1x 5V ARGB Gen2 + 2x 12V RGB headers). Exact controller VID/PID and onboard zones NOT VERIFIED, control disabled until physical test on the real board |
| Razer Chroma keyboard / mouse / headset / mousepad | COMPATIBLE | Official Razer Chroma SDK REST driver (new in v1.3.0). Requires Razer Synapse with Chroma Connect running. Physical test pending |
| Corsair Vengeance RGB Pro / Pro SL / Vengeance RGB / Dominator RGB RAM | COMPATIBLE | Official iCUE SDK path. Requires iCUE running with SDK enabled and the Corsair SDK DLL present (not bundled, Corsair licence). Physical test pending |
| HP OMEN keyboard | DETECTED ONLY | No public HP SDK. OMEN Gaming Hub / Light Studio is proprietary. No command is sent |
| Other RAM brands (G.SKILL, Kingston, ADATA, TEAMGROUP, GeIL, Patriot) | DETECTED ONLY | SMBus controllers; no verified safe SMBus write path |
| Crucial / KLEVV RGB RAM | UNSUPPORTED | No verified control path established |

## Razer Chroma (new driver)

- Identification: 25 exact-model Razer records (BlackWidow, Huntsman,
  DeathAdder, Basilisk, Viper, Goliathus Chroma) by public VID/PID,
  DETECTED ONLY at the HID level. Headset is a Chroma SDK device
  class; no headset PID is claimed without evidence.
- Control: `RazerChromaRestDriver` speaks the official Chroma SDK
  REST API on localhost (Synapse/Chroma Connect must be running).
  Static colour and off are implemented; colour is scaled by
  brightness. Custom per-key matrices are not claimed: zone layouts
  per model are not verified here.
- If Synapse is not running, apply fails with a clear error. Nothing
  is reported as sent.
- Direct USB HID protocol control is NOT implemented: it is
  undocumented, and copying another project's protocol work would
  break this project's clean-room rule.

## Corsair Vengeance RGB Pro RAM

- Detection: SMBIOS Type 17 part-number classification. v1.3.0 fixes
  the missing `CMW` prefix (Vengeance RGB Pro DDR4 kits such as
  CMW16GX4M2C3200C16); `CMH` (Pro SL / DDR5), `CMT`, `CMP` were
  already recognised.
- Control: COMPATIBLE through the official iCUE SDK only. iCUE must
  be running, own the modules, and have SDK/third-party control
  enabled. The SDK DLL is Corsair's software under Corsair's terms
  and is not bundled in N/RGB; the driver looks for it at runtime
  and refuses cleanly when it is absent. No SMBus write exists.
- ASUS Armoury Crate can also control these modules through
  Corsair's own iCUE plug-in; that is Corsair/ASUS software, not an
  N/RGB control path, and N/RGB never terminates iCUE or Armoury
  Crate.

## HP OMEN keyboard

- HP publishes no RGB SDK for OMEN keyboards. OMEN Light Studio /
  OMEN Gaming Hub control is proprietary, and the laptop 4-zone
  interface is firmware WMI, not a documented third-party API.
- N/RGB therefore adds an `hp-omen` identification family (HP vendor
  ID, keyboard category, no exact PID claimed) and conflict
  detection for OMEN Gaming Hub. Status DETECTED ONLY: the keyboard
  keeps its own OMEN/Fn lighting, N/RGB sends no command.
- Some OMEN and Razer devices expose Windows Dynamic Lighting
  (HID LampArray). That path is documented by Microsoft but is
  NOT VERIFIED in N/RGB yet; it is the honest next step for OMEN,
  not a claim made today.

## ASUS PRIME X570 family

- Profiles already shipped in v1.1.0 stay COMPATIBLE, not VERIFIED:
  header counts come from ASUS published specifications, the exact
  Aura controller identity on these boards is NOT VERIFIED, and no
  command is sent from the profile alone. CSM and non-CSM models
  are separate profiles and are never assumed identical.
- To verify: plug the board in, confirm the controller VID/PID and
  probe, test each header with the owner present, then promote.

## What still needs the owner's PC

1. Razer: install Synapse + Chroma Connect, plug a Chroma device,
   apply static/off from N/RGB, confirm visually.
2. Corsair: iCUE running + SDK enabled + SDK DLL present, apply to
   Vengeance RGB Pro, confirm visually.
3. X570: physical board test per header.
4. OMEN: check whether the exact keyboard appears in Windows
   Settings > Personalization > Dynamic Lighting; that decides the
   LampArray route.
