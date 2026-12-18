use crate::capabilities::{RgbCapabilityState, RgbDeviceCapability};

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ManufacturerAdapterSpec {
    pub adapter_id: &'static str,
    pub brand: &'static str,
    pub transport_api: &'static str,
    pub exact_model_requirement: &'static str,
    pub read_capabilities: &'static str,
    pub write_capabilities: &'static str,
    pub limitations: &'static str,
    pub verification_evidence: &'static str,
}

pub const MANUFACTURER_ADAPTERS: [ManufacturerAdapterSpec; 8] = [
    ManufacturerAdapterSpec {
        adapter_id: "asus-aura",
        brand: "ASUS",
        transport_api: "Official ASUS Aura SDK / documented USB HID VID_0B05",
        exact_model_requirement: "ASUS TUF GAMING B850M-E WIFI (Rev 1.xx) or verified PID_19AF",
        read_capabilities: "Read-only PnP / baseboard & zone inventory",
        write_capabilities: "Gated: zero-write until controller, protocol & capability verified",
        limitations: "Motherboard detection alone never grants Aura write access",
        verification_evidence: "NOT VERIFIED on physical ASUS TUF GAMING B850M-E WIFI hardware",
    },
    ManufacturerAdapterSpec {
        adapter_id: "msi-vendor-lighting",
        brand: "MSI",
        transport_api: "Official MSI Vendor Lighting SDK",
        exact_model_requirement: "Verified MSI motherboard / USB LED controller PID",
        read_capabilities: "Read-only PnP / SDK device enumeration",
        write_capabilities: "Gated behind verified SDK session",
        limitations: "Requires official MSI SDK; no guessed SMBus writes",
        verification_evidence: "NOT VERIFIED on physical hardware",
    },
    ManufacturerAdapterSpec {
        adapter_id: "gigabyte-vendor-lighting",
        brand: "GIGABYTE",
        transport_api: "Official GIGABYTE Vendor Lighting SDK",
        exact_model_requirement: "Verified GIGABYTE controller model & revision",
        read_capabilities: "Read-only PnP enumeration",
        write_capabilities: "Gated behind verified SDK/controller",
        limitations: "No direct SMBus or firmware writes",
        verification_evidence: "NOT VERIFIED on physical hardware",
    },
    ManufacturerAdapterSpec {
        adapter_id: "asrock-vendor-lighting",
        brand: "ASRock",
        transport_api: "Official ASRock Vendor Lighting SDK",
        exact_model_requirement: "Verified ASRock motherboard LED controller",
        read_capabilities: "Read-only PnP enumeration",
        write_capabilities: "Gated behind verified SDK/controller",
        limitations: "No firmware flashing or guessed HID reports",
        verification_evidence: "NOT VERIFIED on physical hardware",
    },
    ManufacturerAdapterSpec {
        adapter_id: "corsair-vendor-lighting",
        brand: "Corsair",
        transport_api: "Official Corsair Vendor Lighting SDK",
        exact_model_requirement: "Verified Corsair USB/Vendor Lighting controller",
        read_capabilities: "Read-only device/channel enumeration",
        write_capabilities: "Gated behind verified SDK session; RAM SPD untouched",
        limitations: "RAM detection does not imply RGB write capability",
        verification_evidence: "NOT VERIFIED on physical hardware",
    },
    ManufacturerAdapterSpec {
        adapter_id: "gskill-trident",
        brand: "G.SKILL",
        transport_api: "Documented vendor utility / read-only SMBus inventory",
        exact_model_requirement: "Verified G.SKILL memory lighting module",
        read_capabilities: "Read-only SPD/module detection",
        write_capabilities: "Zero-write (DETECTED ONLY) — unsafe RAM/SPD writes blocked",
        limitations: "Never writes RAM SPD data or guessed SMBus commands",
        verification_evidence: "NOT VERIFIED on physical hardware",
    },
    ManufacturerAdapterSpec {
        adapter_id: "kingston-fury",
        brand: "Kingston",
        transport_api: "Documented Kingston FURY CTRL / read-only detection",
        exact_model_requirement: "Verified Kingston FURY RGB module",
        read_capabilities: "Read-only module detection",
        write_capabilities: "Zero-write (DETECTED ONLY) unless verified protocol active",
        limitations: "Never writes RAM SPD data",
        verification_evidence: "NOT VERIFIED on physical hardware",
    },
    ManufacturerAdapterSpec {
        adapter_id: "teamgroup-tforce",
        brand: "TeamGroup",
        transport_api: "Motherboard ARGB header / read-only detection",
        exact_model_requirement: "Verified TeamGroup T-FORCE module",
        read_capabilities: "Read-only module detection",
        write_capabilities: "Zero-write (DETECTED ONLY) unless motherboard ARGB verified",
        limitations: "Never writes RAM SPD data",
        verification_evidence: "NOT VERIFIED on physical hardware",
    },
];

/// Evaluates ASUS TUF GAMING B850M-E WIFI read-only discovery without assuming Aura control.
pub fn inspect_asus_b850m_e_wifi(
    motherboard_model: &str,
    controller_verified: bool,
) -> RgbDeviceCapability {
    let is_target = motherboard_model
        .to_ascii_uppercase()
        .contains("TUF GAMING B850M-E WIFI");
    if !is_target {
        return RgbDeviceCapability {
            device_id: "asus-mb-unknown".into(),
            device_name: "Motherboard Lighting".into(),
            brand: "ASUS".into(),
            model: motherboard_model.to_owned(),
            led_count: 0,
            state: RgbCapabilityState::NotVerified,
            protocol_name: "Unverified".into(),
            read_supported: true,
            write_supported: false,
            owner_experimental_approved: false,
            limitation_note: "Exact ASUS model not matched; zero-write enforced.".into(),
        };
    }

    RgbDeviceCapability {
        device_id: "asus-tuf-b850m-e-wifi-aura".into(),
        device_name: "ASUS TUF GAMING B850M-E WIFI Aura Zones".into(),
        brand: "ASUS".into(),
        model: "TUF GAMING B850M-E WIFI".into(),
        led_count: if controller_verified { 16 } else { 0 },
        state: if controller_verified {
            RgbCapabilityState::Verified
        } else {
            RgbCapabilityState::PendingCapture
        },
        protocol_name: if controller_verified {
            "ASUS Aura USB HID (Verified)".into()
        } else {
            "ASUS Aura (Pending Controller Capture)".into()
        },
        read_supported: true,
        write_supported: controller_verified,
        owner_experimental_approved: false,
        limitation_note: if controller_verified {
            "Controller and protocol verified.".into()
        } else {
            "Motherboard detected; Aura writes remain blocked (PENDING CAPTURE) until physical controller is verified.".into()
        },
    }
}
