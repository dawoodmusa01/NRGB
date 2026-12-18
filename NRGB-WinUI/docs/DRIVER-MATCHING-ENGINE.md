# NRGB V1.6 — Driver Matching Engine

GPL-3.0 · © Dawood Musa  
Updated: 15 December 2026

## 1. Matching Priority (`DriverMatchingEngine.Match`)
1. Exact motherboard model and hardware revision (`ExactModelAndRevision`)
2. Exact Hardware ID (`ExactHardwareId`)
3. Valid Compatible ID (`ValidCompatibleId`)
4. Verified vendor-specific package (`VerifiedVendorPackage`)
5. Compatible generic Windows package (`CompatibleGenericWindows`)

## 2. Strict Refusal Rules
- Architecture mismatches (`Unsupported`) and unsigned/invalid packages (`Blocked`) are refused immediately.
- Broad manufacturer matches are never used as proof of compatibility (`NotVerified`).
- Every match returns `DriverMatchEvidence` (`ConfidenceScore`, `MatchBasis`, `UniversalDriverStatus`, `Reason`).

## V1.7 Matching & Catalog Qualification

- **Duplicate Device Deduplication (`PASS`)**: `UniversalHardwareDiscoveryService.BuildProfile` deduplicates `DeviceInstanceId` entries.
- **Catalog Expiration Guard (`PASS`)**: `DriverCatalogService.TryApplyRemoteCatalog` rejects expired (`ExpiresUtc <= DateTimeOffset.UtcNow`), rollback, or unsigned catalogs.
