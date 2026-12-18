#Requires -Version 5.1
<#
.SYNOPSIS
    NRGB V2.1 Windows 10/11 x64 Native Integration & Release Qualification Script.
.DESCRIPTION
    Read-only qualification script for NRGB V2.1:
    1. Checks Windows 10/11 x64 OS, .NET 8 SDK, Rust MSVC toolchain, and Cargo.
    2. Runs Rust fmt, clippy, workspace tests, and release build for nrg_ffi.dll.
    3. Restores and builds NRGB.WinUI.csproj in Release x64 and verifies nrg_ffi.dll
       is copied beside NRGB.exe.
    4. Runs read-only Win32_BaseBoard, Win32_BIOS, and Win32_PnPSignedDriver checks.
    5. Runs Python automated verification suites if Python is installed.
    6. Optionally smoke-launches NRGB.exe (-LaunchApp).
    Never installs drivers, never modifies the Driver Store, and never writes to hardware.
#>

param(
    [string]$ProjectDir = (Split-Path -Parent $PSScriptRoot),
    [switch]$LaunchApp,
    [string]$ReportPath = (Join-Path (Split-Path -Parent $PSScriptRoot) "WINDOWS-QUALIFICATION-REPORT-V2.1.txt")
)

$ErrorActionPreference = "Continue"
$report = New-Object System.Collections.Generic.List[string]
function Log([string]$line) {
    Write-Host $line
    $report.Add($line)
}

Log "=== NRGB V2.1 WINDOWS NATIVE INTEGRATION & QUALIFICATION REPORT ==="
Log "Timestamp (UTC): $((Get-Date).ToUniversalTime().ToString('u'))"
Log "Project Directory: $ProjectDir"
Log "Safety Lock: AUTOMATED_DRIVER_INSTALL_ALLOWED = false (read-only qualification)"
Log ""

# 1. Windows Environment
$os = Get-CimInstance Win32_OperatingSystem
$arch = $env:PROCESSOR_ARCHITECTURE
Log "[1] Windows Environment"
Log "    OS: $($os.Caption) | Version: $($os.Version) | Build: $($os.BuildNumber) | Arch: $arch"
if ($arch -ne "AMD64" -and -not [Environment]::Is64BitOperatingSystem) {
    Log "    STATUS: FAIL - Supported x64 Windows 10/11 required."
} else {
    Log "    STATUS: PASS"
}

# 2. Rust MSVC Toolchain & Cargo Check
Log ""
Log "[2] Rust MSVC Toolchain & Cargo Check"
$rustcCmd = Get-Command rustc -ErrorAction SilentlyContinue
$cargoCmd = Get-Command cargo -ErrorAction SilentlyContinue
if (-not $rustcCmd -or -not $cargoCmd) {
    Log "    STATUS: BLOCKED - rustc/cargo not found in PATH."
} else {
    $rustcVer = (& rustc --version 2>&1)
    $cargoVer = (& cargo --version 2>&1)
    Log "    rustc: $rustcVer"
    Log "    cargo: $cargoVer"
    Log "    STATUS: PASS"
}

# 3. Rust Workspace Qualification (fmt, clippy, test, nrg_ffi.dll)
Log ""
Log "[3] Rust Workspace Qualification"
$rustDir = Join-Path $ProjectDir "rust"
$nrgFfiDll = $null
if ($cargoCmd -and (Test-Path $rustDir)) {
    Push-Location $rustDir

    & cargo fmt --all -- --check 2>&1 | Out-Null
    $fmtExit = $LASTEXITCODE
    Log "    cargo fmt --all -- --check: $(if ($fmtExit -eq 0) { 'PASS' } else { "FAIL (exit $fmtExit)" })"

    & cargo clippy --workspace --all-targets -- -D warnings 2>&1 | Out-Null
    $clippyExit = $LASTEXITCODE
    Log "    cargo clippy --workspace --all-targets -- -D warnings: $(if ($clippyExit -eq 0) { 'PASS' } else { "FAIL (exit $clippyExit)" })"

    $testOut = & cargo test --workspace 2>&1
    $testExit = $LASTEXITCODE
    Log "    cargo test --workspace: $(if ($testExit -eq 0) { 'PASS' } else { "FAIL (exit $testExit)" })"
    $testSummary = $testOut | Where-Object { $_ -match "test result:" } | Select-Object -Last 10
    foreach ($line in $testSummary) { Log "      $line" }

    & cargo build --release --target x86_64-pc-windows-msvc -p nrg-ffi 2>&1 | Out-Null
    $ffiExit = $LASTEXITCODE
    $candidateDll = Join-Path $rustDir "target\x86_64-pc-windows-msvc\release\nrg_ffi.dll"
    if ($ffiExit -eq 0 -and (Test-Path $candidateDll)) {
        $nrgFfiDll = $candidateDll
        Log "    cargo build --release --target x86_64-pc-windows-msvc -p nrg-ffi: PASS ($nrgFfiDll)"
    } else {
        Log "    cargo build --release --target x86_64-pc-windows-msvc -p nrg-ffi: FAIL (exit $ffiExit)"
    }
    Pop-Location
} else {
    Log "    STATUS: BLOCKED (cargo or rust/ workspace missing)"
}

# 4. .NET 8 SDK & WinUI 3 Release x64 Build
Log ""
Log "[4] .NET 8 SDK & Release x64 Build"
$dotnetCmd = Get-Command dotnet -ErrorAction SilentlyContinue
$buildExe = $null
Push-Location $ProjectDir
if (-not $dotnetCmd) {
    Log "    STATUS: BLOCKED - dotnet CLI not found in PATH."
} else {
    $sdks = & dotnet --list-sdks 2>&1
    Log "    Installed SDKs: $($sdks -join '; ')"
    & dotnet restore NRGB.WinUI.csproj -r win-x64 2>&1 | Out-Null
    Log "    Restore exit code: $LASTEXITCODE"
    $buildOut = & dotnet build NRGB.WinUI.csproj -c Release -p:Platform=x64 --no-restore 2>&1
    $buildExit = $LASTEXITCODE
    Log "    Build exit code: $buildExit"
    $errors = $buildOut | Where-Object { $_ -match ": error " }
    $warnings = $buildOut | Where-Object { $_ -match ": warning " }
    Log "    Errors: $($errors.Count) | Warnings: $($warnings.Count)"
    foreach ($e in $errors) { Log "      ERROR: $e" }
    foreach ($w in ($warnings | Select-Object -First 25)) { Log "      WARN:  $w" }
    if ($buildExit -eq 0) {
        Log "    STATUS: PASS"
        $candidateExe = Join-Path $ProjectDir "bin\x64\Release\net8.0-windows10.0.19041.0\win-x64\NRGB.exe"
        $dllBeside = Join-Path (Split-Path -Parent $candidateExe) "nrg_ffi.dll"
        Log "    NRGB.exe present: $(Test-Path $candidateExe)"
        Log "    nrg_ffi.dll beside NRGB.exe: $(Test-Path $dllBeside)"
        if (Test-Path $candidateExe) { $buildExe = $candidateExe }
    } else {
        Log "    STATUS: FAIL"
    }
}

# 5. Read-Only PnP, BaseBoard & BIOS Cross-Check
Log ""
Log "[5] Read-Only Windows PnP, BaseBoard & BIOS Check"
try {
    $board = Get-CimInstance Win32_BaseBoard | Select-Object -First 1 Manufacturer, Product, Version
    $bios = Get-CimInstance Win32_BIOS | Select-Object -First 1 SMBIOSBIOSVersion, ReleaseDate
    $pnpCount = (Get-CimInstance Win32_PnPSignedDriver | Measure-Object).Count
    Log "    BaseBoard: $($board.Manufacturer) | $($board.Product) | Rev: $($board.Version)"
    Log "    BIOS: $($bios.SMBIOSBIOSVersion) ($($bios.ReleaseDate))"
    Log "    Win32_PnPSignedDriver count: $pnpCount"
    Log "    STATUS: PASS (read-only CIM enumeration)"
} catch {
    Log "    STATUS: FAIL - $($_.Exception.Message)"
}

# 6. Automated Python Verification Suites
Log ""
Log "[6] Automated Python Verification Suites"
$pyCmd = Get-Command python -ErrorAction SilentlyContinue
if ($pyCmd) {
    $env:PYTHONDONTWRITEBYTECODE = "1"
    & python -W error -m unittest discover -s tests -p "test_*.py" -v 2>&1 | Out-Null
    Log "    unittest exit code: $LASTEXITCODE"
    & python tests\run_tests.py 2>&1 | Select-Object -Last 3 | ForEach-Object { Log "    run_tests: $_" }
    & python tools\validate.py 2>&1 | Select-Object -Last 3 | ForEach-Object { Log "    validate: $_" }
} else {
    Log "    STATUS: NOT RUN (python not found)"
}

# 7. Optional Application Runtime Smoke Check
Log ""
Log "[7] Application Runtime Smoke Check"
if ($LaunchApp -and $buildExe) {
    $proc = Start-Process -FilePath $buildExe -PassThru
    Start-Sleep -Seconds 4
    if (-not $proc.HasExited) {
        Log "    STATUS: PASS (NRGB.exe running, PID $($proc.Id))"
        Stop-Process -Id $proc.Id -Force
    } else {
        Log "    STATUS: FAIL (NRGB.exe exited prematurely with code $($proc.ExitCode))"
    }
} else {
    Log "    STATUS: NOT RUN (pass -LaunchApp after successful Release build)"
}

Pop-Location
$report | Out-File -FilePath $ReportPath -Encoding UTF8
Write-Host ""
Write-Host "Report written to: $ReportPath"
