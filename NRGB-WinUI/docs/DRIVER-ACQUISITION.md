# NRGB V1.6 — Universal Driver Acquisition & Cache

GPL-3.0 · © Dawood Musa  
Updated: 15 December 2026

## 1. Download Safety Rules (`DriverDownloadManager` & `DriverCacheManager`)
- **HTTPS Official Sources Only**: URLs must pass `DriverSourceRegistry.IsOfficialSourceUrl`.
- **Path & Archive Protection**: `SafePath.ResolveWithinFolder` rejects traversal; `DriverCacheManager.ValidateZipArchiveEntries` rejects archive slip entries outside the target folder.
- **Size & Content Validation**: 512 MiB per-package cap, 2 GiB cache cap, HTML error-page detection (`IsHtmlErrorPage`), `.part` cleanup on cancel/error, duplicate download prevention, and bounded concurrency (`SemaphoreSlim(2, 2)`).
- **Zero Auto-Execution**: Downloading never triggers script execution, installer execution, or `pnputil` installation. Automated driver installation remains strictly disabled in V1.6.

## V1.7 Acquisition & Source Health Qualification

- **Honest Source Health (`PASS`)**: `DriverSourceHealthService.CheckRegisteredSources()` reports `Reachable = false` when offline/unprobed; `CheckRegisteredSourcesAsync()` uses `OfficialDriverTransport.ProbeHeadAsync()` with `AllowAutoRedirect = false`.
- **Safe Filenames & Atomic Writes (`PASS`)**: `DriverCacheManager.SanitizePackageFileName` derives safe `.zip` names without path traversal; downloads write to `.part` and clean up on cancel or `IOException`.
- **Live OEM Downloads (`NOT VERIFIED`)**: Requires online Windows 10/11 x64 test run.

## V1.8 Rust Acquisition Migration
- `nrg-transport::DownloadQueueTracker` and `nrg-security::OFFICIAL_DOMAIN_ALLOWLIST` implement bounded concurrency (2), duplicate prevention, atomic `.part` paths, and HTML error rejection (`RUST IMPLEMENTED`, `C# FALLBACK` preserved).

## V2.0 Consolidation
- `nrg-transport::validate_zip_local_entries` and `DownloadQueueTracker` consolidated with C# fallback preserved (`PENDING` Windows runtime).
