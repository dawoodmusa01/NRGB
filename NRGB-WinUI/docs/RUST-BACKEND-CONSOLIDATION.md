# NRGB V2.0 — Complete Rust Backend Consolidation & C# Retirement Matrix

## Status Legend
`PASS` · `FAIL` · `BLOCKED` · `NOT RUN` · `NOT VERIFIED` · `PENDING`

## C# Service Classification & Migration Matrix

| C# Component | Responsibility | Rust Crate Equivalent | Current Status | Retirement Gate |
|---|---|---|---|---|
| `Pages/*`, `Controls/*`, `MainWindow.*`, `App.xaml*` | Native WinUI 3 UI & presentation | Permanent C# / WinUI 3 | `PASS` (preserved) | Never retired |
| `SingleInstance.cs`, `WindowStateStore.cs`, `TrayService.cs` | Windows app lifecycle & tray | Permanent C# / WinUI 3 | `PASS` (preserved) | Never retired |
| `RustCoreBridge.cs` | Thin FFI interop & fallback | `nrg-ffi` (`nrg_ffi.dll`) | `FFI INTEGRATED` / `PENDING` Windows build | Permanent interop |
| `DriverMatchingEngine` | Driver matching & scoring | `nrg-driver-matching` | `RUST IMPLEMENTED` / `C# FALLBACK` | `PENDING` Windows parity |
| `DriverInventoryService` | PnP/BIOS/OS inventory | `nrg-hardware` | `RUST IMPLEMENTED` / `C# FALLBACK` | `PENDING` Windows PnP test |
| `DriverDetectionService`, `DriverVersionService`, `DriverCompatibilityAnalyzer`, `DriverDependencyResolver`, `DriverDiagnosticsService`, `DriverCenterController` | Driver intelligence & diagnostics | `nrg-driver-intelligence` | `RUST IMPLEMENTED` / `C# FALLBACK` | `PENDING` Windows parity |
| `DriverUpdatePolicy` | Install safety lock (`Allowed=false`) | `nrg-security` | `RUST IMPLEMENTED` / `C# FALLBACK` | Retained in both |
| `DriverDownloadManager`, `DriverCacheManager`, `OfficialDriverTransport` | HTTPS acquisition & ZIP/SHA-256 | `nrg-transport` + `nrg-security` | `RUST IMPLEMENTED` / `C# FALLBACK` | `PENDING` Windows runtime |
| `DriverBackupService`, `DriverRestoreService`, `DriverRecoveryManager`, `OfflineDriverAssistant` | Backup export, restore guidance, offline verify | `nrg-transport` | `RUST IMPLEMENTED` / `C# FALLBACK` | `PENDING` Windows `pnputil` test |
| `EffectRegistry`, `LightingEngineV2`, `ManufacturerAdapters`, `ConflictGuard`, `CrossBrandSyncEngine` | 19 RGB effects, adapters, sync, conflicts | `nrg-rgb-engine` | `RUST IMPLEMENTED` / `C# FALLBACK` | `PENDING` hardware verification |
| `SettingsStore.cs`, `ProfileDocumentStore.cs`, `AtomicFileStore.cs`, `SafePath.cs` | Local user settings & profile persistence | `nrg-core` (partial) | `C# FALLBACK` | `PENDING` future stage |

## Honest Verification Summary (Linux Host)
- `cargo fmt`, `cargo clippy`, `cargo test`: `BLOCKED` (`rustc`/`cargo` not installed).
- `dotnet build NRGB.WinUI.csproj -c Release -p:Platform=x64`: `BLOCKED` (`dotnet` / Windows App SDK not installed).
- Live Windows PnP, Driver Store, UI runtime, and physical RGB hardware: `NOT VERIFIED` / `NOT RUN`.
- C# fallback retirement: **HOLD / PENDING** until Rust compilation, FFI runtime parity, and Windows 10/11 x64 verification pass.

## V2.1 Qualification Status
- **Static Contract & Consolidation Checks**: `PASS`.
- **Windows 10/11 x64 Rust + WinUI Compilation & FFI Parity**: `BLOCKED` on Linux host; run `tools/windows-v2.1-qualify.ps1` on Windows 10/11 x64.
- **C# Fallback Retirement**: `PENDING` (`RETAIN` all C# fallbacks until Windows runtime parity and physical hardware verification pass).
