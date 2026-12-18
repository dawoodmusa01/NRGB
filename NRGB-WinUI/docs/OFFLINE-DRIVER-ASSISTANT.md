# NRGB V1.6 — Offline Driver Assistant

GPL-3.0 · © Dawood Musa  
Updated: 15 December 2026

## 1. Offline Capabilities (`OfflineDriverAssistant`)
- Performs local hardware inventory, identifies missing drivers and unknown Hardware IDs, and exports a redacted `OfflineHardwareReport`.
- Supports importing pre-downloaded local packages and verifying signature, SHA-256 hash, and exact hardware compatibility (`VerifyImportedPackage`).
- Blocks mismatched packages and never claims offline discovery can fetch remote packages without connectivity.

## V1.7 Offline Assistant Qualification

- **Real Local Package Inspection (`PASS` static / `NOT RUN` UI)**: `ImportOfflinePackage_Click` and `VerifyPackage_Click` invoke `OfflineDriverAssistant.ImportAndVerifyPackageAsync`, checking 0-byte files, 512 MiB limits, HTML error pages, ZIP traversal, and SHA-256 without claiming trusted authenticity when no independent hash is supplied.

## V1.8 Rust Offline Assistant Migration
- `nrg-transport::verify_offline_package` implements 0-byte, 512 MiB, HTML error-page, and pure-Rust SHA-256 verification (`RUST IMPLEMENTED`, `FFI INTEGRATED`).

## V2.0 Consolidation
- `build_offline_hardware_report_json` and `verify_offline_package` consolidated in `nrg-transport` (`FFI INTEGRATED`, `NOT RUN` on Windows).
