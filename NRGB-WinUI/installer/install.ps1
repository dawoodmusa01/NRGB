# N/RGB Working 0.3 - per-user install (Windows only, NOT RUN on Linux).
# Verifies SHA-256 BEFORE extracting; never executes the app;
# never touches user data in %LOCALAPPDATA%\NRGB-WinUI.
# UNSIGNED package: verification is the digest you supply.
param(
    [Parameter(Mandatory = $true)][string]$PackageZip,
    [Parameter(Mandatory = $true)][string]$ExpectedSha256
)
$ErrorActionPreference = "Stop"

if ((Split-Path $PackageZip -Leaf) -ne "NRGB-NATIVE-COMPLETE.zip") {
    throw "Unexpected package name; nothing was extracted."
}
if ($ExpectedSha256 -notmatch '^[0-9a-fA-F]{64}$') {
    throw "No valid expected SHA-256 digest; nothing was extracted."
}
$actual = (Get-FileHash $PackageZip -Algorithm SHA256).Hash
if ($actual -ine $ExpectedSha256) {
    throw "Integrity check failed; the package was not opened or run."
}

$programs = Join-Path $env:LOCALAPPDATA "Programs"
$target = Join-Path $programs "NRGB"
$previous = Join-Path $programs "NRGB.previous"
$staging = Join-Path $programs "NRGB.staging"
if (Test-Path $staging) { Remove-Item $staging -Recurse -Force }
Expand-Archive -Path $PackageZip -DestinationPath $staging
foreach ($name in @("NRGB.exe", "neuro-engine.exe", "device-database.json")) {
    if (-not (Test-Path (Join-Path $staging $name))) {
        Remove-Item $staging -Recurse -Force
        throw "Package is missing $name; install aborted, previous install untouched."
    }
}
if (Test-Path $previous) { Remove-Item $previous -Recurse -Force }
if (Test-Path $target) { Move-Item $target $previous }
Move-Item $staging $target
Write-Host "Installed to $target (unsigned package, digest verified)."
Write-Host "Previous version kept at $previous for rollback."
Write-Host "User data in %LOCALAPPDATA%\NRGB-WinUI was not touched."
Write-Host "The app was not started by this script."
