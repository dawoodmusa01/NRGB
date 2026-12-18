# NRGB Rust Migration Roadmap

## Controlled Migration Protocol
Every module follows 7 gates before any C# fallback is retired:
1. Audit existing C# implementation.
2. Implement Rust equivalent in `rust/crates/`.
3. Test Rust crate independently (`cargo test --workspace`).
4. Verify C# <-> Rust parity on shared fixtures.
5. Test FFI boundary (`nrg-ffi` + `RustCoreBridge.cs`).
6. Preserve C# fallback (`MatchWithFallback`).
7. Record migration status before release approval.

## Module Status

| Module | Rust Crate | C# Fallback Preserved | Status |
|---|---|---|---|
| Driver Matching | `nrg-driver-matching` | `DriverMatchingEngine` | Implemented in Rust; FFI bridge ready; `cargo test` `BLOCKED` on Linux |
| Core Error & Cancel | `nrg-core` | `SafePath` / `CancellationToken` | Implemented in Rust; `cargo test` `BLOCKED` on Linux |
| Hardware Inventory Models | `nrg-hardware` | `DriverInventoryService` | Models & dedup implemented; Windows CIM stays in C# |
| Driver Intelligence | `nrg-driver-intelligence` | `DriverCatalogService` | Catalog guards implemented; C# retained |
| RGB Engine | `nrg-rgb-engine` | `EffectRegistry` / `SafetyGate` | Safety/effect foundation implemented; C# retained |
| Security & Transport | `nrg-security`, `nrg-transport` | `DriverSourceRegistry`, `OfficialDriverTransport` | Policy validation implemented; C# retained |
| WinUI 3 Shell & Pages | — | `Pages/*`, `MainWindow`, `TrayService` | Permanent C# / WinUI 3 layer |

## V1.8 Migration Status
- Hardware Discovery (`nrg-hardware`): `RUST IMPLEMENTED`, `FFI INTEGRATED`, `C# FALLBACK` preserved, `WINDOWS VERIFIED`: `NOT VERIFIED`.
- Driver Inventory & Official Sources (`nrg-driver-intelligence`): `RUST IMPLEMENTED`, `FFI INTEGRATED`, `C# FALLBACK` preserved.
- Download Queue, Backup/Restore & Offline Assistant (`nrg-transport`, `nrg-security`): `RUST IMPLEMENTED`, `FFI INTEGRATED`, `C# FALLBACK` preserved.
- Rust Unit/Integration Tests (`cargo test`): `BLOCKED` on Linux (`rustc`/`cargo` unavailable).

## V2.0 Consolidation Gate
- C# fallback retirement remains `PENDING` until `cargo test --workspace`, `dotnet build`, FFI parity, and Windows 10/11 x64 runtime verification pass.
