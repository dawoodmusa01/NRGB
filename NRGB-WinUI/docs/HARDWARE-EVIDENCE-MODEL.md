# Hardware Evidence Model (V2.2)

Implemented in `rust/crates/nrg-hardware/src/evidence.rs` (`EvidenceLedger`, `CapabilityEvidence`, `CapabilityTransitionAudit`).

## Evidence & Confidence Classification
- **Evidence Types**: `OfficialDocumentation`, `WindowsPnpDiscovery`, `WindowsDeviceInterface`, `UsbDescriptorRead`, `PciDeviceRead`, `ControllerCapture`, `PhysicalHardwareTest`.
- **Confidence Levels**: `UNVERIFIED`, `DOCUMENTED ONLY`, `OBSERVED READ-ONLY`, `INDEPENDENTLY VERIFIED`.

## Non-Promotion Guarantees
1. `OfficialDocumentation` or read-only PnP discovery alone can **never** promote a capability to `VERIFIED` or claim physical hardware verification.
2. `EXPERIMENTAL` cannot automatically promote to `VERIFIED` without `IndependentlyVerified` evidence and explicit owner verification.
3. Every state transition is recorded in `CapabilityTransitionAudit` with source, method, timestamp, and owner approval flag.
