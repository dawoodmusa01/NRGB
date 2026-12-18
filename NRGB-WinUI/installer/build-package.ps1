# N/RGB Working 0.3 - package builder (Windows only, NOT RUN on Linux).
# Verifies a publish folder, then zips it and prints SHA-256.
# UNSIGNED: no signing step exists; do not claim otherwise.
param(
    [Parameter(Mandatory = $true)][string]$PublishFolder,
    [string]$OutputZip = "NRGB-NATIVE-COMPLETE.zip"
)
$ErrorActionPreference = "Stop"

$required = @("NRGB.exe", "neuro-engine.exe", "device-database.json")
foreach ($name in $required) {
    if (-not (Test-Path (Join-Path $PublishFolder $name))) {
        throw "Publish folder is missing $name; refusing to package."
    }
}
if (Test-Path $OutputZip) { Remove-Item $OutputZip }
Compress-Archive -Path (Join-Path $PublishFolder "*") -DestinationPath $OutputZip
$hash = (Get-FileHash $OutputZip -Algorithm SHA256).Hash.ToLowerInvariant()
Write-Host "Package: $OutputZip"
Write-Host "SHA-256: $hash"
Write-Host "UNSIGNED package. Publish this digest with the release;"
Write-Host "install.ps1 refuses to extract without a matching digest."
