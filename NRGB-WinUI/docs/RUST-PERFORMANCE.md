# NRGB Rust Performance & Benchmark Status

## Current Benchmark Status
- **Rust Module Initialization**: `NOT RUN` (`rustc` / `cargo` not installed in Linux sandbox).
- **C# <-> Rust FFI Call Overhead**: `NOT RUN` (requires Windows x64 `nrg_ffi.dll` + .NET 8 runtime).
- **Hardware Matching Throughput**: `NOT RUN`.
- **Memory Allocation, CPU Usage & Cancellation Latency**: `NOT RUN`.

## Architectural Performance Design
- Zero third-party Rust crates (pure `std`) minimizes compile time, binary size, and static initialization cost.
- Coarse-grained FFI calls (`nrg_match_driver` evaluates a full device/package pair in one call) avoid chatty P/Invoke marshaling overhead.
- `CancelToken` uses lock-free `AtomicBool` (`SeqCst`) for sub-microsecond cancellation checks without polling.

## V1.8 Benchmark Status
- Rust hardware enumeration, driver inventory, matching throughput, FFI latency, CPU/RAM, and cancellation latency remain `NOT RUN` on Linux (`rustc`/`cargo` and Windows 10/11 x64 unavailable).

## V2.0 Benchmark Status
- All 14 benchmark targets remain `NOT RUN` (`rustc`/`cargo` and Windows 10/11 x64 unavailable on Linux host).

## V2.1 Benchmark Qualification Status
- All Rust, FFI, and WinUI runtime benchmarks remain `NOT RUN` / `NOT VERIFIED` on Linux (`rustc`/`cargo` and Windows 10/11 x64 unavailable); run `tools/windows-v2.1-qualify.ps1` on Windows 10/11 x64.
