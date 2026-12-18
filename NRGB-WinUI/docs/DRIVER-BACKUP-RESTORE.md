# NRGB V1.6 — Driver Backup, Restore & Recovery

GPL-3.0 · © Dawood Musa  
Updated: 15 December 2026

## 1. Driver Backup (`DriverBackupService`)
- Separates exportable third-party OEM INF packages (`oem*.inf`) from non-exportable Windows inbox/generic drivers.
- Uses read-only `pnputil.exe /export-driver` on Windows; never deletes original drivers or modifies the Driver Store directly.
- Generates `DriverBackupManifest` with provider, version, INF, and SHA-256 verification status.

## 2. Restore & Recovery (`DriverRestoreService`, `DriverRecoveryManager`)
- Validates target device match, signature status, and backup integrity hash before any recovery guidance.
- Automated driver restore/installation remains disabled in V1.6 (`Allowed = false`); provides Windows Device Manager (`Roll Back Driver`) and official OEM recovery instructions, noting when reboot is required.

## V1.7 Backup, Restore & Recovery Qualification

- **On-Disk Backup Verification (`PASS` static / `NOT VERIFIED` live `pnputil`)**: `DriverBackupService.ExportThirdPartyDriversAsync` verifies exported `.inf` packages via `VerifyBackupFolder`, never claiming success on 0-file exports.
- **Restore & Recovery UI (`PASS` static / `NOT RUN` UI)**: `RestoreGuidanceButton` and `RestoreGuidance_Click` surface `DriverRecoveryManager.GetDeviceManagerGuidance` while keeping automated restore disabled.

## V1.8 Rust Backup & Restore Migration
- `nrg-transport::plan_driver_backup`, `export_third_party_drivers`, and `evaluate_restore_plan` implement backup planning, `pnputil /export-driver` on Windows, and non-silent restore guidance (`RUST IMPLEMENTED`, `NOT VERIFIED` on Windows).

## V2.0 Consolidation
- Rust backup planning, `pnputil /export-driver`, and non-silent restore assessment consolidated (`NOT VERIFIED` on Windows).
