pub mod adapters;
pub mod capabilities;
pub mod conflict;
pub mod diffused_tube;
pub mod effects;
pub mod gateway;
pub mod pipeline;
pub mod scheduler;
pub mod sync;
pub mod transport;

pub use adapters::{inspect_asus_b850m_e_wifi, MANUFACTURER_ADAPTERS};
pub use capabilities::{
    RgbCapabilityResolver, RgbCapabilityState, RgbDeviceCapability, RgbExecutionStage,
};
pub use conflict::{ConflictKind, ConflictReport, RgbConflictGuard};
pub use diffused_tube::{diffused_tube_frame_to_json, render_diffused_tube_frame, DiffusedTubeFrame, DiffusedTubeStop};
pub use gateway::{OperationAuthDecision, OperationAuthRequest, RgbOperationCategory, SafeRgbOperationGateway};
pub use effects::{
    hsv_to_rgb, EffectDirection, EffectParams, RgbColor, RgbEffectExecutor, RgbEffectRegistry,
    ALL_EFFECTS,
};
pub use scheduler::{
    QueuedRgbOperation, RgbCancellationManager, RgbCaptureStateManager, RgbDeviceHealthMonitor,
    RgbDeviceManager, RgbDeviceSession, RgbEffectScheduler, RgbExecutionResult, RgbOperationQueue,
};
pub use sync::{CrossBrandSyncReport, DeviceSyncOutcome, RgbSyncCoordinator};
pub use transport::{MockRgbTransport, ReadOnlyRgbTransport, RgbHardwareTransport};

use nrg_core::CancelToken;
use nrg_hardware::CapabilityStatus;


pub const CORE_EFFECTS: [&str; 9] = [
    "rainbow", "static", "breathing", "spectrum-cycle", "comet",
    "aurora", "plasma", "fire", "ocean",
];

pub const EXTENDED_EFFECTS: [&str; 5] = [
    "colour-wave", "colour-chase", "pulse", "strobe", "reactive",
];

/// Backward-compatible V1.7/V1.8 request struct preserved for existing callers.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum RgbCaptureState {
    Verified,
    PendingCapture,
    DetectedOnly,
    Experimental,
    Blocked,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct RgbEffectRequest {
    pub device_id: String,
    pub effect_name: String,
    pub capability_status: CapabilityStatus,
    pub capture_state: RgbCaptureState,
    pub protocol_verified: bool,
    pub is_spd_or_firmware_write: bool,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct RgbScheduleResult {
    pub accepted: bool,
    pub reason: String,
}

pub fn is_known_effect(name: &str) -> bool {
    RgbEffectRegistry::find(name).is_some()
}

pub fn schedule_effect(req: &RgbEffectRequest, cancel: &CancelToken) -> RgbScheduleResult {
    if cancel.is_cancelled() {
        return RgbScheduleResult {
            accepted: false,
            reason: "Effect scheduling cancelled.".into(),
        };
    }
    if req.is_spd_or_firmware_write {
        return RgbScheduleResult {
            accepted: false,
            reason: "Blocked unsafe firmware/SPD write request.".into(),
        };
    }
    if matches!(
        req.capture_state,
        RgbCaptureState::PendingCapture | RgbCaptureState::DetectedOnly | RgbCaptureState::Blocked
    ) {
        return RgbScheduleResult {
            accepted: false,
            reason: "Zero-write policy enforced: PENDING CAPTURE and DETECTED ONLY devices cannot be written.".into(),
        };
    }
    if !is_known_effect(&req.effect_name) {
        return RgbScheduleResult {
            accepted: false,
            reason: format!("Unknown RGB effect: {}", req.effect_name),
        };
    }
    if !req.protocol_verified || req.capability_status != CapabilityStatus::Verified {
        return RgbScheduleResult {
            accepted: false,
            reason: "Device protocol not verified; unverified hardware writes are blocked.".into(),
        };
    }
    RgbScheduleResult {
        accepted: true,
        reason: format!("Scheduled {} for {}.", req.effect_name, req.device_id),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn all_14_effects_compute_deterministically() {
        assert_eq!(ALL_EFFECTS.len(), 14);
        for eff in ALL_EFFECTS.iter() {
            let params = EffectParams {
                effect_id: eff.id.to_owned(),
                phase_ms: 500,
                led_count: 12,
                ..EffectParams::default()
            };
            let frame = RgbEffectExecutor::compute_frame(&params).unwrap();
            assert_eq!(frame.len(), 12);
        }
    }

    #[test]
    fn enforces_zero_write_across_all_unverified_states() {
        let mut cap = inspect_asus_b850m_e_wifi("ASUS TUF GAMING B850M-E WIFI", false);
        assert_eq!(cap.state, RgbCapabilityState::PendingCapture);
        assert!(RgbCapabilityResolver::can_write_hardware(&cap).is_err());

        for state in [
            RgbCapabilityState::PendingCapture,
            RgbCapabilityState::DetectedOnly,
            RgbCapabilityState::Unsupported,
            RgbCapabilityState::NotVerified,
            RgbCapabilityState::Blocked,
            RgbCapabilityState::Experimental,
        ] {
            cap.state = state;
            cap.write_supported = true;
            cap.owner_experimental_approved = false;
            assert!(RgbCapabilityResolver::can_write_hardware(&cap).is_err());
        }
    }

    #[test]
    fn cross_brand_sync_handles_partial_and_unsupported_devices() {
        let supported = RgbDeviceCapability {
            device_id: "mock-asus".into(),
            device_name: "Mock ASUS Zone".into(),
            brand: "ASUS".into(),
            model: "Mock".into(),
            led_count: 8,
            state: RgbCapabilityState::Verified,
            protocol_name: "Mock".into(),
            read_supported: true,
            write_supported: true,
            owner_experimental_approved: false,
            limitation_note: "Mock".into(),
        };
        let detected_ram = RgbCapabilityResolver::from_detection_only(
            "ram-gskill",
            "G.SKILL Trident Z5",
            "G.SKILL",
            "F5-6000",
        );
        let transport = MockRgbTransport::default();
        let report = RgbSyncCoordinator::synchronize_group(
            &[supported, detected_ram],
            &EffectParams::default(),
            &transport,
            &CancelToken::new(),
        );
        assert!(report.overall_success);
        assert_eq!(report.succeeded_count, 1);
        assert_eq!(report.skipped_count, 1);
    }

    #[test]
    fn conflict_guard_never_terminates_third_party_apps() {
        let mut guard = RgbConflictGuard::new();
        let rep = guard.check_session("dev-1", true, true, Some("Vendor Lighting App"));
        assert!(rep.has_conflict);
        assert!(!rep.auto_terminated_third_party);
    }
}

pub use pipeline::{ApplyOutcome, ApplyRequest, OperationState, RgbOperationPipeline};
