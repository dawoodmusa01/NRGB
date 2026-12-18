# NRGB V1.5 — Driver Security & Update Policy

GPL-3.0 · © Dawood Musa  
Updated: 15 December 2026

## 1. Signature & Trust Enforcement
- Every driver record is evaluated by `DriverCompatibilityAnalyzer` before receiving a trust badge (`VERIFIED`, `COMPATIBLE`, `DETECTED ONLY`, `UPDATE AVAILABLE`, `NOT VERIFIED`, `UNSUPPORTED`, `BLOCKED`, `SOURCE NOT VERIFIED`).
- Unsigned (`DriverSignatureStatus.Unsigned`) or tampered/invalid (`DriverSignatureStatus.TamperedOrInvalid`) drivers are strictly marked `BLOCKED`.
- Windows generic/inbox drivers (`IsMicrosoftGeneric == true`) are marked `DETECTED ONLY` and never misclassified as manufacturer-specific packages.
- NRGB never bypasses Windows driver-signature enforcement, Secure Boot, antivirus, or UAC, and ships no custom kernel driver.

## 2. Opt-In 10-Point Update Policy (`DriverUpdatePolicy`)
Default behavior is read-only (`Scan`, `Identify`, `Compare`, `Explain`, `Report`). Automatic download, install, replace, uninstall, and rollback are disabled. Any future opt-in update execution must pass all required gates:
1. Exact device identification (`DeviceId` + `HardwareId`).
2. Package compatibility not `BLOCKED` or `UNSUPPORTED`.
3. Trusted official manufacturer source (`VERIFIED` + allowlisted HTTPS domain).
4. Valid digital signature (`ValidSigned`).
5. Package integrity and INF metadata present.
6. Clear numeric version comparison (`official > installed`).
7. Explicit user confirmation (`explicitUserConfirmed == true`).
8. Administrator permission where required (`isAdministrator == true`).
9. Safe failure handling (zero retry loops).
10. Recorded installation result and audit log (`DriverUpdateAuditRecord`).

## 3. Diagnostics Privacy
`DriverDiagnosticsReport.ToRedactedText()` passes all device instance IDs, hardware IDs, warnings, and errors through `DiagnosticsLog.Redact(...)` before preview or export, and exports use `SafePath.ResolveWithinFolder` + `AtomicFileStore.WriteTextAtomicAsync`.

## 4. V1.5.1 Security & Package Integrity Audit
- Removed `-ExecutionPolicy Bypass` from Windows CIM invocation (`DriverInventoryService`).
- Added `AuthenticodeTrustStatus` (`TrustedChain`, `CatalogSigned`, `UntrustedOrRevoked`, `UnsignedOrMissing`, `NotChecked`), `DriverIntegrityAudit`, and `DriverPackageVerifier.VerifyPackageIntegrity` (SHA-256 package hash + revocation/chain check).
- Confirmed `DriverUpdatePolicy.EvaluateOptInUpdate` keeps automated installation disabled (`Allowed: false`) and states honestly that automated installation is not implemented.

## 5. V1.6 Strict Installation Lock
- Automated driver installation remains disabled (`DriverUpdatePolicy.EvaluateOptInUpdate` returns `Allowed = false`); downloads are verification-only.

## V1.7 Security Qualification Audit

- **Installation Lock (`PASS`)**: `DriverUpdatePolicy.EvaluateOptInUpdate` returns `Allowed = false`; zero `pnputil /add-driver`, zero `SetupDiInstallDevice`, zero signature/Secure Boot/UAC bypasses.
- **Transport Isolation (`PASS`)**: `OfficialDriverTransport` enforces HTTPS-only allowlisted URLs, disables automatic redirects (`AllowAutoRedirect = false`), and runs outside `Services/`.
- **Post-Download Integrity (`PASS`)**: `DriverDownloadManager` validates ZIP entry paths before extraction, computes SHA-256 on `.part`, rejects hash mismatches, and marks packages without an independent trusted hash as `CompletedUnverified`.
- **Live Authenticode / Driver Store Check (`NOT VERIFIED`)**: Requires Windows 10/11 x64 execution.
