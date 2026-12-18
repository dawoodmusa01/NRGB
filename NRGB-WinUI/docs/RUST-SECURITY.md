# NRGB Rust Security Policy

The Rust Core preserves every V1.5.1, V1.6, and V1.7 security lock:

- **Automated Driver Installation Disabled**: `nrg_security::AUTOMATED_DRIVER_INSTALL_ALLOWED` is `false`, and `nrg_ffi::nrg_install_allowed()` returns `0`.
- **Forbidden Operations**: Zero `pnputil /add-driver`, zero `SetupDiInstallDevice`, zero signature-enforcement bypasses, zero Secure Boot bypasses, zero UAC bypasses, and zero Driver Store mutations.
- **Transport & Path Guards**: `nrg-security` enforces the 17-domain HTTPS allowlist and HTML error-page rejection; `nrg-core::is_safe_filename` blocks `..`, path separators, and Windows reserved filenames.
- **RGB Hardware Safety**: `nrg-rgb-engine::schedule_effect` blocks unverified protocols and any firmware/SPD write requests.

## V1.8 Security Verification
- `nrg-security`: Pure-Rust SHA-256 (`sha256_bytes`) + `is_trusted_hash_present` + `verify_authenticode_readonly` (`certutil -verify` on Windows).
- `nrg-rgb-engine`: `RgbCaptureState::PendingCapture` and `DetectedOnly` enforce zero-write.
- `nrg-ffi`: `catch_unwind` prevents Rust panics from crossing the C ABI boundary.

## V2.0 Security Audit
- `AUTOMATED_DRIVER_INSTALL_ALLOWED = false`, pure-Rust ZIP traversal scanner (`validate_zip_local_entries`), SHA-256 + Authenticode read-only check, and zero-write RGB states preserved (`PASS` static).
