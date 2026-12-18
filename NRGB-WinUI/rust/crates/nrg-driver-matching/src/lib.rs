use nrg_driver_intelligence::{DriverCatalogEntry, DriverSignatureStatus};
use nrg_hardware::{DeviceCategory, HardwareDeviceRecord};

#[repr(i32)]
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum DriverMatchBasis {
    NoMatch = 0,
    ExactModelAndRevision = 1,
    ExactHardwareId = 2,
    ValidCompatibleId = 3,
    InfMetadataMatch = 4,
    Ambiguous = 5,
}

#[repr(i32)]
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum UniversalDriverStatus {
    UpToDate = 0,
    UpdateAvailable = 1,
    VendorDriverAvailable = 2,
    ManualRequired = 3,
    NotVerified = 4,
    Unsupported = 5,
    Blocked = 6,
    Ambiguous = 7,
}

#[derive(Debug, Clone, PartialEq)]
pub struct DriverMatchEvidence {
    pub matched: bool,
    pub confidence_score: f64,
    pub basis: DriverMatchBasis,
    pub status: UniversalDriverStatus,
    pub reason: String,
}

fn contains_ignore_ascii_case(haystack: &str, needle: &str) -> bool {
    if needle.is_empty() {
        return false;
    }
    haystack
        .to_ascii_lowercase()
        .contains(&needle.to_ascii_lowercase())
}

/// Parses dot-separated numeric driver versions (e.g. "31.0.101.5186") and compares them.
pub fn compare_driver_versions(installed: &str, candidate: &str) -> Option<i32> {
    let parse = |s: &str| -> Option<Vec<u64>> {
        let trimmed = s.trim();
        if trimmed.is_empty() {
            return None;
        }
        let mut parts = Vec::new();
        for seg in trimmed.split('.') {
            if seg.is_empty() {
                return None;
            }
            parts.push(seg.parse::<u64>().ok()?);
        }
        Some(parts)
    };

    let a = parse(installed)?;
    let b = parse(candidate)?;
    let len = a.len().max(b.len());
    for i in 0..len {
        let av = *a.get(i).unwrap_or(&0);
        let bv = *b.get(i).unwrap_or(&0);
        if av < bv {
            return Some(-1);
        }
        if av > bv {
            return Some(1);
        }
    }
    Some(0)
}

fn evaluate_version_basis(
    device: &HardwareDeviceRecord,
    package: &DriverCatalogEntry,
    basis: DriverMatchBasis,
    confidence: f64,
    match_reason: &str,
) -> DriverMatchEvidence {
    if !package
        .source_verification_status
        .eq_ignore_ascii_case("VERIFIED")
    {
        return DriverMatchEvidence {
            matched: true,
            confidence_score: confidence * 0.7,
            basis,
            status: UniversalDriverStatus::ManualRequired,
            reason: format!("{match_reason} Official source requires manual verification."),
        };
    }

    if device.is_microsoft_generic {
        return DriverMatchEvidence {
            matched: true,
            confidence_score: confidence,
            basis,
            status: UniversalDriverStatus::VendorDriverAvailable,
            reason: format!(
                "{match_reason} Windows generic driver installed; vendor package available."
            ),
        };
    }

    match compare_driver_versions(&device.installed_version, &package.package_version) {
        Some(cmp) if cmp < 0 => DriverMatchEvidence {
            matched: true,
            confidence_score: confidence,
            basis,
            status: UniversalDriverStatus::UpdateAvailable,
            reason: format!(
                "{match_reason} Newer verified version ({} > {}).",
                package.package_version, device.installed_version
            ),
        },
        Some(_) => DriverMatchEvidence {
            matched: true,
            confidence_score: confidence,
            basis,
            status: UniversalDriverStatus::UpToDate,
            reason: format!(
                "{match_reason} Installed version ({}) is up to date.",
                device.installed_version
            ),
        },
        None => DriverMatchEvidence {
            matched: true,
            confidence_score: confidence * 0.85,
            basis,
            status: UniversalDriverStatus::ManualRequired,
            reason: format!(
                "{match_reason} Package version metadata requires manual check on official support page."
            ),
        },
    }
}

/// Parity implementation of C# DriverMatchingEngine.Match plus INF metadata and unknown-device guards.
pub fn match_driver(
    device: &HardwareDeviceRecord,
    package: &DriverCatalogEntry,
    motherboard_model: Option<&str>,
    motherboard_revision: Option<&str>,
    windows_arch: &str,
) -> DriverMatchEvidence {
    if !package.architecture.trim().is_empty()
        && !package.architecture.eq_ignore_ascii_case("Any")
        && !package.architecture.eq_ignore_ascii_case(windows_arch)
    {
        return DriverMatchEvidence {
            matched: false,
            confidence_score: 0.0,
            basis: DriverMatchBasis::NoMatch,
            status: UniversalDriverStatus::Unsupported,
            reason: format!(
                "Architecture mismatch ({} vs {}).",
                package.architecture, windows_arch
            ),
        };
    }

    if matches!(
        package.signature_status,
        DriverSignatureStatus::Unsigned | DriverSignatureStatus::TamperedOrInvalid
    ) {
        return DriverMatchEvidence {
            matched: false,
            confidence_score: 0.0,
            basis: DriverMatchBasis::NoMatch,
            status: UniversalDriverStatus::Blocked,
            reason: "Package signature is unsigned or invalid.".into(),
        };
    }

    if device.hardware_id.trim().is_empty()
        && device.compatible_ids.is_empty()
        && device.category != DeviceCategory::MotherboardChipset
    {
        return DriverMatchEvidence {
            matched: false,
            confidence_score: 0.0,
            basis: DriverMatchBasis::NoMatch,
            status: UniversalDriverStatus::NotVerified,
            reason: "Unknown device with no Hardware ID or Compatible ID; guessed drivers refused."
                .into(),
        };
    }

    let exact_model = motherboard_model
        .map(|m| !m.trim().is_empty() && contains_ignore_ascii_case(m, &package.exact_model))
        .unwrap_or(false);
    let rev_ok = package.hardware_revision.trim().is_empty()
        || package.hardware_revision.eq_ignore_ascii_case("Any")
        || motherboard_revision
            .map(|r| contains_ignore_ascii_case(r, &package.hardware_revision))
            .unwrap_or(false);

    if exact_model && rev_ok && device.category == DeviceCategory::MotherboardChipset {
        return evaluate_version_basis(
            device,
            package,
            DriverMatchBasis::ExactModelAndRevision,
            0.98,
            "Matched exact motherboard model and hardware revision.",
        );
    }

    if !device.hardware_id.trim().is_empty()
        && package
            .hardware_identifiers
            .iter()
            .any(|id| id.eq_ignore_ascii_case(&device.hardware_id))
    {
        return evaluate_version_basis(
            device,
            package,
            DriverMatchBasis::ExactHardwareId,
            0.95,
            &format!("Matched exact Hardware ID ({}).", device.hardware_id),
        );
    }

    if let Some(cid) = device.compatible_ids.iter().find(|cid| {
        package
            .hardware_identifiers
            .iter()
            .any(|id| id.eq_ignore_ascii_case(cid))
    }) {
        return evaluate_version_basis(
            device,
            package,
            DriverMatchBasis::ValidCompatibleId,
            0.80,
            &format!("Matched Compatible ID ({cid})."),
        );
    }

    if !device.inf_name.trim().is_empty()
        && !package.inf_name.trim().is_empty()
        && device.inf_name.eq_ignore_ascii_case(&package.inf_name)
        && device.category == package.category
        && device.manufacturer.eq_ignore_ascii_case(&package.manufacturer)
    {
        return evaluate_version_basis(
            device,
            package,
            DriverMatchBasis::InfMetadataMatch,
            0.75,
            &format!("Matched verified INF metadata ({}).", device.inf_name),
        );
    }

    DriverMatchEvidence {
        matched: false,
        confidence_score: 0.0,
        basis: DriverMatchBasis::NoMatch,
        status: UniversalDriverStatus::NotVerified,
        reason: "No exact model/revision, Hardware ID, Compatible ID, or INF match; broad manufacturer matching is refused.".into(),
    }
}

/// Flags ambiguous matches when >= 2 matched candidates tie on the highest confidence score.
pub fn has_ambiguous_top_match(candidates: &[DriverMatchEvidence]) -> bool {
    let top = candidates
        .iter()
        .filter(|c| c.matched)
        .map(|c| c.confidence_score)
        .fold(0.0_f64, f64::max);
    if top <= 0.0 {
        return false;
    }
    candidates
        .iter()
        .filter(|c| c.matched && (c.confidence_score - top).abs() < 1e-6)
        .count()
        > 1
}

#[cfg(test)]
mod tests {
    use super::*;
    use nrg_hardware::CapabilityStatus;

    fn sample_device() -> HardwareDeviceRecord {
        HardwareDeviceRecord {
            device_id: "dev-1".into(),
            device_name: "ASUS Aura LED Controller".into(),
            manufacturer: "ASUS".into(),
            category: DeviceCategory::LightingController,
            hardware_id: r"USB\VID_0B05&PID_19AF".into(),
            compatible_ids: vec![r"USB\CLASS_03".into()],
            device_instance_id: r"USB\VID_0B05&PID_19AF\0001".into(),
            inf_name: "oem10.inf".into(),
            provider_name: "ASUSTeK".into(),
            is_microsoft_generic: false,
            installed_version: "1.0.0.1".into(),
            driver_date: "2026-01-01".into(),
            problem_code: 0,
            status_text: "OK".into(),
            capability_status: CapabilityStatus::Verified,
        }
    }

    fn sample_pkg() -> DriverCatalogEntry {
        DriverCatalogEntry {
            entry_id: "asus-aura".into(),
            manufacturer: "ASUS".into(),
            exact_model: "TUF GAMING B850M-E WIFI".into(),
            hardware_revision: "Any".into(),
            hardware_identifiers: vec![r"USB\VID_0B05&PID_19AF".into()],
            inf_name: "oem10.inf".into(),
            category: DeviceCategory::LightingController,
            package_version: "1.0.0.5".into(),
            architecture: "x64".into(),
            official_source_url: "https://www.asus.com/support/".into(),
            signature_status: DriverSignatureStatus::ValidSigned,
            source_verification_status: "VERIFIED".into(),
        }
    }

    #[test]
    fn exact_hwid_update_available() {
        let ev = match_driver(&sample_device(), &sample_pkg(), None, None, "x64");
        assert!(ev.matched);
        assert_eq!(ev.basis, DriverMatchBasis::ExactHardwareId);
        assert_eq!(ev.status, UniversalDriverStatus::UpdateAvailable);
        assert!(ev.confidence_score >= 0.94);
    }

    #[test]
    fn blocks_unsigned_and_arch_mismatch() {
        let mut pkg = sample_pkg();
        pkg.signature_status = DriverSignatureStatus::Unsigned;
        assert_eq!(
            match_driver(&sample_device(), &pkg, None, None, "x64").status,
            UniversalDriverStatus::Blocked
        );
        pkg.signature_status = DriverSignatureStatus::ValidSigned;
        pkg.architecture = "arm64".into();
        assert_eq!(
            match_driver(&sample_device(), &pkg, None, None, "x64").status,
            UniversalDriverStatus::Unsupported
        );
    }

    #[test]
    fn detects_ambiguous_matches() {
        let ev = match_driver(&sample_device(), &sample_pkg(), None, None, "x64");
        assert!(has_ambiguous_top_match(&[ev.clone(), ev]));
    }
}
