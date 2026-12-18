# NRGB V2.2 — Hardware Capability Registry

## Overview
`rust/crates/nrg-hardware/src/capability_registry.rs` defines `HardwareCapabilityProfile` as the authoritative Rust capability record for every discovered device.

## Captured Fields per Device
- `manufacturer`, `model`, `hardware_id`, `compatible_ids`, `device_instance_id`, `device_class`
- `controller_identity` (`Option<String>` — `None` until independently captured)
- `connection_type` (`PCIe`, `USB-HID`, `USB-Bulk`, `SMBus/I2C`, `ACPI/WMI`, `Motherboard-Header`, `Unknown`)
- `documented_capabilities`, `evidence_source`, `evidence_timestamp`
- `verification_status` (`PENDING CAPTURE`, `DETECTED ONLY`, `NOT VERIFIED`, `UNSUPPORTED`, `EXPERIMENTAL`, `COMPATIBLE`, `VERIFIED`, `BLOCKED`)
- `supported_operations`, `unsupported_operations`, `known_limitations`

## Mandatory Separation Rules
- Device detection is strictly separated from RGB capability verification.
- RAM detection (`ram_detection_implies_rgb_control`) never implies RAM RGB write support.
- Unknown models remain `NOT VERIFIED` / `UNKNOWN`.
