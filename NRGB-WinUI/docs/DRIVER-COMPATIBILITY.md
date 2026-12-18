# NRGB V1.5 — Motherboard, Chipset & Multi-Brand Compatibility

GPL-3.0 · © Dawood Musa  
Updated: 15 December 2026

## 1. Exact Model & Revision Matching
`MotherboardCompatibilityDatabase` (`Models/DriverCenter.cs`) matches exact motherboard model strings and hardware revisions across **ASUS**, **MSI**, **GIGABYTE**, and **ASRock** on **AMD AM5**, **AMD AM4**, and **Intel** desktop platforms.
- **Priority Reference System**: `ASUS TUF GAMING B850M-E WIFI` (`AMD AM5` / `AMD B850`, `Rev 1.xx`) — the only model with `ModelSpecificVerified = true` (paired with USB HID `0B05:19AF`).
- **Scope Rule**: One verified model never implies whole-brand or whole-platform compatibility.

## 2. Multi-Brand Driver vs. RGB Separation
- **ASUS / MSI / GIGABYTE / ASRock**: Motherboards and onboard controllers (LAN, Wi-Fi, Bluetooth, Audio, USB) are inventoried separately from RGB write permissions.
- **Corsair / G.SKILL / Kingston / TeamGroup RAM**: Memory modules are enumerated for hardware identification only; SMBus/SPD RGB writes remain `BLOCKED` in NRGB, and third-party RGB software is never auto-installed or modified.
- **NVIDIA / AMD Graphics**: Display driver versions and signatures are reported accurately; GPU RGB I2C writes remain `BLOCKED`.

## 3. V1.6 Universal Matching
- `DriverMatchingEngine` enforces exact model/revision, Hardware ID, and Compatible ID priority without broad manufacturer guessing.
