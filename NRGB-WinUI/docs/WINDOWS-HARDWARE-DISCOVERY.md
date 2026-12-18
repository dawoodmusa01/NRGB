# Safe Windows Hardware Discovery (V2.2)

Implemented in `rust/crates/nrg-hardware/src/lib.rs`.

## Discovery Bounds & Safety
- **Bounded Enumeration**: `MAX_DISCOVERY_DEVICES = 512`
- **Discovery Timeout**: `DEFAULT_DISCOVERY_TIMEOUT_MS = 5000`
- **Cancellation & Deduplication**: `CancelToken` checked before/during enumeration; `deduplicate_devices` normalizes by `device_instance_id` / `device_id`.
- **Read-Only Scope**: PnP devices, device interfaces, hardware IDs, compatible IDs, USB descriptors, and PCI info are read-only. No arbitrary USB reports, no guessed HID commands, no unverified SMBus access, and no continuous background polling.
- **Linux Host Behavior**: Returns `UnsupportedOnHost` without fabricating hardware records.
