use std::collections::HashMap;
use nrg_core::{json_escape, CancelToken, NrgErrorCode};
use nrg_hardware::{DeviceCategory, HardwareDeviceRecord, HardwareInventory};

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum DriverSignatureStatus {
    ValidSigned = 0,
    Unsigned = 1,
    TamperedOrInvalid = 2,
    Unknown = 3,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct DriverCatalogEntry {
    pub entry_id: String,
    pub manufacturer: String,
    pub exact_model: String,
    pub hardware_revision: String,
    pub hardware_identifiers: Vec<String>,
    pub inf_name: String,
    pub category: DeviceCategory,
    pub package_version: String,
    pub architecture: String,
    pub official_source_url: String,
    pub signature_status: DriverSignatureStatus,
    pub source_verification_status: String,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct DriverCatalogSnapshot {
    pub schema_version: u32,
    pub catalog_sequence: u64,
    pub expired: bool,
    pub catalog_signature: Option<String>,
    pub entries: Vec<DriverCatalogEntry>,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct DriverInventoryRecord {
    pub device_id: String,
    pub device_name: String,
    pub manufacturer: String,
    pub hardware_id: String,
    pub inf_name: String,
    pub provider_name: String,
    pub installed_version: String,
    pub driver_date: String,
    pub is_missing_driver: bool,
    pub has_conflict: bool,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct DriverInventorySnapshot {
    pub records: Vec<DriverInventoryRecord>,
    pub missing_driver_count: usize,
    pub conflict_count: usize,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct OfficialSourceEntry {
    pub manufacturer: &'static str,
    pub family: &'static str,
    pub official_url: &'static str,
    pub verification_status: &'static str,
}

pub const OFFICIAL_SOURCES: [OfficialSourceEntry; 16] = [
    OfficialSourceEntry {
        manufacturer: "Microsoft",
        family: "Windows Update / Update Catalog",
        official_url: "https://www.catalog.update.microsoft.com/",
        verification_status: "VERIFIED",
    },
    OfficialSourceEntry {
        manufacturer: "ASUS",
        family: "Motherboards & Chipset Support",
        official_url: "https://www.asus.com/support/",
        verification_status: "VERIFIED",
    },
    OfficialSourceEntry {
        manufacturer: "MSI",
        family: "Motherboards & Graphics Support",
        official_url: "https://www.msi.com/support",
        verification_status: "VERIFIED",
    },
    OfficialSourceEntry {
        manufacturer: "GIGABYTE",
        family: "Motherboards & Peripherals Support",
        official_url: "https://www.gigabyte.com/Support",
        verification_status: "VERIFIED",
    },
    OfficialSourceEntry {
        manufacturer: "ASRock",
        family: "Motherboards Support",
        official_url: "https://www.asrock.com/support/",
        verification_status: "VERIFIED",
    },
    OfficialSourceEntry {
        manufacturer: "AMD",
        family: "Chipset & Radeon Graphics",
        official_url: "https://www.amd.com/en/support",
        verification_status: "VERIFIED",
    },
    OfficialSourceEntry {
        manufacturer: "Intel",
        family: "Chipset, Network & Arc Graphics",
        official_url: "https://www.intel.com/content/www/us/en/download-center/home.html",
        verification_status: "VERIFIED",
    },
    OfficialSourceEntry {
        manufacturer: "NVIDIA",
        family: "GeForce Graphics Drivers",
        official_url: "https://www.nvidia.com/Download/index.aspx",
        verification_status: "VERIFIED",
    },
    OfficialSourceEntry {
        manufacturer: "Realtek",
        family: "Audio & Ethernet Controllers",
        official_url: "https://www.realtek.com/Download/Index?cate_id=193",
        verification_status: "VERIFIED",
    },
    OfficialSourceEntry {
        manufacturer: "Qualcomm",
        family: "Wi-Fi & Bluetooth Adapters",
        official_url: "https://www.qualcomm.com/support",
        verification_status: "VERIFIED",
    },
    OfficialSourceEntry {
        manufacturer: "MediaTek",
        family: "Wireless & Connectivity",
        official_url: "https://www.mediatek.com/products",
        verification_status: "VERIFIED",
    },
    OfficialSourceEntry {
        manufacturer: "Broadcom",
        family: "Network & Storage Controllers",
        official_url: "https://www.broadcom.com/support/download-search",
        verification_status: "VERIFIED",
    },
    OfficialSourceEntry {
        manufacturer: "Corsair",
        family: "RAM & Lighting Controllers (Manual)",
        official_url: "https://www.corsair.com/downloads",
        verification_status: "MANUAL_REQUIRED",
    },
    OfficialSourceEntry {
        manufacturer: "G.SKILL",
        family: "Memory & Lighting Utilities (Manual)",
        official_url: "https://www.gskill.com/downloads",
        verification_status: "MANUAL_REQUIRED",
    },
    OfficialSourceEntry {
        manufacturer: "Kingston",
        family: "Memory & Storage Support (Manual)",
        official_url: "https://www.kingston.com/support",
        verification_status: "MANUAL_REQUIRED",
    },
    OfficialSourceEntry {
        manufacturer: "TeamGroup",
        family: "Memory & Storage Support (Manual)",
        official_url: "https://www.teamgroupinc.com/en/support/download.php",
        verification_status: "MANUAL_REQUIRED",
    },
];

pub fn validate_remote_catalog(
    current_sequence: u64,
    incoming: &DriverCatalogSnapshot,
) -> Result<(), &'static str> {
    if incoming.schema_version != 1 {
        return Err("Unsupported catalog schema version.");
    }
    if incoming.catalog_sequence < current_sequence {
        return Err("Catalog rollback rejected: incoming sequence is older.");
    }
    if incoming.expired {
        return Err("Catalog rejected: incoming catalog snapshot is expired.");
    }
    if incoming
        .catalog_signature
        .as_deref()
        .map(str::trim)
        .unwrap_or("")
        .is_empty()
    {
        return Err("Catalog signature missing; unsigned catalogs are rejected.");
    }
    Ok(())
}

pub fn build_inventory_snapshot(
    devices: &[HardwareDeviceRecord],
    cancel: &CancelToken,
) -> Result<DriverInventorySnapshot, NrgErrorCode> {
    if cancel.is_cancelled() {
        return Err(NrgErrorCode::Cancelled);
    }

    let mut hwid_counts: HashMap<String, usize> = HashMap::new();
    for d in devices {
        if !d.hardware_id.trim().is_empty() {
            *hwid_counts
                .entry(d.hardware_id.to_ascii_lowercase())
                .or_insert(0) += 1;
        }
    }

    let mut records = Vec::with_capacity(devices.len());
    let mut missing = 0usize;
    let mut conflicts = 0usize;

    for d in devices {
        if cancel.is_cancelled() {
            return Err(NrgErrorCode::Cancelled);
        }
        let is_missing = d.installed_version.trim().is_empty()
            || d.installed_version == "0.0.0.0"
            || d.inf_name.eq_ignore_ascii_case("unknown.inf");
        let has_conflict = d.problem_code != 0
            || hwid_counts
                .get(&d.hardware_id.to_ascii_lowercase())
                .copied()
                .unwrap_or(0)
                > 1;
        if is_missing {
            missing += 1;
        }
        if has_conflict {
            conflicts += 1;
        }
        records.push(DriverInventoryRecord {
            device_id: d.device_id.clone(),
            device_name: d.device_name.clone(),
            manufacturer: d.manufacturer.clone(),
            hardware_id: d.hardware_id.clone(),
            inf_name: d.inf_name.clone(),
            provider_name: d.provider_name.clone(),
            installed_version: d.installed_version.clone(),
            driver_date: d.driver_date.clone(),
            is_missing_driver: is_missing,
            has_conflict,
        });
    }

    Ok(DriverInventorySnapshot {
        records,
        missing_driver_count: missing,
        conflict_count: conflicts,
    })
}

pub fn inventory_snapshot_to_json(snap: &DriverInventorySnapshot) -> String {
    format!(
        "{{\"totalDrivers\":{},\"missingDrivers\":{},\"conflicts\":{}}}",
        snap.records.len(),
        snap.missing_driver_count,
        snap.conflict_count
    )
}

pub fn official_sources_to_json() -> String {
    let items: Vec<String> = OFFICIAL_SOURCES
        .iter()
        .map(|s| {
            format!(
                "{{\"manufacturer\":\"{}\",\"family\":\"{}\",\"url\":\"{}\",\"status\":\"{}\"}}",
                json_escape(s.manufacturer),
                json_escape(s.family),
                json_escape(s.official_url),
                json_escape(s.verification_status)
            )
        })
        .collect();
    format!("[{}]", items.join(","))
}

pub fn summarize_inventory_for_hardware(inv: &HardwareInventory, cancel: &CancelToken) -> Result<String, NrgErrorCode> {
    let snap = build_inventory_snapshot(&inv.devices, cancel)?;
    Ok(inventory_snapshot_to_json(&snap))
}


use std::sync::Mutex;
use nrg_core::redact_sensitive;

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct CompatibilityAnalysis {
    pub device_id: String,
    pub os_compatible: bool,
    pub generic_inbox_driver: bool,
    pub summary: String,
}

pub fn analyze_compatibility(dev: &HardwareDeviceRecord, os_build: &str) -> CompatibilityAnalysis {
    let os_ok = !os_build.trim().is_empty();
    let summary = if dev.is_microsoft_generic {
        "Windows generic driver active; vendor driver recommended if available on official source."
    } else if dev.problem_code != 0 {
        "Device reported a Windows PnP problem code; inspect Device Manager."
    } else {
        "Driver present in Windows inventory (read-only)."
    };
    CompatibilityAnalysis {
        device_id: dev.device_id.clone(),
        os_compatible: os_ok,
        generic_inbox_driver: dev.is_microsoft_generic,
        summary: summary.into(),
    }
}

pub fn resolve_dependencies(dev: &HardwareDeviceRecord) -> Vec<&'static str> {
    match dev.category {
        DeviceCategory::MotherboardChipset => vec!["ACPI / PCI Root Complex", "Official Chipset INF"],
        DeviceCategory::Gpu => vec!["PCIe Root Port", "WDDM Display Driver"],
        DeviceCategory::Network => vec!["NDIS / NetAdapterCx"],
        DeviceCategory::Audio => vec!["HDAudio / UAA Bus Driver"],
        DeviceCategory::LightingController => vec!["USB HID / Motherboard Chipset"],
        _ => vec!["Windows Kernel PnP"],
    }
}

pub fn build_redacted_diagnostics(inv: &HardwareInventory, snap: &DriverInventorySnapshot) -> String {
    let raw = format!(
        "{{\"os\":\"{}\",\"build\":\"{}\",\"motherboard\":\"{} {}\",\"devices\":{},\"missing\":{},\"conflicts\":{}}}",
        json_escape(&inv.os.caption),
        json_escape(&inv.os.build_number),
        json_escape(&inv.motherboard.manufacturer),
        json_escape(&inv.motherboard.model),
        snap.records.len(),
        snap.missing_driver_count,
        snap.conflict_count
    );
    redact_sensitive(&raw)
}

#[derive(Debug, Default)]
pub struct DriverCenterCoordinator {
    scanning: Mutex<bool>,
    cached_json: Mutex<Option<String>>,
}

impl DriverCenterCoordinator {
    pub fn try_begin_scan(&self) -> bool {
        let Ok(mut g) = self.scanning.lock() else { return false; };
        if *g {
            return false;
        }
        *g = true;
        true
    }

    pub fn end_scan(&self, snapshot_json: Option<String>) {
        if let Ok(mut c) = self.cached_json.lock() {
            if snapshot_json.is_some() {
                *c = snapshot_json;
            }
        }
        if let Ok(mut g) = self.scanning.lock() {
            *g = false;
        }
    }

    pub fn invalidate_cache(&self) {
        if let Ok(mut c) = self.cached_json.lock() {
            *c = None;
        }
    }

    pub fn status_json(&self) -> String {
        let is_scanning = self.scanning.lock().map(|g| *g).unwrap_or(false);
        let has_cache = self.cached_json.lock().map(|c| c.is_some()).unwrap_or(false);
        format!("{{\"isScanning\":{is_scanning},\"hasCachedSnapshot\":{has_cache}}}")
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use nrg_hardware::CapabilityStatus;

    #[test]
    fn rejects_rollback_and_unsigned_catalog() {
        let snap = DriverCatalogSnapshot {
            schema_version: 1,
            catalog_sequence: 1,
            expired: false,
            catalog_signature: None,
            entries: vec![],
        };
        assert!(validate_remote_catalog(2, &snap).is_err());
    }

    #[test]
    fn detects_missing_and_conflicting_drivers() {
        let dev = HardwareDeviceRecord {
            device_id: "d1".into(),
            device_name: "Unknown PCI".into(),
            manufacturer: "Generic".into(),
            category: DeviceCategory::Other,
            hardware_id: r"PCI\VEN_10EC&DEV_8125".into(),
            compatible_ids: vec![],
            device_instance_id: "inst1".into(),
            inf_name: "unknown.inf".into(),
            provider_name: "Unknown".into(),
            is_microsoft_generic: false,
            installed_version: "0.0.0.0".into(),
            driver_date: "".into(),
            problem_code: 28,
            status_text: "Error".into(),
            capability_status: CapabilityStatus::NotVerified,
        };
        let snap = build_inventory_snapshot(&[dev], &CancelToken::new()).unwrap();
        assert_eq!(snap.missing_driver_count, 1);
        assert_eq!(snap.conflict_count, 1);
    }

    #[test]
    fn official_sources_cover_all_vendors() {
        let json = official_sources_to_json();
        for v in ["Microsoft", "ASUS", "MSI", "GIGABYTE", "ASRock", "AMD", "Intel", "NVIDIA", "Realtek", "Qualcomm", "MediaTek", "Broadcom"] {
            assert!(json.contains(v));
        }
    }
}
