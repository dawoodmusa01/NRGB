# N/RGB v1.0.0 - Electron Windows build (NSIS installer + portable).
#
# Run on Windows (Node.js/npm required):
#   powershell -ExecutionPolicy Bypass -File .\build-windows.ps1
#
# On Linux electron-builder can produce the win-unpacked portable
# folder, but the NSIS installer target needs wine32; that is why
# the installer is built here on Windows. The backend exe in
# backend\ must already be the v1.0.0 build (see the backend
# source tree's build-windows.ps1, which can copy it here).
# No colour command is sent by this script.
$ErrorActionPreference = "Stop"
Set-Location (Split-Path -Parent $MyInvocation.MyCommand.Path)
if (-not (Test-Path "backend\nrgb-backend.exe")) {
    throw "backend\nrgb-backend.exe missing - build the backend source first"
}
if (-not (Test-Path "node_modules")) { npm install }
if ($LASTEXITCODE -ne 0) { throw "npm install failed" }
node --test electron/nrgb-core.test.js
if ($LASTEXITCODE -ne 0) { throw "Electron mock tests failed" }
npm run typecheck
if ($LASTEXITCODE -ne 0) { throw "Typecheck failed" }
npm run dist
if ($LASTEXITCODE -ne 0) { throw "electron-builder dist failed" }
Write-Host "Done: dist\ holds the NSIS installer and portable exe."
Write-Host "Physical colour remains UNVERIFIED until the owner Apply test."
