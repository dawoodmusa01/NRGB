# NRGB Rust Core Architecture

NRGB V1.7 introduces a gradual, non-destructive Rust Core workspace under `rust/` while preserving the Native WinUI 3 (.NET 8) UI, visual identity, and C# fallback services.

## Workspace Crates (`rust/crates/`)

1. `nrg-core`: `NrgErrorCode`, `CancelToken`, `is_safe_filename` (path traversal & reserved-name guard).
2. `nrg-hardware`: `DeviceCategory`, `CapabilityStatus`, `HardwareDeviceRecord`, `HardwareInventory`, `deduplicate_devices`, `identify_manufacturer`.
3. `nrg-driver-intelligence`: `DriverSignatureStatus`, `DriverCatalogEntry`, `DriverCatalogSnapshot`, `validate_remote_catalog` (schema, rollback, expiration, signature checks).
4. `nrg-driver-matching`: First migration target — `match_driver`, `compare_driver_versions`, `has_ambiguous_top_match` with 1-to-1 parity to C# `DriverMatchingEngine`.
5. `nrg-rgb-engine`: 12 core + 7 extended effects (`19` total), capability verification, unsafe SPD/firmware write blocking, and cancellation.
6. `nrg-security`: Strict V1.5.1–V1.7 safety lock (`AUTOMATED_DRIVER_INSTALL_ALLOWED = false`), HTTPS allowlist (`17` official OEM/Microsoft domains), HTML error-page detection.
7. `nrg-transport`: Download-only request validation (`MAX_PACKAGE_BYTES = 512 MiB`).
8. `nrg-ffi`: `cdylib` (`nrg_ffi.dll` on Windows x64) exposing the stable `#[repr(C)]` ABI consumed by `Services/RustCoreBridge.cs`.

All crates depend solely on Rust `std` (zero third-party crate dependencies) for deterministic offline builds and minimal binary footprint.

## V1.8 Expansion
- `nrg-core`: `StructuredLogger` (512-entry bounded ring buffer), `redact_sensitive`, `json_escape` (`RUST IMPLEMENTED`).
- `nrg-hardware`: Windows `#[cfg(windows)]` read-only `pnputil.exe` + Registry BIOS/OS discovery and 15+ vendor IDs (`RUST IMPLEMENTED`, `NOT VERIFIED` on Windows).
- `nrg-driver-intelligence`: `build_inventory_snapshot` and `OFFICIAL_SOURCES` registry (`RUST IMPLEMENTED`).
- `nrg-security`: Pure-Rust FIPS 180-4 SHA-256 and `certutil.exe -verify` read-only Authenticode check (`RUST IMPLEMENTED`).
- `nrg-transport`: `DownloadQueueTracker`, `plan_driver_backup`, `export_third_party_drivers`, `evaluate_restore_plan`, and `verify_offline_package` (`RUST IMPLEMENTED`).

## V2.0 Consolidation
- All 8 crates (`nrg-core`, `nrg-hardware`, `nrg-driver-intelligence`, `nrg-driver-matching`, `nrg-rgb-engine`, `nrg-security`, `nrg-transport`, `nrg-ffi`) consolidated with pure `std` dependencies and C# fallback preserved (`PENDING` Windows verification).
