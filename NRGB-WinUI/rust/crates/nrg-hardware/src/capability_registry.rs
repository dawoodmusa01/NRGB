use nrg_core::json_escape;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum ConnectionInterfaceType {
    PciExpress,
    UsbHid,
    UsbBulk,
    SmbusI2c,
    AcpiWmi,
    MotherboardHeader,
    Unknown,
}

impl ConnectionInterfaceType {
    pub fn as_str(&self) -> &'static str {
        match self {
            Self::PciExpress => "PCIe",
            Self::UsbHid => "USB-HID",
            Self::UsbBulk => "USB-Bulk",
            Self::SmbusI2c => "SMBus/I2C",
            Self::AcpiWmi => "ACPI/WMI",
            Self::MotherboardHeader => "Motherboard-Header",
            Self::Unknown => "Unknown",
        }
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct HardwareCapabilityProfile {
    pub manufacturer: String,
    pub model: String,
    pub hardware_id: String,
    pub compatible_ids: Vec<String>,
    pub device_instance_id: String,
    pub device_class: String,
    pub controller_identity: Option<String>,
    pub connection_type: ConnectionInterfaceType,
    pub documented_capabilities: Vec<String>,
    pub evidence_source: String,
    pub evidence_timestamp: String,
    pub verification_status: String,
    pub supported_operations: Vec<String>,
    pub unsupported_operations: Vec<String>,
    pub known_limitations: Vec<String>,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ManufacturerCapabilityProfile {
    pub manufacturer: &'static str,
    pub manufacturer_identified: bool,
    pub device_model_identified: bool,
    pub controller_identified: bool,
    pub rgb_support_documented: bool,
    pub protocol_independently_verified: bool,
    pub read_only_inspection_verified: bool,
    pub rgb_write_capability_verified: bool,
    pub default_status_for_unknown_model: &'static str,
    pub notes: &'static str,
}

pub const MANUFACTURER_CAPABILITY_PROFILES: [ManufacturerCapabilityProfile; 8] = [
    ManufacturerCapabilityProfile {
        manufacturer: "ASUS",
        manufacturer_identified: true,
        device_model_identified: true,
        controller_identified: false,
        rgb_support_documented: true,
        protocol_independently_verified: false,
        read_only_inspection_verified: false,
        rgb_write_capability_verified: false,
        default_status_for_unknown_model: "NOT VERIFIED",
        notes: "TUF GAMING B850M-E WIFI has 3x Addressable RGB Gen 2 headers documented; controller not yet captured (PENDING CAPTURE, zero-write).",
    },
    ManufacturerCapabilityProfile {
        manufacturer: "MSI",
        manufacturer_identified: true,
        device_model_identified: false,
        controller_identified: false,
        rgb_support_documented: true,
        protocol_independently_verified: false,
        read_only_inspection_verified: false,
        rgb_write_capability_verified: false,
        default_status_for_unknown_model: "NOT VERIFIED",
        notes: "Brand detection alone never grants RGB write access.",
    },
    ManufacturerCapabilityProfile {
        manufacturer: "GIGABYTE",
        manufacturer_identified: true,
        device_model_identified: false,
        controller_identified: false,
        rgb_support_documented: true,
        protocol_independently_verified: false,
        read_only_inspection_verified: false,
        rgb_write_capability_verified: false,
        default_status_for_unknown_model: "NOT VERIFIED",
        notes: "Requires verified controller model/revision and official SDK.",
    },
    ManufacturerCapabilityProfile {
        manufacturer: "ASRock",
        manufacturer_identified: true,
        device_model_identified: false,
        controller_identified: false,
        rgb_support_documented: true,
        protocol_independently_verified: false,
        read_only_inspection_verified: false,
        rgb_write_capability_verified: false,
        default_status_for_unknown_model: "NOT VERIFIED",
        notes: "No firmware flashing or guessed HID reports permitted.",
    },
    ManufacturerCapabilityProfile {
        manufacturer: "Corsair",
        manufacturer_identified: true,
        device_model_identified: false,
        controller_identified: false,
        rgb_support_documented: true,
        protocol_independently_verified: false,
        read_only_inspection_verified: false,
        rgb_write_capability_verified: false,
        default_status_for_unknown_model: "NOT VERIFIED",
        notes: "RAM detection never implies RGB write capability.",
    },
    ManufacturerCapabilityProfile {
        manufacturer: "G.SKILL",
        manufacturer_identified: true,
        device_model_identified: false,
        controller_identified: false,
        rgb_support_documented: true,
        protocol_independently_verified: false,
        read_only_inspection_verified: false,
        rgb_write_capability_verified: false,
        default_status_for_unknown_model: "DETECTED ONLY",
        notes: "Memory SPD writes strictly blocked; read-only detection only.",
    },
    ManufacturerCapabilityProfile {
        manufacturer: "Kingston",
        manufacturer_identified: true,
        device_model_identified: false,
        controller_identified: false,
        rgb_support_documented: true,
        protocol_independently_verified: false,
        read_only_inspection_verified: false,
        rgb_write_capability_verified: false,
        default_status_for_unknown_model: "DETECTED ONLY",
        notes: "Memory SPD writes strictly blocked; read-only detection only.",
    },
    ManufacturerCapabilityProfile {
        manufacturer: "TeamGroup",
        manufacturer_identified: true,
        device_model_identified: false,
        controller_identified: false,
        rgb_support_documented: true,
        protocol_independently_verified: false,
        read_only_inspection_verified: false,
        rgb_write_capability_verified: false,
        default_status_for_unknown_model: "DETECTED ONLY",
        notes: "Memory SPD writes strictly blocked; read-only detection only.",
    },
];

pub fn asus_tuf_gaming_b850m_e_wifi_profile() -> HardwareCapabilityProfile {
    HardwareCapabilityProfile {
        manufacturer: "ASUS".into(),
        model: "TUF GAMING B850M-E WIFI".into(),
        hardware_id: "PENDING_WINDOWS_CIM_CAPTURE".into(),
        compatible_ids: vec!["ACPI\\PNP0C14".into()],
        device_instance_id: "PENDING_WINDOWS_INSTANCE_ID".into(),
        device_class: "SystemBoard".into(),
        controller_identity: None,
        connection_type: ConnectionInterfaceType::MotherboardHeader,
        documented_capabilities: vec![
            "3x Addressable RGB Gen 2 headers (5V/Data/Ground)".into(),
            "AMD AM5 Socket / AMD B850 Chipset".into(),
            "Windows 11 (22H2+) & Windows 10 64-bit (21H2+)".into(),
        ],
        evidence_source: "https://www.asus.com/motherboards-components/motherboards/tuf-gaming/tuf-gaming-b850m-e-wifi/techspec/".into(),
        evidence_timestamp: "2026-12-15T00:00:00Z".into(),
        verification_status: "PENDING CAPTURE".into(),
        supported_operations: vec!["Discover".into(), "Inspect".into(), "Preview".into()],
        unsupported_operations: vec![
            "SetColor".into(),
            "SetBrightness".into(),
            "SetEffect".into(),
            "StartSynchronization".into(),
        ],
        known_limitations: vec![
            "Controller identity not yet captured on physical Windows hardware".into(),
            "Other ASUS board support does not prove compatibility with this model".into(),
            "Zero-write enforced until independent protocol & physical verification".into(),
        ],
    }
}

pub fn unknown_device_profile(manufacturer: &str, model: &str, device_class: &str) -> HardwareCapabilityProfile {
    let mfr = if manufacturer.trim().is_empty() { "UNKNOWN" } else { manufacturer.trim() };
    let mdl = if model.trim().is_empty() { "UNKNOWN" } else { model.trim() };
    HardwareCapabilityProfile {
        manufacturer: mfr.to_owned(),
        model: mdl.to_owned(),
        hardware_id: "UNKNOWN".into(),
        compatible_ids: Vec::new(),
        device_instance_id: "UNKNOWN".into(),
        device_class: device_class.to_owned(),
        controller_identity: None,
        connection_type: ConnectionInterfaceType::Unknown,
        documented_capabilities: Vec::new(),
        evidence_source: "None".into(),
        evidence_timestamp: "2026-12-15T00:00:00Z".into(),
        verification_status: "NOT VERIFIED".into(),
        supported_operations: vec!["Discover".into(), "Preview".into()],
        unsupported_operations: vec!["SetColor".into(), "SetBrightness".into(), "SetEffect".into()],
        known_limitations: vec!["Unknown model remains NOT VERIFIED; brand alone never grants capability.".into()],
    }
}

pub fn profile_to_json(p: &HardwareCapabilityProfile) -> String {
    let docs: Vec<String> = p.documented_capabilities.iter().map(|s| format!("\"{}\"", json_escape(s))).collect();
    let sup: Vec<String> = p.supported_operations.iter().map(|s| format!("\"{}\"", json_escape(s))).collect();
    let unsup: Vec<String> = p.unsupported_operations.iter().map(|s| format!("\"{}\"", json_escape(s))).collect();
    let lims: Vec<String> = p.known_limitations.iter().map(|s| format!("\"{}\"", json_escape(s))).collect();
    let ctrl = p.controller_identity.as_deref().unwrap_or("UNVERIFIED / NOT CAPTURED");
    format!(
        "{{\"manufacturer\":\"{}\",\"model\":\"{}\",\"hardwareId\":\"{}\",\"deviceInstanceId\":\"{}\",\"deviceClass\":\"{}\",\"controllerIdentity\":\"{}\",\"connectionType\":\"{}\",\"documentedCapabilities\":[{}],\"evidenceSource\":\"{}\",\"evidenceTimestamp\":\"{}\",\"verificationStatus\":\"{}\",\"supportedOperations\":[{}],\"unsupportedOperations\":[{}],\"knownLimitations\":[{}]}}",
        json_escape(&p.manufacturer),
        json_escape(&p.model),
        json_escape(&p.hardware_id),
        json_escape(&p.device_instance_id),
        json_escape(&p.device_class),
        json_escape(ctrl),
        p.connection_type.as_str(),
        docs.join(","),
        json_escape(&p.evidence_source),
        json_escape(&p.evidence_timestamp),
        json_escape(&p.verification_status),
        sup.join(","),
        unsup.join(","),
        lims.join(","),
    )
}

pub fn registry_to_json() -> String {
    let asus = asus_tuf_gaming_b850m_e_wifi_profile();
    format!("{{\"profiles\":[{}]}}", profile_to_json(&asus))
}

pub fn manufacturer_profiles_to_json() -> String {
    let items: Vec<String> = MANUFACTURER_CAPABILITY_PROFILES
        .iter()
        .map(|m| {
            format!(
                "{{\"manufacturer\":\"{}\",\"manufacturerIdentified\":{},\"deviceModelIdentified\":{},\"controllerIdentified\":{},\"rgbSupportDocumented\":{},\"protocolIndependentlyVerified\":{},\"readOnlyInspectionVerified\":{},\"rgbWriteCapabilityVerified\":{},\"defaultUnknownStatus\":\"{}\",\"notes\":\"{}\"}}",
                m.manufacturer,
                m.manufacturer_identified,
                m.device_model_identified,
                m.controller_identified,
                m.rgb_support_documented,
                m.protocol_independently_verified,
                m.read_only_inspection_verified,
                m.rgb_write_capability_verified,
                m.default_status_for_unknown_model,
                json_escape(m.notes),
            )
        })
        .collect();
    format!("{{\"manufacturers\":[{}]}}", items.join(","))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn asus_b850m_e_wifi_stays_pending_capture_zero_write() {
        let p = asus_tuf_gaming_b850m_e_wifi_profile();
        assert_eq!(p.verification_status, "PENDING CAPTURE");
        assert!(p.controller_identity.is_none());
        assert!(!p.supported_operations.contains(&"SetColor".to_string()));
        assert!(p.unsupported_operations.contains(&"SetColor".to_string()));
    }

    #[test]
    fn unknown_model_stays_not_verified() {
        let p = unknown_device_profile("ASUS", "", "Motherboard");
        assert_eq!(p.model, "UNKNOWN");
        assert_eq!(p.verification_status, "NOT VERIFIED");
    }

    #[test]
    fn all_eight_manufacturers_present() {
        assert_eq!(MANUFACTURER_CAPABILITY_PROFILES.len(), 8);
        for m in MANUFACTURER_CAPABILITY_PROFILES.iter() {
            assert!(!m.protocol_independently_verified);
            assert!(!m.rgb_write_capability_verified);
        }
    }
}
