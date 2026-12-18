# NRGB V1.5 — Driver Center Architecture

GPL-3.0 · © Dawood Musa  
Updated: 15 December 2026

## 1. Purpose & Responsibility Separation
NRGB V1.5 Driver Center extends the preserved V1.1 Native WinUI foundation and V1.2–V1.4 `DeviceIntelligenceService` architecture without duplicating device discovery or mixing driver inventory with RGB control:
- **Driver Inventory (`DriverInventoryService`, `DriverCenterController`)**: Read-only Windows PnP / CIM (`Win32_PnPSignedDriver`, `Win32_BaseBoard`, `Win32_OperatingSystem`) enumeration, INF/Hardware ID/Instance ID metadata, and provider classification (distinguishing Windows generic inbox drivers from manufacturer-specific packages).
- **RGB Control Separation (`DriverDetectionService`, `DriverDependencyResolver`)**: Correlates `DeviceIntelligenceService.Discover` records without granting RGB write access from driver presence alone. RAM (`SMBus`/`SPD`) and GPU (`I2C`) RGB writes remain strictly blocked.
- **Opt-In Update Policy (`DriverUpdatePolicy`)**: Default behavior is strictly read-only (`Scan`, `Identify`, `Compare`, `Explain`, `Report`). No automatic downloads, installs, replacements, uninstalls, or rollbacks are performed.

## 2. Core Components
- **Models (`Models/DriverCenter.cs`)**: `DriverRecord`, `DriverVersionInfo`, `DriverPackageMetadata`, `DriverProvider`, `DriverCategory`, `DriverSignatureStatus`, `DriverCompatibilityStatus`, `MotherboardChipsetEntry`, `MotherboardCompatibilityDatabase`, `DriverSourceEntry`, `DriverSourceRegistry`, `DriverUpdateAuditRecord`, `DriverDiagnosticsReport`.
- **Services (`Services/DriverCenterServices.cs`, `Services/DriverCenterController.cs`)**: `DriverInventoryService`, `DriverDetectionService`, `DriverVersionService`, `DriverDependencyResolver`, `DriverCompatibilityAnalyzer`, `DriverUpdatePolicy`, `DriverDiagnosticsService`, `DriverCenterController`.
- **UI (`Pages/DriverCenterPage.xaml`, `Pages/DriverCenterPage.xaml.cs`, `MainWindow.xaml*`)**: Native WinUI 3 Driver Center page with Overview, Search & Filters (category, manufacturer, status), Motherboard & Chipset panel, Device Inventory, Selected Device Metadata, Official Manufacturer Sources, and Redacted Diagnostics & Update History.

## 3. V1.6 Universal Driver Intelligence Extension
- Extended with `UniversalHardwareDiscoveryService`, `MicrosoftDriverDiscoveryProvider`, `OfficialOemSourceProvider`, `DriverMatchingEngine`, `DriverCatalogService`, `DriverDownloadManager`, `DriverBackupService`, `DriverRestoreService`, and `OfflineDriverAssistant`.
