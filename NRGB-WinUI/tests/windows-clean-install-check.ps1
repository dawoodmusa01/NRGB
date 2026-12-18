# N/RGB WinUI - clean-install / startup / shutdown checks (Windows)
#
# Run AFTER a Windows publish, on the test PC, from the publish folder:
#   powershell -ExecutionPolicy Bypass -File windows-clean-install-check.ps1 -PublishDir .
#
# This script was written on Linux and has NOT been run yet. It checks
# the publish folder contents, first start, engine child process,
# settings creation, clean shutdown (no orphan engine), second start,
# and the startup registry entry only if you enabled it in the app.
# It never sends a lighting command and never touches hardware.
param(
    [string]$PublishDir = ".",
    [int]$StartWaitSeconds = 12
)

$ErrorActionPreference = "Continue"
$failures = @()
function Check($name, $ok, $detail = "") {
    if ($ok) { Write-Host "PASS $name $detail" }
    else { Write-Host "FAIL $name $detail"; $script:failures += $name }
}

$dir = (Resolve-Path $PublishDir).Path
Write-Host "Publish folder: $dir"

# --- clean-install contents -------------------------------------------
foreach ($f in @("NRGB.exe", "neuro-engine.exe", "device-database.json",
                 "Assets\icon.ico",
                 "Assets\Fonts\InterVariable.ttf",
                 "Assets\Fonts\JetBrainsMono.ttf",
                 "Assets\Fonts\Inter-LICENSE.txt",
                 "Assets\Fonts\JetBrainsMono-LICENSE.txt")) {
    Check "file present: $f" (Test-Path (Join-Path $dir $f))
}
# Self-contained Windows App SDK support files must be in the folder,
# otherwise the app will not open on a PC without them installed.
$support = Get-ChildItem $dir -Filter "Microsoft.UI.Xaml.dll" -Recurse -ErrorAction SilentlyContinue
Check "Windows App SDK support files shipped (self-contained)" ($null -ne $support)
$sizeMb = [math]::Round(((Get-ChildItem $dir -Recurse -File | Measure-Object Length -Sum).Sum / 1MB), 1)
Write-Host "Publish folder size: $sizeMb MB (expected roughly 50-80 MB)"

$settingsDir = Join-Path $env:LOCALAPPDATA "NRGB-WinUI"
$hadSettings = Test-Path (Join-Path $settingsDir "settings.json")
Write-Host "Existing settings before test: $hadSettings (delete $settingsDir yourself for a true clean-install test)"

# --- first start --------------------------------------------------------
$proc = Start-Process (Join-Path $dir "NRGB.exe") -WorkingDirectory $dir -PassThru
Start-Sleep -Seconds $StartWaitSeconds
Check "app still running after ${StartWaitSeconds}s (splash + boot)" (-not $proc.HasExited)
$engine = Get-Process neuro-engine -ErrorAction SilentlyContinue
Check "neuro-engine child process running" ($null -ne $engine)
Check "settings folder created" (Test-Path $settingsDir)

# --- clean shutdown -----------------------------------------------------
# Close the main window the polite way; the app must dispose the engine.
if (-not $proc.HasExited) { $proc.CloseMainWindow() | Out-Null }
$exited = $proc.WaitForExit(15000)
Check "app exits on window close (or minimises to tray - check tray icon)" $exited
if ($exited) {
    Start-Sleep -Seconds 3
    $orphan = Get-Process neuro-engine -ErrorAction SilentlyContinue
    Check "no orphan neuro-engine after shutdown" ($null -eq $orphan)
} else {
    Write-Host "NOTE: app may have minimised to tray. Right-click tray icon -> Exit, then re-check for orphan neuro-engine."
}

# --- second start (settings now exist) ----------------------------------
$proc2 = Start-Process (Join-Path $dir "NRGB.exe") -WorkingDirectory $dir -PassThru
Start-Sleep -Seconds $StartWaitSeconds
Check "second start still running" (-not $proc2.HasExited)
if (-not $proc2.HasExited) { $proc2.CloseMainWindow() | Out-Null; $proc2.WaitForExit(15000) | Out-Null }

# --- startup entry (only if enabled in Settings) ------------------------
$run = Get-ItemProperty "HKCU:\Software\Microsoft\Windows\CurrentVersion\Run" -Name "NRGB" -ErrorAction SilentlyContinue
if ($run) { Write-Host "Startup entry present: $($run.NRGB)" }
else { Write-Host "Startup entry absent (correct if 'Launch at startup' is off)" }

Write-Host ""
if ($failures.Count -eq 0) { Write-Host "All checks passed."; exit 0 }
Write-Host "$($failures.Count) failure(s): $($failures -join '; ')"; exit 1
