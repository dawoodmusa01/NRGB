# NRGB V1.5 — Windows Build & Real-World Verification Checklist

GPL-3.0 · © Dawood Musa  
Updated: 15 December 2026

## 1. Current Environment Status (Linux x86_64)
- **Linux Automated Source & Contract Tests (`tests/run_tests.py`, `unittest`)**: `PASS`
- **Static XAML / Resource / Handler / Safety Validation (`tools/validate.py`)**: `PASS`
- **Windows .NET 8 / Windows App SDK Build**: `BLOCKED` / `NOT RUN` (no Windows SDK / MSBuild on Linux)
- **Windows Runtime, UI, DPI & Performance**: `NOT RUN` / `NOT VERIFIED`
- **Physical Hardware Verification**: `NOT VERIFIED` in this session (prior Electron-era `0B05:19AF` verification only)

## 2. Required Windows Verification Steps
Run on a supported Windows 10/11 x64 machine with .NET 8 SDK and Windows App SDK 1.6:
1. Build Debug and Release (`dotnet build NRGB.WinUI.csproj -c Release -p:Platform=x64`).
2. Launch `NRGB.WinUI.exe` and verify startup, single-instance activation, window restoration, and tray fallback.
3. Open **Driver Center** and run **Scan devices**; verify real `Win32_PnPSignedDriver`, `Win32_BaseBoard`, and `Win32_OperatingSystem` metadata accuracy and signature status.
4. Test **Search**, **Category/Brand/Status filters**, **Cancel scan**, **Duplicate concurrent scan prevention**, and **Export report** (confirming privacy redaction).
5. Verify DPI scaling (100% / 125% / 150%), keyboard navigation, idle CPU/RAM, and clean install / uninstall / reinstall via `tests/windows-clean-install-check.ps1`.

## 3. V1.5.1 Verification Status Summary
- `dotnet build NRGB.WinUI.csproj -c Release -p:Platform=x64`: `BLOCKED` / `NOT RUN` (Linux host, no Windows App SDK / MSBuild).
- Live Windows PnP/CIM, Authenticode runtime, DPI/performance, physical hardware, and `tests/windows-clean-install-check.ps1`: `NOT RUN` / `NOT VERIFIED`.
- Package designation: `NRGB-DRIVER-CENTER-V1.5.1-WINDOWS-PENDING.zip` (never `WINDOWS-VERIFIED` until Windows build & runtime checks pass).

## 4. V1.6 Verification Status
- Linux automated tests and static validation: `PASS`. Windows build, live PnP/CIM, Windows Update COM, download runtime, and physical hardware: `BLOCKED` / `NOT RUN` / `NOT VERIFIED`.

## V1.7 Windows Validation & Release Qualification

- **Static Source, XAML & Security Audits**: `PASS` (all C# compile-time string/syntax defects in `DriverCenterPage.xaml.cs` fixed; XAML parses cleanly).
- **Windows 10/11 x64 Release Build (`dotnet build NRGB.WinUI.csproj -c Release -p:Platform=x64`)**: `BLOCKED` on Linux host (`dotnet` SDK and Windows App SDK unavailable).
- **Live Win32_PnPSignedDriver / BaseBoard / BIOS Enumeration**: `NOT VERIFIED` (requires supported Windows 10/11 x64 host).
- **WinUI 3 Runtime UI & Performance**: `NOT RUN` (requires Windows 10/11 x64 desktop session).
- **Physical RGB Hardware**: `NOT VERIFIED`.
- **Verification Script**: Run `powershell -ExecutionPolicy Bypass -File tools\windows-v1.7-verify.ps1 -LaunchApp` on Windows 10/11 x64 to generate `WINDOWS-VERIFICATION-REPORT.txt`.

## V1.9 Rust RGB Engine Validation
- **Rust RGB Engine & 19 Effects**: `IMPLEMENTED` / `FFI INTEGRATED` / `C# FALLBACK` preserved.
- **Rust Compilation (`cargo fmt`, `cargo clippy`, `cargo test`)**: `BLOCKED` on Linux (`cargo` not installed).
- **Physical RGB Hardware**: `NOT VERIFIED`.

## V2.0 Release Qualification
- Windows 10/11 x64 compilation (`cargo test` + `dotnet build`) is `BLOCKED` on Linux; runtime UI, PnP, and physical RGB hardware remain `NOT RUN` / `NOT VERIFIED`.

## V2.1 Windows Native Integration & Release Qualification
- **Qualification Script**: `tools/windows-v2.1-qualify.ps1` (read-only: Rust MSVC toolchain, `cargo fmt`, `cargo clippy`, `cargo test`, `nrg_ffi.dll` build, `dotnet build NRGB.WinUI.csproj -c Release -p:Platform=x64`, `nrg_ffi.dll` co-location check, CIM PnP/BaseBoard/BIOS read-only check, Python suites, optional `-LaunchApp` smoke check).
- **Linux Automated Source, Contract & Security Audits**: `PASS` (`unittest`, `tests/run_tests.py`, `tools/validate.py`).
- **Rust MSVC Toolchain (`cargo fmt`, `cargo clippy`, `cargo test`, `nrg_ffi.dll`)**: `BLOCKED` on Linux host (`rustc`/`cargo` not installed).
- **Windows 10/11 x64 Release Build (`dotnet build NRGB.WinUI.csproj -c Release -p:Platform=x64`)**: `BLOCKED` on Linux host (`dotnet` SDK / Windows App SDK unavailable).
- **C# <-> Rust FFI Runtime Parity, Live PnP/CIM, UI/DPI & Physical RGB Hardware (`ASUS TUF GAMING B850M-E WIFI`)**: `NOT RUN` / `NOT VERIFIED` (`PENDING` Windows 10/11 x64 execution).
- **Security & Fallback Posture**: `AUTOMATED_DRIVER_INSTALL_ALLOWED = false` preserved; C# fallbacks `RETAIN` / `PENDING` Windows parity.
