use std::collections::HashSet;
use std::fs::{self, File};
use std::io::Read;
use std::path::{Path, PathBuf};
use std::sync::Mutex;

use nrg_core::{is_safe_filename, json_escape, CancelToken, NrgErrorCode};
use nrg_driver_intelligence::DriverInventoryRecord;
use nrg_security::{
    compute_file_sha256, is_html_error_page, is_official_https_url, is_trusted_hash_present,
};

pub const MAX_PACKAGE_BYTES: u64 = 512 * 1024 * 1024;
pub const MAX_CONCURRENT_DOWNLOADS: usize = 2;

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct DownloadValidation {
    pub allowed: bool,
    pub error: NrgErrorCode,
    pub reason: &'static str,
}

/// Validates download-only request before any HTTPS stream is opened.
pub fn validate_download_request(
    url: &str,
    filename: &str,
    expected_bytes: Option<u64>,
) -> DownloadValidation {
    if !is_official_https_url(url) {
        return DownloadValidation {
            allowed: false,
            error: NrgErrorCode::UrlNotAllowlisted,
            reason: "Blocked non-HTTPS or non-allowlisted manufacturer URL.",
        };
    }
    if !is_safe_filename(filename) {
        return DownloadValidation {
            allowed: false,
            error: NrgErrorCode::PathTraversalBlocked,
            reason: "Blocked invalid or path-escaping destination filename.",
        };
    }
    if matches!(expected_bytes, Some(b) if b > MAX_PACKAGE_BYTES) {
        return DownloadValidation {
            allowed: false,
            error: NrgErrorCode::PolicyBlocked,
            reason: "Package exceeds 512 MiB safety size limit.",
        };
    }
    DownloadValidation {
        allowed: true,
        error: NrgErrorCode::Ok,
        reason: "Download-only request validated.",
    }
}

#[derive(Debug, Default)]
pub struct DownloadQueueTracker {
    active: Mutex<HashSet<String>>,
}

impl DownloadQueueTracker {
    pub fn try_acquire(&self, candidate_id: &str) -> Result<(), &'static str> {
        let mut guard = self.active.lock().map_err(|_| "Queue lock poisoned.")?;
        if guard.contains(candidate_id) {
            return Err("Duplicate download prevented: package is already active.");
        }
        if guard.len() >= MAX_CONCURRENT_DOWNLOADS {
            return Err("Bounded concurrency reached (max 2 concurrent downloads).");
        }
        guard.insert(candidate_id.to_owned());
        Ok(())
    }

    pub fn release(&self, candidate_id: &str) {
        if let Ok(mut guard) = self.active.lock() {
            guard.remove(candidate_id);
        }
    }
}

pub fn atomic_part_path(dest_dir: &Path, safe_filename: &str) -> Result<PathBuf, NrgErrorCode> {
    if !is_safe_filename(safe_filename) {
        return Err(NrgErrorCode::PathTraversalBlocked);
    }
    Ok(dest_dir.join(format!("{safe_filename}.part")))
}

pub fn cleanup_partial_file(part_path: &Path) {
    if part_path.exists() {
        let _ = fs::remove_file(part_path);
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct BackupPlan {
    pub total_devices: usize,
    pub exportable_oem_count: usize,
    pub inbox_excluded_count: usize,
}

pub fn plan_driver_backup(records: &[DriverInventoryRecord]) -> BackupPlan {
    let exportable = records
        .iter()
        .filter(|r| {
            !r.provider_name.eq_ignore_ascii_case("Microsoft")
                && r.inf_name.to_ascii_lowercase().starts_with("oem")
        })
        .count();
    BackupPlan {
        total_devices: records.len(),
        exportable_oem_count: exportable,
        inbox_excluded_count: records.len().saturating_sub(exportable),
    }
}

pub fn export_third_party_drivers(
    dest_dir: &Path,
    cancel: &CancelToken,
) -> Result<usize, NrgErrorCode> {
    if cancel.is_cancelled() {
        return Err(NrgErrorCode::Cancelled);
    }
    #[cfg(windows)]
    {
        fs::create_dir_all(dest_dir).map_err(|_| NrgErrorCode::IoError)?;
        let out = std::process::Command::new("pnputil.exe")
            .arg("/export-driver")
            .arg("*")
            .arg(dest_dir)
            .output()
            .map_err(|_| NrgErrorCode::IoError)?;
        if !out.status.success() {
            return Err(NrgErrorCode::IoError);
        }
        let inf_count = fs::read_dir(dest_dir)
            .map_err(|_| NrgErrorCode::IoError)?
            .flatten()
            .filter(|e| {
                e.path()
                    .extension()
                    .and_then(|s| s.to_str())
                    .map(|ext| ext.eq_ignore_ascii_case("inf"))
                    .unwrap_or(false)
            })
            .count();
        Ok(inf_count)
    }
    #[cfg(not(windows))]
    {
        let _ = dest_dir;
        Err(NrgErrorCode::UnsupportedOnHost)
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct RestoreAssessment {
    pub allowed: bool,
    pub guidance: &'static str,
}

pub fn evaluate_restore_plan(
    device_matches: bool,
    signature_valid: bool,
    hash_verified: bool,
    user_approved: bool,
) -> RestoreAssessment {
    if !device_matches {
        return RestoreAssessment {
            allowed: false,
            guidance: "Target device mismatch; restore blocked.",
        };
    }
    if !signature_valid {
        return RestoreAssessment {
            allowed: false,
            guidance: "Driver signature invalid or missing; restore blocked.",
        };
    }
    if !hash_verified {
        return RestoreAssessment {
            allowed: false,
            guidance: "Backup SHA-256 integrity not verified; restore blocked.",
        };
    }
    if !user_approved {
        return RestoreAssessment {
            allowed: false,
            guidance: "Explicit user approval required before recovery guidance.",
        };
    }
    RestoreAssessment {
        allowed: false,
        guidance: "Automated restore is disabled; use Windows Device Manager -> Roll Back Driver or official OEM package. Rollback is not guaranteed.",
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct OfflinePackageVerification {
    pub accepted: bool,
    pub sha256: Option<String>,
    pub trusted_hash_verified: bool,
    pub reason: String,
}

pub fn verify_offline_package(
    package_path: &Path,
    expected_sha256: Option<&str>,
) -> OfflinePackageVerification {
    let Ok(meta) = fs::metadata(package_path) else {
        return OfflinePackageVerification {
            accepted: false,
            sha256: None,
            trusted_hash_verified: false,
            reason: "Package file does not exist.".into(),
        };
    };
    if meta.len() == 0 {
        return OfflinePackageVerification {
            accepted: false,
            sha256: None,
            trusted_hash_verified: false,
            reason: "Package file is empty (0 bytes).".into(),
        };
    }
    if meta.len() > MAX_PACKAGE_BYTES {
        return OfflinePackageVerification {
            accepted: false,
            sha256: None,
            trusted_hash_verified: false,
            reason: "Package exceeds 512 MiB safety size limit.".into(),
        };
    }

    let mut header = [0u8; 256];
    if let Ok(mut f) = File::open(package_path) {
        if let Ok(n) = f.read(&mut header) {
            if n > 0 && is_html_error_page(&header[..n]) {
                return OfflinePackageVerification {
                    accepted: false,
                    sha256: None,
                    trusted_hash_verified: false,
                    reason: "Rejected HTML error page disguised as a driver package.".into(),
                };
            }
        }
    }

    let Ok(actual_sha) = compute_file_sha256(package_path) else {
        return OfflinePackageVerification {
            accepted: false,
            sha256: None,
            trusted_hash_verified: false,
            reason: "Failed to read package file for SHA-256 verification.".into(),
        };
    };

    let has_trusted = is_trusted_hash_present(expected_sha256);
    if has_trusted {
        let exp = expected_sha256.unwrap_or("").trim();
        if !actual_sha.eq_ignore_ascii_case(exp) {
            return OfflinePackageVerification {
                accepted: false,
                sha256: Some(actual_sha),
                trusted_hash_verified: false,
                reason: "SHA-256 mismatch against expected trusted hash.".into(),
            };
        }
    }

    let reason = if has_trusted {
        format!(
            "Offline package SHA-256 verified ({}…); automated install disabled.",
            &actual_sha[..12]
        )
    } else {
        format!(
            "Local integrity checked (SHA-256 {}…; no independent trusted hash provided — automated install disabled).",
            &actual_sha[..12]
        )
    };

    OfflinePackageVerification {
        accepted: true,
        sha256: Some(actual_sha),
        trusted_hash_verified: has_trusted,
        reason,
    }
}

pub fn offline_verification_to_json(v: &OfflinePackageVerification) -> String {
    format!(
        "{{\"accepted\":{},\"trustedHashVerified\":{},\"sha256\":\"{}\",\"reason\":\"{}\"}}",
        v.accepted,
        v.trusted_hash_verified,
        json_escape(v.sha256.as_deref().unwrap_or("")),
        json_escape(&v.reason)
    )
}


/// Pure-Rust ZIP local-header entry traversal scanner (checks PK\x03\x04 headers
/// for `..`, absolute paths, or drive prefixes without external dependencies).
pub fn validate_zip_local_entries(zip_bytes: &[u8]) -> Result<usize, &'static str> {
    let mut i = 0usize;
    let mut entries = 0usize;
    while i + 30 <= zip_bytes.len() {
        if &zip_bytes[i..i + 4] == b"PK\x03\x04" {
            let name_len = u16::from_le_bytes([zip_bytes[i + 26], zip_bytes[i + 27]]) as usize;
            let extra_len = u16::from_le_bytes([zip_bytes[i + 28], zip_bytes[i + 29]]) as usize;
            let name_start = i + 30;
            let name_end = name_start.saturating_add(name_len);
            if name_end > zip_bytes.len() {
                return Err("Corrupt ZIP local header.");
            }
            let name = String::from_utf8_lossy(&zip_bytes[name_start..name_end]);
            if name.starts_with('/')
                || name.starts_with('\\')
                || name.contains("..")
                || name.contains(':')
            {
                return Err("Path traversal blocked in ZIP archive entry.");
            }
            entries += 1;
            i = name_end.saturating_add(extra_len);
        } else {
            i += 1;
        }
    }
    Ok(entries)
}

pub fn build_offline_hardware_report_json(records: &[DriverInventoryRecord]) -> String {
    let missing = records.iter().filter(|r| r.is_missing_driver).count();
    let conflicts = records.iter().filter(|r| r.has_conflict).count();
    format!(
        "{{\"mode\":\"offline-validation\",\"deviceCount\":{},\"missingDrivers\":{},\"conflicts\":{}}}",
        records.len(),
        missing,
        conflicts
    )
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn queue_enforces_bounded_concurrency_and_duplicates() {
        let q = DownloadQueueTracker::default();
        assert!(q.try_acquire("pkg1").is_ok());
        assert!(q.try_acquire("pkg1").is_err());
        assert!(q.try_acquire("pkg2").is_ok());
        assert!(q.try_acquire("pkg3").is_err());
        q.release("pkg1");
        assert!(q.try_acquire("pkg3").is_ok());
    }

    #[test]
    fn restore_never_promises_silent_install() {
        let r = evaluate_restore_plan(true, true, true, true);
        assert!(!r.allowed);
        assert!(r.guidance.contains("not guaranteed"));
    }
}
