use std::collections::HashSet;

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum ConflictKind {
    CompetingRgbController,
    DuplicateDeviceSession,
    ExclusiveAccessHeld,
    StaleSession,
    DeviceDisconnected,
    UnsupportedTransport,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct ConflictReport {
    pub has_conflict: bool,
    pub kind: Option<ConflictKind>,
    pub message: String,
    pub auto_terminated_third_party: bool,
}

pub struct RgbConflictGuard {
    active_sessions: HashSet<String>,
}

impl Default for RgbConflictGuard {
    fn default() -> Self {
        Self::new()
    }
}

impl RgbConflictGuard {
    pub fn new() -> Self {
        Self {
            active_sessions: HashSet::new(),
        }
    }

    /// Detects competing controllers, duplicate sessions, disconnected devices, or
    /// unsupported transports. Never auto-terminates third-party applications.
    pub fn check_session(
        &mut self,
        device_id: &str,
        connected: bool,
        transport_supported: bool,
        competing_app_detected: Option<&str>,
    ) -> ConflictReport {
        if !connected {
            return ConflictReport {
                has_conflict: true,
                kind: Some(ConflictKind::DeviceDisconnected),
                message: format!("Device {device_id} is disconnected."),
                auto_terminated_third_party: false,
            };
        }
        if !transport_supported {
            return ConflictReport {
                has_conflict: true,
                kind: Some(ConflictKind::UnsupportedTransport),
                message: format!("Device {device_id} has no verified write transport."),
                auto_terminated_third_party: false,
            };
        }
        if let Some(app) = competing_app_detected.filter(|s| !s.trim().is_empty()) {
            return ConflictReport {
                has_conflict: true,
                kind: Some(ConflictKind::CompetingRgbController),
                message: format!(
                    "Competing RGB controller detected ({app}); NRGB will not auto-terminate third-party apps."
                ),
                auto_terminated_third_party: false,
            };
        }
        if !self.active_sessions.insert(device_id.to_owned()) {
            return ConflictReport {
                has_conflict: true,
                kind: Some(ConflictKind::DuplicateDeviceSession),
                message: format!("Duplicate active session prevented for {device_id}."),
                auto_terminated_third_party: false,
            };
        }
        ConflictReport {
            has_conflict: false,
            kind: None,
            message: format!("Session acquired cleanly for {device_id}."),
            auto_terminated_third_party: false,
        }
    }

    pub fn release_session(&mut self, device_id: &str) {
        self.active_sessions.remove(device_id);
    }
}
