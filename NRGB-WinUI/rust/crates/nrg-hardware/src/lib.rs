pub mod capability_registry;
pub mod discovery;
pub mod evidence;

pub use capability_registry::{
    asus_tuf_gaming_b850m_e_wifi_profile, manufacturer_profiles_to_json, profile_to_json,
    registry_to_json, unknown_device_profile, ConnectionInterfaceType, HardwareCapabilityProfile,
    ManufacturerCapabilityProfile, MANUFACTURER_CAPABILITY_PROFILES,
};
pub use evidence::{
    CapabilityEvidence, CapabilityTransitionAudit, ConfidenceClassification, EvidenceLedger,
    EvidenceType,
};

pub const MAX_DISCOVERY_DEVICES: usize = 512;
pub const DEFAULT_DISCOVERY_TIMEOUT_MS: u64 = 5000;

use std::collections::HashSet;
use nrg_core::{json_escape, log_event, CancelToken, LogSeverity, NrgErrorCode};

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum DeviceCategory {
    MotherboardChipset = 0,
    Gpu = 1,
    Network = 2,
    Audio = 3,
    Storage = 4,
    UsbController = 5,
    MemoryController = 6,
    LightingController = 7,
    Other = 8,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum CapabilityStatus {
    Verified = 0,
    Experimental = 1,
    Unsupported = 2,
    Blocked = 3,
    NotVerified = 4,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct HardwareDeviceRecord {
    pub device_id: String,
    pub device_name: String,
    pub manufacturer: String,
    pub category: DeviceCategory,
    pub hardware_id: String,
    pub compatible_ids: Vec<String>,
    pub device_instance_id: String,
    pub inf_name: String,
    pub provider_name: String,
    pub is_microsoft_generic: bool,
    pub installed_version: String,
    pub driver_date: String,
    pub problem_code: u32,
    pub status_text: String,
    pub capability_status: CapabilityStatus,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct MotherboardInfo {
    pub manufacturer: String,
    pub model: String,
    pub revision: String,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct BiosInfo {
    pub vendor: String,
    pub version: String,
    pub release_date: String,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct OsInfo {
    pub caption: String,
    pub build_number: String,
    pub architecture: String,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct HardwareInventory {
    pub os: OsInfo,
    pub motherboard: MotherboardInfo,
    pub bios: BiosInfo,
    pub devices: Vec<HardwareDeviceRecord>,
    pub host_supported: bool,
    pub warnings: Vec<String>,
}

/// Deduplicates PnP device records by device_instance_id (falling back to device_id).
pub fn deduplicate_devices(devices: Vec<HardwareDeviceRecord>) -> Vec<HardwareDeviceRecord> {
    let mut seen = HashSet::new();
    let mut out = Vec::with_capacity(devices.len());
    for dev in devices {
        let key = if dev.device_instance_id.trim().is_empty() {
            dev.device_id.to_ascii_lowercase()
        } else {
            dev.device_instance_id.to_ascii_lowercase()
        };
        if seen.insert(key) {
            out.push(dev);
        }
    }
    out
}

/// Identifies vendor from PnP VID/VEN tokens and provider strings without guessing motherboard
/// manufacturer from unrelated peripherals.
pub fn identify_manufacturer(hardware_id: &str, provider_name: &str) -> &'static str {
    let hw = hardware_id.to_ascii_uppercase();
    let prov = provider_name.to_ascii_uppercase();
    if hw.contains("VEN_1002") || prov.contains("AMD") || prov.contains("ADVANCED MICRO DEVICES") {
        "AMD"
    } else if hw.contains("VEN_8086") || prov.contains("INTEL") {
        "Intel"
    } else if hw.contains("VEN_10DE") || prov.contains("NVIDIA") {
        "NVIDIA"
    } else if hw.contains("VID_0B05") || prov.contains("ASUS") || prov.contains("ASUSTEK") {
        "ASUS"
    } else if hw.contains("VID_1462") || prov.contains("MSI") || prov.contains("MICRO-STAR") {
        "MSI"
    } else if hw.contains("VID_1458") || prov.contains("GIGABYTE") {
        "GIGABYTE"
    } else if hw.contains("VID_26CE") || prov.contains("ASROCK") {
        "ASRock"
    } else if hw.contains("VEN_10EC") || prov.contains("REALTEK") {
        "Realtek"
    } else if hw.contains("VEN_17CB") || prov.contains("QUALCOMM") || prov.contains("ATHEROS") {
        "Qualcomm"
    } else if hw.contains("VEN_14C3") || prov.contains("MEDIATEK") {
        "MediaTek"
    } else if hw.contains("VEN_14E4") || prov.contains("BROADCOM") {
        "Broadcom"
    } else if hw.contains("VID_1B1C") || prov.contains("CORSAIR") {
        "Corsair"
    } else if prov.contains("G.SKILL") || prov.contains("GSKILL") {
        "G.SKILL"
    } else if hw.contains("VID_0951") || prov.contains("KINGSTON") {
        "Kingston"
    } else if prov.contains("TEAMGROUP") || prov.contains("TEAM GROUP") {
        "TeamGroup"
    } else {
        "Generic"
    }
}

/// Detecting a RAM module never implies its RGB controller is verified or writable.
pub fn ram_detection_implies_rgb_control(category: DeviceCategory) -> bool {
    let _ = category;
    false
}

/// Read-only Windows PnP + BIOS/OS hardware discovery. On non-Windows hosts, returns an
/// honest UnsupportedOnHost error without inventing hardware records.
pub fn discover_hardware_inventory(cancel: &CancelToken) -> Result<HardwareInventory, NrgErrorCode> {
    if cancel.is_cancelled() {
        return Err(NrgErrorCode::Cancelled);
    }

    #[cfg(windows)]
    {
        discover_windows_impl(cancel)
    }

    #[cfg(not(windows))]
    {
        log_event(
            LogSeverity::Warning,
            "nrg-hardware",
            "Windows PnP/BIOS enumeration is unsupported on non-Windows host.",
        );
        Err(NrgErrorCode::UnsupportedOnHost)
    }
}

#[cfg(windows)]
fn query_reg_value(key: &str, value_name: &str) -> String {
    let out = std::process::Command::new("reg.exe")
        .args(["query", key, "/v", value_name])
        .output();
    let Ok(out) = out else {
        return "Unknown".into();
    };
    if !out.status.success() {
        return "Unknown".into();
    }
    let text = String::from_utf8_lossy(&out.stdout);
    for line in text.lines() {
        if line.contains(value_name) {
            if let Some(idx) = line.find("REG_SZ") {
                return line[idx + 6..].trim().to_owned();
            }
        }
    }
    "Unknown".into()
}

#[cfg(windows)]
fn discover_windows_impl(cancel: &CancelToken) -> Result<HardwareInventory, NrgErrorCode> {
    use std::process::Command;

    if cancel.is_cancelled() {
        return Err(NrgErrorCode::Cancelled);
    }

    let bios_key = r"HKLM\HARDWARE\DESCRIPTION\System\BIOS";
    let os_key = r"HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion";
    let mb_mfg = query_reg_value(bios_key, "BaseBoardManufacturer");
    let mb_model = query_reg_value(bios_key, "BaseBoardProduct");
    let mb_rev = query_reg_value(bios_key, "BaseBoardVersion");
    let bios_vendor = query_reg_value(bios_key, "BIOSVendor");
    let bios_ver = query_reg_value(bios_key, "BIOSVersion");
    let bios_date = query_reg_value(bios_key, "BIOSReleaseDate");
    let os_name = query_reg_value(os_key, "ProductName");
    let os_build = query_reg_value(os_key, "CurrentBuildNumber");

    let mut devices = Vec::new();
    let mut warnings = Vec::new();
    if let Ok(out) = Command::new("pnputil.exe")
        .args(["/enum-devices", "/connected", "/ids"])
        .output()
    {
        if out.status.success() {
            let text = String::from_utf8_lossy(&out.stdout);
            let mut cur_inst = String::new();
            let mut cur_desc = String::new();
            let mut cur_class = String::new();
            let mut cur_mfg = String::new();
            let mut cur_status = String::new();
            let mut cur_inf = String::new();
            let mut cur_hwid = String::new();

            let flush = |devices: &mut Vec<HardwareDeviceRecord>,
                         inst: &str,
                         desc: &str,
                         cls: &str,
                         mfg: &str,
                         st: &str,
                         inf: &str,
                         hwid: &str| {
                if inst.is_empty() || devices.len() >= 512 {
                    return;
                }
                let cat = match cls.to_ascii_lowercase().as_str() {
                    "display" => DeviceCategory::Gpu,
                    "net" => DeviceCategory::Network,
                    "media" => DeviceCategory::Audio,
                    "diskdrive" | "hdc" | "scsiadapter" => DeviceCategory::Storage,
                    "usb" => DeviceCategory::UsbController,
                    "system" => DeviceCategory::MotherboardChipset,
                    _ => DeviceCategory::Other,
                };
                let resolved_mfg = identify_manufacturer(hwid, mfg);
                devices.push(HardwareDeviceRecord {
                    device_id: inst.to_owned(),
                    device_name: if desc.is_empty() { "Unknown Device".into() } else { desc.to_owned() },
                    manufacturer: resolved_mfg.to_owned(),
                    category: cat,
                    hardware_id: hwid.to_owned(),
                    compatible_ids: Vec::new(),
                    device_instance_id: inst.to_owned(),
                    inf_name: if inf.is_empty() { "unknown.inf".into() } else { inf.to_owned() },
                    provider_name: mfg.to_owned(),
                    is_microsoft_generic: mfg.eq_ignore_ascii_case("Microsoft"),
                    installed_version: "0.0.0.0".into(),
                    driver_date: String::new(),
                    problem_code: 0,
                    status_text: if st.is_empty() { "Unknown".into() } else { st.to_owned() },
                    capability_status: CapabilityStatus::NotVerified,
                });
            };

            for line in text.lines() {
                if cancel.is_cancelled() {
                    return Err(NrgErrorCode::Cancelled);
                }
                let t = line.trim();
                if t.is_empty() {
                    flush(&mut devices, &cur_inst, &cur_desc, &cur_class, &cur_mfg, &cur_status, &cur_inf, &cur_hwid);
                    cur_inst.clear();
                    cur_desc.clear();
                    cur_class.clear();
                    cur_mfg.clear();
                    cur_status.clear();
                    cur_inf.clear();
                    cur_hwid.clear();
                    continue;
                }
                if let Some((k, v)) = t.split_once(':') {
                    let key = k.trim();
                    let val = v.trim();
                    match key {
                        "Instance ID" => cur_inst = val.to_owned(),
                        "Device Description" => cur_desc = val.to_owned(),
                        "Class Name" => cur_class = val.to_owned(),
                        "Manufacturer Name" => cur_mfg = val.to_owned(),
                        "Status" => cur_status = val.to_owned(),
                        "Driver Name" => cur_inf = val.to_owned(),
                        _ if cur_hwid.is_empty() && (val.starts_with("PCI\\") || val.starts_with("USB\\") || val.starts_with("ACPI\\")) => {
                            cur_hwid = val.to_owned();
                        }
                        _ => {}
                    }
                }
            }
            flush(&mut devices, &cur_inst, &cur_desc, &cur_class, &cur_mfg, &cur_status, &cur_inf, &cur_hwid);
        } else {
            warnings.push(format!("pnputil exited with status {}", out.status));
        }
    } else {
        warnings.push("pnputil.exe failed to launch.".into());
    }

    Ok(HardwareInventory {
        os: OsInfo {
            caption: os_name,
            build_number: os_build,
            architecture: std::env::consts::ARCH.to_owned(),
        },
        motherboard: MotherboardInfo {
            manufacturer: mb_mfg,
            model: mb_model,
            revision: mb_rev,
        },
        bios: BiosInfo {
            vendor: bios_vendor,
            version: bios_ver,
            release_date: bios_date,
        },
        devices: deduplicate_devices(devices),
        host_supported: true,
        warnings,
    })
}

pub fn inventory_to_json(inv: &HardwareInventory) -> String {
    format!(
        "{{\"hostSupported\":{},\"os\":\"{}\",\"build\":\"{}\",\"arch\":\"{}\",\"motherboard\":\"{} {}\",\"revision\":\"{}\",\"bios\":\"{} {}\",\"deviceCount\":{}}}",
        inv.host_supported,
        json_escape(&inv.os.caption),
        json_escape(&inv.os.build_number),
        json_escape(&inv.os.architecture),
        json_escape(&inv.motherboard.manufacturer),
        json_escape(&inv.motherboard.model),
        json_escape(&inv.motherboard.revision),
        json_escape(&inv.bios.vendor),
        json_escape(&inv.bios.version),
        inv.devices.len()
    )
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn identifies_all_v18_ecosystems() {
        assert_eq!(identify_manufacturer(r"PCI\VEN_1002&DEV_744C", ""), "AMD");
        assert_eq!(identify_manufacturer(r"PCI\VEN_8086&DEV_A780", ""), "Intel");
        assert_eq!(identify_manufacturer(r"PCI\VEN_10DE&DEV_2684", ""), "NVIDIA");
        assert_eq!(identify_manufacturer(r"PCI\VEN_10EC&DEV_8125", ""), "Realtek");
        assert_eq!(identify_manufacturer(r"PCI\VEN_17CB&DEV_1103", ""), "Qualcomm");
        assert_eq!(identify_manufacturer(r"PCI\VEN_14C3&DEV_7922", ""), "MediaTek");
        assert_eq!(identify_manufacturer(r"PCI\VEN_14E4&DEV_165F", ""), "Broadcom");
        assert_eq!(identify_manufacturer(r"USB\VID_0B05&PID_19AF", ""), "ASUS");
        assert_eq!(identify_manufacturer(r"USB\VID_1462&PID_7C91", ""), "MSI");
        assert_eq!(identify_manufacturer(r"USB\VID_1458&PID_5702", ""), "GIGABYTE");
        assert_eq!(identify_manufacturer(r"USB\VID_26CE&PID_01A2", ""), "ASRock");
        assert_eq!(identify_manufacturer(r"USB\VID_1B1C&PID_0C1A", ""), "Corsair");
        assert_eq!(identify_manufacturer("", "G.SKILL International"), "G.SKILL");
        assert_eq!(identify_manufacturer(r"USB\VID_0951&PID_16D5", ""), "Kingston");
        assert_eq!(identify_manufacturer("", "TeamGroup Inc."), "TeamGroup");
        assert!(!ram_detection_implies_rgb_control(DeviceCategory::MemoryController));
    }
}
