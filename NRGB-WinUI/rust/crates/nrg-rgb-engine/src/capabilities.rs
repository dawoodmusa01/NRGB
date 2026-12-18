#[repr(i32)]
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum RgbCapabilityState {
    Verified = 0,
    Compatible = 1,
    DetectedOnly = 2,
    Unsupported = 3,
    Experimental = 4,
    PendingCapture = 5,
    NotVerified = 6,
    Blocked = 7,
}

#[repr(i32)]
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum RgbExecutionStage {
    PreviewOnly = 0,
    EffectCalculation = 1,
    HardwareDetection = 2,
    CapabilityVerified = 3,
    HardwareOperationAccepted = 4,
    HardwareOperationCompleted = 5,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct RgbDeviceCapability {
    pub device_id: String,
    pub device_name: String,
    pub brand: String,
    pub model: String,
    pub led_count: u16,
    pub state: RgbCapabilityState,
    pub protocol_name: String,
    pub read_supported: bool,
    pub write_supported: bool,
    pub owner_experimental_approved: bool,
    pub limitation_note: String,
}

pub struct RgbCapabilityResolver;

impl RgbCapabilityResolver {
    /// Enforces mandatory zero-write rules:
    /// PENDING CAPTURE, DETECTED ONLY, UNSUPPORTED, NOT VERIFIED, BLOCKED = zero-write.
    /// EXPERIMENTAL = no write without explicit owner approval.
    pub fn can_write_hardware(cap: &RgbDeviceCapability) -> Result<(), &'static str> {
        if !cap.write_supported {
            return Err("Device has no verified write transport; kept read-only.");
        }
        match cap.state {
            RgbCapabilityState::Verified | RgbCapabilityState::Compatible => Ok(()),
            RgbCapabilityState::Experimental => {
                if cap.owner_experimental_approved {
                    Ok(())
                } else {
                    Err("EXPERIMENTAL device requires explicit owner approval before write.")
                }
            }
            RgbCapabilityState::PendingCapture => {
                Err("Zero-write enforced: PENDING CAPTURE device cannot be written.")
            }
            RgbCapabilityState::DetectedOnly => {
                Err("Zero-write enforced: DETECTED ONLY device cannot be written.")
            }
            RgbCapabilityState::Unsupported => {
                Err("Zero-write enforced: UNSUPPORTED device cannot be written.")
            }
            RgbCapabilityState::NotVerified => {
                Err("Zero-write enforced: NOT VERIFIED device cannot be written.")
            }
            RgbCapabilityState::Blocked => {
                Err("Zero-write enforced: BLOCKED device cannot be written.")
            }
        }
    }

    /// Detecting a RAM module or motherboard never implies RGB control capability.
    pub fn from_detection_only(
        device_id: &str,
        device_name: &str,
        brand: &str,
        model: &str,
    ) -> RgbDeviceCapability {
        RgbDeviceCapability {
            device_id: device_id.to_owned(),
            device_name: device_name.to_owned(),
            brand: brand.to_owned(),
            model: model.to_owned(),
            led_count: 0,
            state: RgbCapabilityState::DetectedOnly,
            protocol_name: "None (Read-Only Detection)".into(),
            read_supported: true,
            write_supported: false,
            owner_experimental_approved: false,
            limitation_note: "Detected only; protocol/controller not verified for RGB writes.".into(),
        }
    }
}
