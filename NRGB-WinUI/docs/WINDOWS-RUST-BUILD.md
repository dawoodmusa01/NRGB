# NRGB Windows x64 Rust + WinUI 3 Build Guide

## Prerequisites (Windows 10/11 x64)
- Rust stable MSVC toolchain (`x86_64-pc-windows-msvc`) with `clippy` and `rustfmt`.
- Visual Studio Build Tools / Windows 10/11 SDK (`10.0.19041.0` or newer).
- .NET 8 SDK (`8.0.x`) and Windows App SDK `1.6`.

## Build & Verification Commands
```powershell
cd rust
cargo fmt --all -- --check
cargo clippy --workspace --all-targets -- -D warnings
cargo test --workspace
cargo build --release --target x86_64-pc-windows-msvc -p nrg-ffi
Copy-Item target\x86_64-pc-windows-msvc\release\nrg_ffi.dll ..\bin\x64\Release\net8.0-windows10.0.19041.0\win-x64\ -Force
cd ..
dotnet build NRGB.WinUI.csproj -c Release -p:Platform=x64
```

## Current Linux Host Status
- `cargo fmt`, `cargo clippy`, `cargo test`, `nrg_ffi.dll` compilation, and `dotnet build` are `BLOCKED / NOT RUN` on Linux (`rustc`, `cargo`, and `dotnet` are not installed).

## V1.8 Validation Status
- `RUST IMPLEMENTED`: All 8 crates updated for V1.8.
- `FFI INTEGRATED`: `Services/RustCoreBridge.cs` updated with V1.8 bindings and C# fallbacks.
- `WINDOWS VERIFIED`: `NOT VERIFIED` / `BLOCKED` on Linux.
