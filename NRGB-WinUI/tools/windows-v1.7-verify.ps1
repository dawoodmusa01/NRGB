#Requires -Version 5.1
<#
.SYNOPSIS
    NRGB V1.7 Windows 10/11 x64 Validation & Release Qualification Script.
.DESCRIPTION
    Read-only verification script: checks OS/architecture, .NET 8 SDK, builds
    NRGB.WinUI.csproj in Release x64, captures compiler/XAML diagnostics, runs
    automated verification suites if Python is installed, and optionally smoke-launches
    NRGB.exe. Never installs drivers or modifies system configuration.
#>

param(
    [string]$ProjectDir = (Split-Path -Parent $PSScriptRoot),
    [switch]$LaunchApp,
    [string]$ReportPath = (Join-Path (Split-Path -Parent $PSScriptRoot) "WINDOWS-VERIFICATION-REPORT.txt")
)

$ErrorActionPreference = "Continue"
$report = New-Object System.Collections.Generic.List[string]
function Log([string]$line) {
    Write-Host $line
    $report.Add($line)
}

Log "=== NRGB V1.7 WINDOWS VALIDATION REPORT ==="
Log "Timestamp (UTC): $((Get-Date).ToUniversalTime().ToString('u'))"
Log "Project Directory: $ProjectDir"
Log ""

# 1. OS & Architecture
$os = Get-CimInstance Win32_OperatingSystem
$arch = $env:PROCESSOR_ARCHITECTURE
Log "[1] Windows Environment"
Log "    OS: $($os.Caption) | Version: $($os.Version) | Build: $($os.BuildNumber) | Arch: $arch"
if ($arch -ne "AMD64" -and -not [Environment]::Is64BitOperatingSystem) {
    Log "    STATUS: FAIL - Supported x64 Windows 10/11 required."
} else {
    Log "    STATUS: PASS"
}

# 2. .NET SDK Check
Log ""
Log "[2] .NET 8 SDK Check"
$dotnetCmd = Get-Command dotnet -ErrorAction SilentlyContinue
if (-not $dotnetCmd) {
    Log "    STATUS: BLOCKED - dotnet CLI not found in PATH."
} else {
    $sdks = & dotnet --list-sdks 2>&1
    Log "    Installed SDKs: $($sdks -join '; ')"
    if ($sdks -match "8\.0\.") {
        Log "    STATUS: PASS (.NET 8 SDK present)"
    } else {
        Log "    STATUS: FAIL (.NET 8 SDK 8.0.x required)"
    }
}

# 3. Restore & Release x64 Build
Log ""
Log "[3] Release x64 Build (dotnet build NRGB.WinUI.csproj -c Release -p:Platform=x64)"
Push-Location $ProjectDir
$buildExe = $null
if ($dotnetCmd) {
    $restoreOut = & dotnet restore NRGB.WinUI.csproj -r win-x64 2>&1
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
        $candidate = Join-Path $ProjectDir "bin\x64\Release\net8.0-windows10.0.19041.0\win-x64\NRGB.exe"
        $dllBeside = Join-Path (Split-Path -Parent $candidate) "nrg_ffi.dll"
        Log "    nrg_ffi.dll beside NRGB.exe: $(Test-Path $dllBeside)"
        if (Test-Path $candidate) { $buildExe = $candidate }
    } else {
        Log "    STATUS: FAIL"
    }
} else {
    Log "    STATUS: BLOCKED (dotnet missing)"
}

# 4. Read-Only PnP & BaseBoard Cross-Check
Log ""
Log "[4] Read-Only Windows PnP & BaseBoard Inventory Check"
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

# 5. Automated Python Test Suites (if Python installed)
Log ""
Log "[5] Automated Verification Suites"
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

# 6. Optional Application Smoke Launch
Log ""
Log "[6] Application Runtime Smoke Check"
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
