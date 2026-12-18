# NRGB V1.2 & V1.4 — Device Intelligence & Cross-Brand Adapter Architecture

GPL-3.0 · © Dawood Musa  
Updated: 15 December 2026

## 1. Version Identity
- **NRGB V1.1**: Preserved Native WinUI foundation (all pages, controls, services, `EffectRegistry`, safety gates, and Neuro Engine IPC).
- **NRGB V1.2 (Phase 1)**: Centralized Device Intelligence (`Models/DeviceIntelligence.cs`, `Services/DeviceIntelligenceService.cs`).
- **NRGB V1.4 (Phase 3)**: Cross-Brand RGB Ecosystem (`Services/ManufacturerAdapters.cs`).

## 2. Phase 1 — Centralized Device Intelligence
- **`DeviceCapabilityRecord`**: Single authoritative record per discovered device/controller containing Manufacturer, Model, HardwareRevision, `DeviceCategory` (`Motherboard`, `Ram`, `FansAndStrips`, `Controller`, `Peripheral`), InterfaceType, DetectionMethod, Vid/Pid, SupportedZones, SupportedEffects, ColourFormat, capability flags (`SupportsBrightness`, `SupportsSpeed`, `SupportsDirection`, `SafeReadSupported`, `SafeWriteSupported`), ProtocolVersion, `CapabilityStatus`, ConfidenceScore, VerificationEvidence, Limitations, AdapterId, Present, Active, and ControllerKey.
- **Statuses**: `VERIFIED`, `COMPATIBLE`, `DETECTED ONLY`, `UNSUPPORTED`, `EXPERIMENTAL`, `PENDING CAPTURE`, `NOT VERIFIED`, `BLOCKED`. Detection never implies write capability (`CanControl` requires `Present && Active && SafeWriteSupported` and status `Verified` or `Experimental`).
- **`DeviceIdentifierMatcher`**: Enforces strict 4-hex-digit USB VID/PID validation, exact `0B05:19AF` verification for the owner's ASUS board, duplicate device disambiguation (`#2`, `#3`), and zero protocol guessing when IDs are absent.
- **`DeviceIntelligenceService`**: Caches `DetectResult` -> `IReadOnlyList<DeviceCapabilityRecord>` and invalidates only on boot or hardware lifecycle events (`HandleLifecycleAsync`) to avoid polling overhead.

## 3. Phase 3 — Manufacturer Adapter Layer & Conflict Guard
- **`IManufacturerAdapter`**: Uniform contract (`AdapterId`, `BrandName`, `SupportedCategories`, `CanHandle`, `BuildRecord`, `EnumerateZones`, `EnumerateEffects`, `ConvertColour`, `TryReadState`, `ApplyStateAsync`, `GetDiagnostics`). Core UI and `CrossBrandSyncEngine` interact only through this interface.
- **Registered Adapters**:
  - `AsusMotherboardAdapter`: Authorizes writes strictly for verified `0B05:19AF` (`ASUS TUF GAMING B850M-E WIFI`); other ASUS boards stay `DETECTED ONLY` / `COMPATIBLE` (zero-write).
  - `CorsairHardwareAdapter`: Discovers Corsair controllers/peripherals; remains `NOT VERIFIED` / `DETECTED ONLY` (zero-write) until hardware capture and owner verification.
  - `GSkillRamAdapter`: Discovers G.SKILL RAM modules; strictly `BLOCKED` (zero-write, no SMBus/SPD writes).
  - `RazerPeripheralAdapter` (`razer-pending-capture`): Razer mouse/keyboard identity/detection scaffold only (VID `1532`, catalogue VID/PID naming); always `PENDING CAPTURE`, no zones/effects/packets, zero-write until a capture is verified on real Razer hardware.
  - `GenericDeviceAdapter`: Handles `MS68` (`PENDING CAPTURE`, zero-write), `Model O` (`PENDING CAPTURE`, zero-write), GPUs (`BLOCKED`), and unverified boards (`DETECTED ONLY` / `UNSUPPORTED`).
- **`CrossBrandSyncEngine.PlanSync`**: Partitions discovered devices into `Participating` (verified/authorized only) vs. `Excluded` (with explicit human-readable reasons), ensuring unsupported or blocked hardware never receives writes during multi-device sync.
- **`ConflictGuard`**: Enforces exclusive controller ownership per `ControllerKey` across adapters and detects `SafeMode` conflicts with third-party RGB software without ever terminating external processes.

## 4. V1.5 Driver Center Integration
- `DriverDetectionService` correlates `DeviceIntelligenceService.Discover` with Windows PnP driver records without duplicating device discovery.
- `DriverDependencyResolver` respects `ConflictGuard` and `IManufacturerAdapter` boundaries, keeping RAM (`SMBus`/`SPD`) and GPU (`I2C`) RGB writes strictly blocked while reporting driver inventory honestly.

## 5. V1.6 Universal Driver Coordination
- `UniversalDriverIntelligenceService` correlates `DriverInventoryService` and `DeviceIntelligenceService` without duplicating hardware discovery.
