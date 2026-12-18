use std::sync::{Arc, Mutex};
use crate::capabilities::{RgbCapabilityResolver, RgbDeviceCapability};
use crate::effects::RgbColor;

/// Modular hardware transport trait separating discovery, capability negotiation,
/// read/write operations, session ownership, and error recovery.
pub trait RgbHardwareTransport: Send + Sync {
    fn transport_name(&self) -> &'static str;
    fn is_physical_hardware(&self) -> bool;
    fn write_frame(&self, cap: &RgbDeviceCapability, colors: &[RgbColor]) -> Result<(), String>;
}

/// Read-only transport used for all unverified or detected-only hardware.
pub struct ReadOnlyRgbTransport;

impl RgbHardwareTransport for ReadOnlyRgbTransport {
    fn transport_name(&self) -> &'static str {
        "ReadOnlyGuardTransport"
    }

    fn is_physical_hardware(&self) -> bool {
        false
    }

    fn write_frame(&self, cap: &RgbDeviceCapability, _colors: &[RgbColor]) -> Result<(), String> {
        let _ = RgbCapabilityResolver::can_write_hardware(cap).map_err(str::to_owned)?;
        Err("ReadOnlyRgbTransport never transmits hardware writes.".into())
    }
}

/// Mock hardware transport strictly for automated unit and integration tests.
/// Mock tests must never be reported as physical hardware verification.
#[derive(Default)]
pub struct MockRgbTransport {
    pub frames_written: Arc<Mutex<Vec<(String, Vec<RgbColor>)>>>,
    pub simulate_disconnect: bool,
}

impl RgbHardwareTransport for MockRgbTransport {
    fn transport_name(&self) -> &'static str {
        "MockRgbTransport (TEST ONLY — NOT PHYSICAL HARDWARE)"
    }

    fn is_physical_hardware(&self) -> bool {
        false
    }

    fn write_frame(&self, cap: &RgbDeviceCapability, colors: &[RgbColor]) -> Result<(), String> {
        RgbCapabilityResolver::can_write_hardware(cap).map_err(str::to_owned)?;
        if self.simulate_disconnect {
            return Err(format!("Mock device {} disconnected.", cap.device_id));
        }
        if let Ok(mut guard) = self.frames_written.lock() {
            guard.push((cap.device_id.clone(), colors.to_vec()));
        }
        Ok(())
    }
}
