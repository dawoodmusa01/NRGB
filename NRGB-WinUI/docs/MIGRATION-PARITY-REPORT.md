# NRGB C# <-> Rust Migration Parity Report

## First Migration Target: Driver Matching (`DriverMatchingEngine` -> `nrg-driver-matching`)

| Rule / Behavior | C# `DriverMatchingEngine` | Rust `nrg-driver-matching` | Parity Status |
|---|---|---|---|
| Architecture mismatch -> `Unsupported` | Yes | Yes | `PASS` (static source audit) |
| Unsigned/tampered -> `Blocked` | Yes | Yes | `PASS` (static source audit) |
| `ExactModelAndRevision` (0.98) | Yes | Yes | `PASS` (static source audit) |
| `ExactHardwareId` (0.95) | Yes | Yes | `PASS` (static source audit) |
| `ValidCompatibleId` (0.80) | Yes | Yes | `PASS` (static source audit) |
| `InfMetadataMatch` (0.75) | — | Yes | Extended in Rust |
| `has_ambiguous_top_match` | — | Yes | Extended in Rust |
| Broad manufacturer match refused | Yes | Yes | `PASS` (static source audit) |
| Runtime `nrg_ffi.dll` parity execution | Fallback active | `BLOCKED` on Linux | `NOT RUN` (requires Windows x64) |

## V1.8 Backend Migration Summary
- Hardware Discovery, Driver Inventory, Official Sources, Download Validation, Backup/Restore Planning, and Offline Verification are `RUST IMPLEMENTED` and `FFI INTEGRATED` with `C# FALLBACK` preserved.

## V2.0 Consolidation Matrix
- See `docs/RUST-BACKEND-CONSOLIDATION.md` for the complete per-service migration and C# retirement matrix.
