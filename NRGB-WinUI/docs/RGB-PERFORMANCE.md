# NRGB Rust RGB Performance Status

- **Effect Calculation Throughput**: `NOT RUN` (`cargo` not installed on Linux host).
- **Scheduler & FFI Overhead**: `NOT RUN` (requires Windows x64 `nrg_ffi.dll` + `.NET 8`).
- **CPU/RAM & Long-Running Stability**: `NOT RUN`.
- **Design**: Bounded 64-op `RgbOperationQueue`, deterministic pre-allocated `Vec<RgbColor>` frames, zero busy loops, and immediate cancellation/disconnect termination.
