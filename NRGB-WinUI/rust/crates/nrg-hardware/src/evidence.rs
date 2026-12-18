use nrg_core::json_escape;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum EvidenceType {
    OfficialDocumentation,
    WindowsPnpDiscovery,
    WindowsDeviceInterface,
    UsbDescriptorRead,
    PciDeviceRead,
    ControllerCapture,
    PhysicalHardwareTest,
}

impl EvidenceType {
    pub fn as_str(&self) -> &'static str {
        match self {
            Self::OfficialDocumentation => "OfficialDocumentation",
            Self::WindowsPnpDiscovery => "WindowsPnpDiscovery",
            Self::WindowsDeviceInterface => "WindowsDeviceInterface",
            Self::UsbDescriptorRead => "UsbDescriptorRead",
            Self::PciDeviceRead => "PciDeviceRead",
            Self::ControllerCapture => "ControllerCapture",
            Self::PhysicalHardwareTest => "PhysicalHardwareTest",
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum ConfidenceClassification {
    Unverified,
    DocumentedOnly,
    ObservedReadOnly,
    IndependentlyVerified,
}

impl ConfidenceClassification {
    pub fn as_str(&self) -> &'static str {
        match self {
            Self::Unverified => "UNVERIFIED",
            Self::DocumentedOnly => "DOCUMENTED ONLY",
            Self::ObservedReadOnly => "OBSERVED READ-ONLY",
            Self::IndependentlyVerified => "INDEPENDENTLY VERIFIED",
        }
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct CapabilityEvidence {
    pub evidence_type: EvidenceType,
    pub source: String,
    pub device_identity: String,
    pub verification_method: String,
    pub confidence: ConfidenceClassification,
    pub timestamp_utc: String,
    pub limitations: String,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct CapabilityTransitionAudit {
    pub device_id: String,
    pub from_state: String,
    pub to_state: String,
    pub reason: String,
    pub evidence_source: String,
    pub timestamp_utc: String,
    pub approved_by_owner: bool,
}

#[derive(Debug, Default)]
pub struct EvidenceLedger {
    pub records: Vec<CapabilityEvidence>,
    pub transitions: Vec<CapabilityTransitionAudit>,
}

impl EvidenceLedger {
    pub fn record_evidence(&mut self, ev: CapabilityEvidence) {
        self.records.push(ev);
    }

    /// Evaluates whether a capability state transition is permitted.
    /// Official documentation alone never promotes a device to VERIFIED.
    /// EXPERIMENTAL cannot automatically promote to VERIFIED without independent physical + protocol evidence.
    pub fn try_transition(
        &mut self,
        device_id: &str,
        from_state: &str,
        to_state: &str,
        evidence: &CapabilityEvidence,
        owner_approved: bool,
    ) -> Result<(), &'static str> {
        let target_upper = to_state.to_ascii_uppercase();
        if target_upper == "VERIFIED" {
            if matches!(
                evidence.evidence_type,
                EvidenceType::OfficialDocumentation
                    | EvidenceType::WindowsPnpDiscovery
                    | EvidenceType::WindowsDeviceInterface
            ) {
                return Err("Documentation or read-only PnP discovery alone cannot promote to VERIFIED.");
            }
            if evidence.confidence != ConfidenceClassification::IndependentlyVerified {
                return Err("VERIFIED requires IndependentlyVerified protocol and physical hardware evidence.");
            }
            if from_state.eq_ignore_ascii_case("EXPERIMENTAL") && !owner_approved {
                return Err("EXPERIMENTAL cannot automatically promote to VERIFIED without owner verification.");
            }
        }
        self.transitions.push(CapabilityTransitionAudit {
            device_id: device_id.to_owned(),
            from_state: from_state.to_owned(),
            to_state: to_state.to_owned(),
            reason: evidence.verification_method.clone(),
            evidence_source: evidence.source.clone(),
            timestamp_utc: evidence.timestamp_utc.clone(),
            approved_by_owner: owner_approved,
        });
        Ok(())
    }

    pub fn to_json(&self) -> String {
        let evs: Vec<String> = self
            .records
            .iter()
            .map(|e| {
                format!(
                    "{{\"evidenceType\":\"{}\",\"source\":\"{}\",\"deviceIdentity\":\"{}\",\"verificationMethod\":\"{}\",\"confidence\":\"{}\",\"timestampUtc\":\"{}\",\"limitations\":\"{}\"}}",
                    e.evidence_type.as_str(),
                    json_escape(&e.source),
                    json_escape(&e.device_identity),
                    json_escape(&e.verification_method),
                    e.confidence.as_str(),
                    json_escape(&e.timestamp_utc),
                    json_escape(&e.limitations),
                )
            })
            .collect();
        format!("{{\"evidenceCount\":{},\"transitionCount\":{},\"evidence\":[{}]}}", self.records.len(), self.transitions.len(), evs.join(","))
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn docs_alone_never_promote_to_verified() {
        let mut ledger = EvidenceLedger::default();
        let doc_ev = CapabilityEvidence {
            evidence_type: EvidenceType::OfficialDocumentation,
            source: "https://www.asus.com/motherboards-components/motherboards/tuf-gaming/tuf-gaming-b850m-e-wifi/techspec/".into(),
            device_identity: "ASUS TUF GAMING B850M-E WIFI".into(),
            verification_method: "Official spec sheet".into(),
            confidence: ConfidenceClassification::DocumentedOnly,
            timestamp_utc: "2026-12-15T00:00:00Z".into(),
            limitations: "No physical capture performed".into(),
        };
        let res = ledger.try_transition("asus-b850m-e", "PENDING CAPTURE", "VERIFIED", &doc_ev, true);
        assert!(res.is_err());
        assert_eq!(ledger.transitions.len(), 0);
    }

    #[test]
    fn experimental_cannot_auto_promote_without_owner_and_independent_evidence() {
        let mut ledger = EvidenceLedger::default();
        let phys_ev = CapabilityEvidence {
            evidence_type: EvidenceType::PhysicalHardwareTest,
            source: "Owner lab capture".into(),
            device_identity: "ASUS-TEST".into(),
            verification_method: "USB HID capture + visual check".into(),
            confidence: ConfidenceClassification::IndependentlyVerified,
            timestamp_utc: "2026-12-15T00:00:00Z".into(),
            limitations: "None".into(),
        };
        assert!(ledger.try_transition("dev-1", "EXPERIMENTAL", "VERIFIED", &phys_ev, false).is_err());
        assert!(ledger.try_transition("dev-1", "EXPERIMENTAL", "VERIFIED", &phys_ev, true).is_ok());
        assert_eq!(ledger.transitions.len(), 1);
    }
}
