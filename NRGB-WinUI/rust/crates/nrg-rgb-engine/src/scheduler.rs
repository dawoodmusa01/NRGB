use std::collections::{HashMap, VecDeque};
use nrg_core::CancelToken;
use crate::capabilities::{
    RgbCapabilityResolver, RgbCapabilityState, RgbDeviceCapability, RgbExecutionStage,
};
use crate::effects::{EffectParams, RgbColor, RgbEffectExecutor};
use crate::transport::RgbHardwareTransport;

pub const MAX_QUEUED_RGB_OPS: usize = 64;

#[derive(Debug, Clone, PartialEq)]
pub struct RgbDeviceSession {
    pub device_id: String,
    pub connected: bool,
    pub active_effect: Option<String>,
}

#[derive(Debug, Default)]
pub struct RgbDeviceManager {
    devices: HashMap<String, RgbDeviceCapability>,
    sessions: HashMap<String, RgbDeviceSession>,
}

impl RgbDeviceManager {
    pub fn register_device(&mut self, cap: RgbDeviceCapability) {
        let id = cap.device_id.clone();
        self.devices.insert(id.clone(), cap);
        self.sessions.entry(id.clone()).or_insert(RgbDeviceSession {
            device_id: id,
            connected: true,
            active_effect: None,
        });
    }

    pub fn mark_disconnected(&mut self, device_id: &str) {
        if let Some(s) = self.sessions.get_mut(device_id) {
            s.connected = false;
            s.active_effect = None;
        }
    }

    pub fn get(&self, device_id: &str) -> Option<&RgbDeviceCapability> {
        self.devices.get(device_id)
    }

    pub fn list(&self) -> Vec<&RgbDeviceCapability> {
        self.devices.values().collect()
    }
}

#[derive(Debug, Default)]
pub struct RgbCaptureStateManager;

impl RgbCaptureStateManager {
    pub fn is_zero_write(state: RgbCapabilityState) -> bool {
        matches!(
            state,
            RgbCapabilityState::PendingCapture
                | RgbCapabilityState::DetectedOnly
                | RgbCapabilityState::Unsupported
                | RgbCapabilityState::NotVerified
                | RgbCapabilityState::Blocked
        )
    }
}

#[derive(Debug, Default)]
pub struct RgbCancellationManager {
    tokens: HashMap<String, CancelToken>,
}

impl RgbCancellationManager {
    pub fn issue(&mut self, operation_id: &str) -> CancelToken {
        let tok = CancelToken::new();
        self.tokens.insert(operation_id.to_owned(), tok.clone());
        tok
    }

    pub fn cancel(&self, operation_id: &str) -> bool {
        if let Some(tok) = self.tokens.get(operation_id) {
            tok.cancel();
            true
        } else {
            false
        }
    }
}

#[derive(Debug, Default)]
pub struct RgbDeviceHealthMonitor;

impl RgbDeviceHealthMonitor {
    pub fn check_session(session: &RgbDeviceSession) -> Result<(), &'static str> {
        if session.connected {
            Ok(())
        } else {
            Err("Device disconnected; stopping scheduled animation.")
        }
    }
}

#[derive(Debug, Clone)]
pub struct QueuedRgbOperation {
    pub device_id: String,
    pub params: EffectParams,
}

#[derive(Debug, Default)]
pub struct RgbOperationQueue {
    queue: VecDeque<QueuedRgbOperation>,
}

impl RgbOperationQueue {
    pub fn enqueue(&mut self, op: QueuedRgbOperation) -> Result<(), &'static str> {
        if self.queue.len() >= MAX_QUEUED_RGB_OPS {
            return Err("RGB operation queue is full (bounded at 64 operations).");
        }
        self.queue.push_back(op);
        Ok(())
    }

    pub fn pop(&mut self) -> Option<QueuedRgbOperation> {
        self.queue.pop_front()
    }

    pub fn clear(&mut self) {
        self.queue.clear();
    }

    pub fn enqueue_dedup(&mut self, op: QueuedRgbOperation) -> Result<bool, &'static str> {
        if self.queue.iter().any(|q| q.device_id == op.device_id && q.params.effect_id == op.params.effect_id && q.params.phase_ms == op.params.phase_ms) {
            return Ok(false);
        }
        self.enqueue(op)?;
        Ok(true)
    }
}

#[derive(Debug, Clone, PartialEq)]
pub struct RgbExecutionResult {
    pub accepted: bool,
    pub stage: RgbExecutionStage,
    pub preview_colors: Vec<RgbColor>,
    pub message: String,
}

pub struct RgbEffectScheduler;

impl RgbEffectScheduler {
    /// Preview-only calculation: never writes to hardware.
    pub fn preview(params: &EffectParams) -> RgbExecutionResult {
        match RgbEffectExecutor::compute_frame(params) {
            Ok(colors) => RgbExecutionResult {
                accepted: true,
                stage: RgbExecutionStage::PreviewOnly,
                preview_colors: colors,
                message: format!("Preview calculated for '{}' (zero hardware writes).", params.effect_id),
            },
            Err(err) => RgbExecutionResult {
                accepted: false,
                stage: RgbExecutionStage::PreviewOnly,
                preview_colors: Vec::new(),
                message: err.into(),
            },
        }
    }

    /// Executes an effect against a capability-verified device session & transport.
    pub fn execute_on_device(
        cap: &RgbDeviceCapability,
        session: &RgbDeviceSession,
        params: &EffectParams,
        transport: &dyn RgbHardwareTransport,
        cancel: &CancelToken,
    ) -> RgbExecutionResult {
        if cancel.is_cancelled() {
            return RgbExecutionResult {
                accepted: false,
                stage: RgbExecutionStage::HardwareDetection,
                preview_colors: Vec::new(),
                message: "RGB operation cancelled.".into(),
            };
        }
        if let Err(err) = RgbDeviceHealthMonitor::check_session(session) {
            return RgbExecutionResult {
                accepted: false,
                stage: RgbExecutionStage::HardwareDetection,
                preview_colors: Vec::new(),
                message: err.into(),
            };
        }
        if let Err(err) = RgbCapabilityResolver::can_write_hardware(cap) {
            return RgbExecutionResult {
                accepted: false,
                stage: RgbExecutionStage::HardwareDetection,
                preview_colors: Vec::new(),
                message: err.into(),
            };
        }
        let frame = match RgbEffectExecutor::compute_frame(params) {
            Ok(f) => f,
            Err(err) => {
                return RgbExecutionResult {
                    accepted: false,
                    stage: RgbExecutionStage::EffectCalculation,
                    preview_colors: Vec::new(),
                    message: err.into(),
                };
            }
        };
        match transport.write_frame(cap, &frame) {
            Ok(()) => RgbExecutionResult {
                accepted: true,
                stage: RgbExecutionStage::HardwareOperationCompleted,
                preview_colors: frame,
                message: format!("Applied '{}' via {}.", params.effect_id, transport.transport_name()),
            },
            Err(err) => RgbExecutionResult {
                accepted: false,
                stage: RgbExecutionStage::HardwareOperationAccepted,
                preview_colors: frame,
                message: err,
            },
        }
    }
}
