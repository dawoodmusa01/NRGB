# N/RGB Working 0.3 - per-user uninstall (Windows only, NOT RUN on Linux).
# Removes program files only. User data is preserved.
$ErrorActionPreference = "Stop"

$programs = Join-Path $env:LOCALAPPDATA "Programs"
$target = Join-Path $programs "NRGB"
$previous = Join-Path $programs "NRGB.previous"

# Remove the startup entry only when it points at this install.
$runKey = "HKCU:\Software\Microsoft\Windows\CurrentVersion\Run"
$entry = (Get-ItemProperty -Path $runKey -Name "NRGB" -ErrorAction SilentlyContinue).NRGB
if ($entry -and $entry -like "*$target*") {
    Remove-ItemProperty -Path $runKey -Name "NRGB"
    Write-Host "Removed the launch-at-startup entry for this install."
}
foreach ($folder in @($target, $previous)) {
    if (Test-Path $folder) {
        Remove-Item $folder -Recurse -Force
        Write-Host "Removed $folder"
    }
}
Write-Host "Settings, profiles and logs in %LOCALAPPDATA%\NRGB-WinUI were preserved."
Write-Host "Delete that folder yourself if you want them gone."
