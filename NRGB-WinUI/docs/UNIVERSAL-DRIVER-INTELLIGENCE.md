# NRGB V1.6 — Universal Driver Intelligence Architecture

GPL-3.0 · © Dawood Musa  
Updated: 15 December 2026

## 1. Overview
`UniversalDriverIntelligenceService` and `UniversalHardwareDiscoveryService` (`Services/UniversalDriverServices.cs`, `Models/UniversalDriverIntelligence.cs`) extend V1.5 `DriverInventoryService` and V1.2 `DeviceIntelligenceService` without duplicating device enumeration.

## 2. Universal Hardware Classification
- Motherboard, Chipset, CPU/Platform devices
- Network (Ethernet & Wi-Fi), Bluetooth, Audio, USB Controllers
- Storage Controllers (`SATA/AHCI`, `NVMe`)
- Graphics (`Integrated`, `Dedicated`) — display driver metadata only, GPU RGB writes blocked
- RAM-related metadata — SMBus/SPD RGB writes blocked
- Connected Peripherals & Unknown devices (identified via Hardware IDs; motherboard model is never guessed)

## 3. Coordination & Caching
`DriverCenterController` coordinates `DiscoverDriversAsync`, `RefreshSourceHealth`, `DownloadCandidateAsync`, `CancelDownload`, and `InvalidateCache` (triggered on boot/lifecycle events via `AppController`) with zero background polling.
