# N/RGB WinUI — dependency & licence audit

GPL-3.0 · © Dawood Musa · Publisher: Musa01
Audited 14 December 2026 from the project tree in `NRGB-WinUI/`
(source audit on Linux; no Windows build was produced for this audit).

## Shipped code

| Component | Origin | Licence | Notes |
|---|---|---|---|
| WinUI app (C#/XAML, `*.cs`, `*.xaml`) | Own code for this project | GPL-3.0 (`LICENSE`) | No third-party source copied in. |
| Neuro Engine (`backend/neuro-engine.exe`) | Own C++ backend, same engine as the Electron build | GPL-3.0 | Runs beside the app; line-JSON over stdin/stdout. SHA-256 `85e3743fea3fc9423be04a23ec7f8cc32fa626aef029ba0849a6eeec7adc3c95` (2,102,272 bytes, PE32+ x86-64). |
| Device database (`backend/device-database.json`) | Own data file | GPL-3.0 | 495 identification records; identification is not support. SHA-256 `251ccf5492ee7fc2856038eeb3e8d1fcd8678f8db1ae0fc43623af100b6fa8fa`. |
| Box icon (`Assets/icon.ico`) | Own artwork | GPL-3.0 | 7 sizes. SHA-256 `677f91da0fa170799686f9bd59dff0bff755666a1ceb85c1d0650149b0332a58`. |

## NuGet packages (only two, both Microsoft, build/runtime support)

Declared in `NRGB.WinUI.csproj`; `tests/run_tests.py` fails if any
other package is added without updating this audit.

| Package | Version | Purpose | Licence |
|---|---|---|---|
| Microsoft.WindowsAppSDK | 1.5.240311000 | WinUI 3 runtime. Self-contained: support files ship inside the publish folder, so the app opens on a PC without them installed. Folder will be roughly 50–80 MB. | Microsoft Software License Terms for the Windows App SDK (redistribution of the runtime binaries with the app is permitted under those terms; source is not included). |
| Microsoft.Windows.SDK.BuildTools | 10.0.22621.3233 | Build-time Windows SDK tools only; not shipped as app code. | Microsoft Software License Terms for the Windows SDK. |

No other NuGet packages. In particular: no Win2D, no tray-icon library
(tray is own Win32 interop in `Services/TrayService.cs`), no JSON
library beyond `System.Text.Json` in the framework, no analytics,
no telemetry, no ads SDK.

## Framework / OS surface used

- .NET 8 (`net8.0-windows10.0.19041.0`, minimum Windows 10 1809 /
  `TargetPlatformMinVersion 10.0.17763.0`), self-contained publish.
  .NET runtime licence: MIT (Microsoft); the self-contained publish
  carries its own licence notices in the output folder.
- WinUI 3 / Windows App SDK APIs: `Microsoft.UI.Xaml.*`,
  `Microsoft.UI.Windowing`, `Microsoft.UI.Composition`,
  `Microsoft.UI.Dispatching`, `Windows.UI.*`, `Windows.Foundation`.
- Win32 interop (own P/Invoke): tray icon, foreground-window check for
  auto-profile, sleep/resume notifications. No injection, no hooks
  into other programs, no process termination of other apps — the
  only process ever stopped is our own `neuro-engine.exe` child.
- Registry: one per-user value, `HKCU\...\Run\NRGB`, only when
  "Launch at startup" is on, verified by read-back.
- Network: one outbound HTTPS call, the About page update check
  against the project's own GitHub releases (`System.Net.Http`).
  Nothing is sent except the request itself (User-Agent `N-RGB`).

## Bundled fonts

| Font | File | Licence |
|---|---|---|
| Inter Variable + Italic | `Assets/Fonts/InterVariable.ttf`, `InterVariable-Italic.ttf` | SIL Open Font License 1.1 — full text in `Assets/Fonts/Inter-LICENSE.txt`, shipped in the publish folder. |
| JetBrains Mono | `Assets/Fonts/JetBrainsMono.ttf` | SIL Open Font License 1.1 — full text in `Assets/Fonts/JetBrainsMono-LICENSE.txt`, shipped in the publish folder. |

OFL 1.1 permits bundling/redistribution with the licence text, which
is included. Font names are not used to claim endorsement.

## Licence compatibility

- Project licence GPL-3.0; OFL 1.1 fonts are separate works bundled
  alongside, which OFL permits.
- Microsoft runtime binaries are redistributed under Microsoft's
  terms as unmodified support files; no Microsoft source is included
  and no GPL claim is made over them.
- No other software's name appears in code, UI or docs (checked by
  `tools/validate.py` and `tests/run_tests.py`). Hardware brand names
  appear only to identify detected hardware.
- No guessed protocol packets; EXPERIMENTAL drivers are gated by
  owner-present two-checkbox confirmation and the engine re-checks
  every gate. PENDING CAPTURE / BLOCKED (incl. RAM, GPU) never write.

## Not yet verified

- The publish folder itself has **not** been produced yet: this
  machine is Linux and cannot build WinUI 3. First Windows
  `dotnet publish` must confirm the self-contained output really
  contains `NRGB.exe`, `neuro-engine.exe`, `device-database.json`,
  fonts + font licences, icon, and Windows App SDK support files,
  and that no extra package crept in via restore.
- The app is unsigned. SmartScreen will warn on first run
  (More info → Run anyway) until a signing certificate exists.
