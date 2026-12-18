# NRGB V1.6 — Driver Security Protocols

GPL-3.0 · © Dawood Musa  
Updated: 15 December 2026

## 1. Strict Safety Lock (V1.6)
- Automated driver installation (`pnputil /add-driver`, `SetupDiInstallDevice`, silent/force install) remains disabled in `DriverUpdatePolicy.EvaluateOptInUpdate`.
- Windows driver-signature enforcement and Secure Boot are never bypassed; no custom kernel driver or arbitrary script execution is used.
- A valid signature alone never implies compatibility; a valid hash alone never implies source authenticity; a verified source alone never implies package integrity.
- Unknown revocation status is reported as `UNKNOWN` / `NOT VERIFIED`, never `VERIFIED`.
- All exported reports and logs pass through `DiagnosticsLog.Redact(...)`.
