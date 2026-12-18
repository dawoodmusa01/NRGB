use crate::capabilities::RgbCapabilityState;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum RgbOperationCategory {
    Discover = 0,
    Inspect = 1,
    Preview = 2,
    ReadState = 3,
    SetColor = 4,
    SetBrightness = 5,
    SetEffect = 6,
    StartSynchronization = 7,
    StopSynchronization = 8,
}

impl RgbOperationCategory {
    pub fn as_str(&self) -> &'static str {
        match self {
            Self::Discover => "Discover",
            Self::Inspect => "Inspect",
            Self::Preview => "Preview",
            Self::ReadState => "ReadState",
            Self::SetColor => "SetColor",
            Self::SetBrightness => "SetBrightness",
            Self::SetEffect => "SetEffect",
            Self::StartSynchronization => "StartSynchronization",
            Self::StopSynchronization => "StopSynchronization",
        }
    }

    pub fn is_write_operation(&self) -> bool {
        matches!(
            self,
            Self::SetColor
                | Self::SetBrightness
                | Self::SetEffect
                | Self::StartSynchronization
                | Self::StopSynchronization
        )
    }

    pub fn from_code(code: i32) -> Option<Self> {
        match code {
            0 => Some(Self::Discover),
            1 => Some(Self::Inspect),
            2 => Some(Self::Preview),
            3 => Some(Self::ReadState),
            4 => Some(Self::SetColor),
            5 => Some(Self::SetBrightness),
            6 => Some(Self::SetEffect),
            7 => Some(Self::StartSynchronization),
            8 => Some(Self::StopSynchronization),
            _ => None,
        }
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct OperationAuthRequest {
    pub device_id: String,
    pub identity_verified: bool,
    pub capability_state: RgbCapabilityState,
    pub supported_operations: Vec<RgbOperationCategory>,
    pub protocol_verified: bool,
    pub operation: RgbOperationCategory,
    pub is_unsafe_target: bool,
    pub conflict_guard_clear: bool,
    pub session_exclusive_valid: bool,
    pub owner_approved: bool,
    pub cancelled: bool,
    pub timed_out: bool,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct OperationAuthDecision {
    pub authorized: bool,
    pub gate_failed: Option<&'static str>,
    pub reason: String,
}

pub struct SafeRgbOperationGateway;

impl SafeRgbOperationGateway {
    /// Evaluates all 8 authorization gates in strict order.
    pub fn authorize(req: &OperationAuthRequest) -> OperationAuthDecision {
        // 8. Cancellation and timeout checks (fast-fail)
        if req.cancelled {
            return OperationAuthDecision {
                authorized: false,
                gate_failed: Some("CancellationCheck"),
                reason: "Operation cancelled.".into(),
            };
        }
        if req.timed_out {
            return OperationAuthDecision {
                authorized: false,
                gate_failed: Some("TimeoutCheck"),
                reason: "Operation timed out.".into(),
            };
        }

        // Preview-only calculation does not touch hardware.
        if req.operation == RgbOperationCategory::Preview && !req.is_unsafe_target {
            return OperationAuthDecision {
                authorized: true,
                gate_failed: None,
                reason: "Preview authorized (zero hardware writes).".into(),
            };
        }

        // 1. Device identity verification
        if !req.identity_verified || req.device_id.trim().is_empty() {
            return OperationAuthDecision {
                authorized: false,
                gate_failed: Some("DeviceIdentityVerification"),
                reason: "Device identity not verified.".into(),
            };
        }

        // 4. Operation-specific safety checks (never allow firmware, SPD, fan/pump, or guessed writes)
        if req.is_unsafe_target {
            return OperationAuthDecision {
                authorized: false,
                gate_failed: Some("OperationSafetyCheck"),
                reason: "Blocked unsafe target (firmware/SPD/fan/pump/unverified bus).".into(),
            };
        }

        // 2. Capability verification
        if req.operation.is_write_operation() {
            match req.capability_state {
                RgbCapabilityState::DetectedOnly
                | RgbCapabilityState::PendingCapture
                | RgbCapabilityState::NotVerified
                | RgbCapabilityState::Unsupported
                | RgbCapabilityState::Experimental
                | RgbCapabilityState::Compatible
                | RgbCapabilityState::Blocked => {
                    return OperationAuthDecision {
                        authorized: false,
                        gate_failed: Some("CapabilityVerification"),
                        reason: "Zero-write enforced for unverified/detected-only/blocked device.".into(),
                    };
                }
                RgbCapabilityState::Verified => {
                    if !req.supported_operations.contains(&req.operation) {
                        return OperationAuthDecision {
                            authorized: false,
                            gate_failed: Some("CapabilityVerification"),
                            reason: format!(
                                "Operation {} is not in the device's verified supported_operations list.",
                                req.operation.as_str()
                            ),
                        };
                    }
                }
            }

            // 3. Protocol verification
            if !req.protocol_verified {
                return OperationAuthDecision {
                    authorized: false,
                    gate_failed: Some("ProtocolVerification"),
                    reason: "Protocol not independently verified; write denied.".into(),
                };
            }

            // 5. Conflict guard
            if !req.conflict_guard_clear {
                return OperationAuthDecision {
                    authorized: false,
                    gate_failed: Some("ConflictGuard"),
                    reason: "Conflict guard blocked write due to competing controller/app.".into(),
                };
            }

            // 6. Exclusive session validation
            if !req.session_exclusive_valid {
                return OperationAuthDecision {
                    authorized: false,
                    gate_failed: Some("ExclusiveSessionValidation"),
                    reason: "Exclusive device session required before RGB write.".into(),
                };
            }

            // 7. Owner authorization for V2.2 hardware writes
            if !req.owner_approved {
                return OperationAuthDecision {
                    authorized: false,
                    gate_failed: Some("OwnerAuthorization"),
                    reason: "Owner authorization required for hardware write.".into(),
                };
            }
        }

        OperationAuthDecision {
            authorized: true,
            gate_failed: None,
            reason: format!("Authorized {} for {}.", req.operation.as_str(), req.device_id),
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn base_write_req() -> OperationAuthRequest {
        OperationAuthRequest {
            device_id: "asus-b850m-e".into(),
            identity_verified: true,
            capability_state: RgbCapabilityState::PendingCapture,
            supported_operations: vec![RgbOperationCategory::Discover, RgbOperationCategory::Preview],
            protocol_verified: false,
            operation: RgbOperationCategory::SetColor,
            is_unsafe_target: false,
            conflict_guard_clear: true,
            session_exclusive_valid: true,
            owner_approved: true,
            cancelled: false,
            timed_out: false,
        }
    }

    #[test]
    fn pending_capture_blocks_write_even_with_owner_approval() {
        let dec = SafeRgbOperationGateway::authorize(&base_write_req());
        assert!(!dec.authorized);
        assert_eq!(dec.gate_failed, Some("CapabilityVerification"));
    }

    #[test]
    fn verified_does_not_grant_blanket_permission_for_unlisted_operation() {
        let mut req = base_write_req();
        req.capability_state = RgbCapabilityState::Verified;
        req.protocol_verified = true;
        req.supported_operations = vec![RgbOperationCategory::SetColor];
        req.operation = RgbOperationCategory::SetEffect;
        let dec = SafeRgbOperationGateway::authorize(&req);
        assert!(!dec.authorized);
        assert_eq!(dec.gate_failed, Some("CapabilityVerification"));
    }

    #[test]
    fn unsafe_target_always_blocked() {
        let mut req = base_write_req();
        req.capability_state = RgbCapabilityState::Verified;
        req.protocol_verified = true;
        req.supported_operations = vec![RgbOperationCategory::SetColor];
        req.is_unsafe_target = true;
        let dec = SafeRgbOperationGateway::authorize(&req);
        assert!(!dec.authorized);
        assert_eq!(dec.gate_failed, Some("OperationSafetyCheck"));
    }

    #[test]
    fn conflict_and_session_and_cancel_enforced() {
        let mut req = base_write_req();
        req.capability_state = RgbCapabilityState::Verified;
        req.protocol_verified = true;
        req.supported_operations = vec![RgbOperationCategory::SetColor];

        req.conflict_guard_clear = false;
        assert_eq!(SafeRgbOperationGateway::authorize(&req).gate_failed, Some("ConflictGuard"));

        req.conflict_guard_clear = true;
        req.session_exclusive_valid = false;
        assert_eq!(SafeRgbOperationGateway::authorize(&req).gate_failed, Some("ExclusiveSessionValidation"));

        req.session_exclusive_valid = true;
        req.cancelled = true;
        assert_eq!(SafeRgbOperationGateway::authorize(&req).gate_failed, Some("CancellationCheck"));
    }
    #[test]
    fn experimental_and_compatible_are_zero_write_even_if_approved() {
        for state in [RgbCapabilityState::Experimental, RgbCapabilityState::Compatible] {
            let mut req = base_write_req();
            req.capability_state = state;
            req.protocol_verified = true;
            req.owner_approved = true;
            req.supported_operations = vec![RgbOperationCategory::SetColor];
            assert!(!SafeRgbOperationGateway::authorize(&req).authorized);
        }
    }
}
