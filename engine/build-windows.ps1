# N/RGB v1.0.0 - Windows build script (backend + tests, optional
# Electron installer/portable).
#
# Run from PowerShell on Windows with Visual Studio 2022 (Desktop
# development with C++) and CMake 3.20+ installed:
#
#   powershell -ExecutionPolicy Bypass -File .\build-windows.ps1
#   powershell -ExecutionPolicy Bypass -File .\build-windows.ps1 `
#       -ElectronProject ..\electron -Installer
#
# The backend is built from this editable source tree (cpp/), the
# full CTest suite runs, and nrgb-backend.exe is copied into the
# Electron project's backend\ folder when -ElectronProject is
# given. With -Installer the Electron NSIS installer + portable
# exe are built too (that step needs Node.js/npm and works on
# Windows; on Linux electron-builder's NSIS target needs wine32).
# No colour command is sent by this script.
param(
    [string]$Configuration = "Release",
    [string]$ElectronProject = "",
    [switch]$Installer
)
$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $Root

cmake -S . -B build-win64 -A x64 -DNRGB_ENABLE_QT_UI=OFF
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed" }
cmake --build build-win64 --config $Configuration --parallel
if ($LASTEXITCODE -ne 0) { throw "Backend build failed" }
ctest --test-dir build-win64 -C $Configuration --output-on-failure
if ($LASTEXITCODE -ne 0) { throw "CTest failed" }

$BackendExe = Join-Path $Root "build-win64\win32\$Configuration\nrgb-backend.exe"
if (-not (Test-Path $BackendExe)) { throw "Backend exe not found: $BackendExe" }
Write-Host "Backend built: $BackendExe"

if ($ElectronProject -ne "") {
    $Dest = Join-Path $ElectronProject "backend"
    New-Item -ItemType Directory -Force -Path $Dest | Out-Null
    Copy-Item $BackendExe (Join-Path $Dest "nrgb-backend.exe") -Force
    Copy-Item (Join-Path $Root "data\device-database.json") $Dest -Force
    Write-Host "Backend copied to $Dest"
    if ($Installer) {
        Push-Location $ElectronProject
        try {
            if (-not (Test-Path "node_modules")) { npm install }
            if ($LASTEXITCODE -ne 0) { throw "npm install failed" }
            npm run dist
            if ($LASTEXITCODE -ne 0) { throw "Electron dist (NSIS + portable) failed" }
        } finally { Pop-Location }
    }
}
Write-Host "Done. Physical colour remains UNVERIFIED until the owner Apply test."
