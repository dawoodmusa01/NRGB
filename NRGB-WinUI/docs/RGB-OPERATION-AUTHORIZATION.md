# RGB Operation Authorization Gateway (V2.2)

Implemented in `rust/crates/nrg-rgb-engine/src/gateway.rs` (`SafeRgbOperationGateway::authorize`).

## Supported Operation Categories
- Read/Preview: `Discover`, `Inspect`, `Preview`, `ReadState`
- Write/Sync (gated): `SetColor`, `SetBrightness`, `SetEffect`, `StartSynchronization`, `StopSynchronization`

## Mandatory 8-Gate Pipeline
1. Device identity verification (`identity_verified`)
2. Capability verification (`DETECTED ONLY`, `PENDING CAPTURE`, `NOT VERIFIED`, `UNSUPPORTED`, `BLOCKED` = zero-write; `VERIFIED` authorizes only listed `supported_operations`, never blanket permission)
3. Protocol verification (`protocol_verified`)
4. Operation-specific safety checks (blocks firmware flashing, RAM SPD writes, fan/pump changes, unverified SMBus/HID targets)
5. Conflict guard (`conflict_guard_clear`)
6. Exclusive session validation (`session_exclusive_valid`)
7. Owner authorization (`owner_approved`)
8. Cancellation and timeout checks (`cancelled`, `timed_out`)
