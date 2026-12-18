# N/RGB

N/RGB is a native Windows RGB lighting controller, built clean-room with its own
drivers and its own Neuro Engine backend. Reliability first: fewer features,
working properly, with honest hardware status ? detection is never presented
as control.

## Version 2.6 (Native WinUI)

- Native WinUI app with a fixed-size, sharp interface: Home (Quick Lighting),
  Lighting Studio, Compatibility, Settings and About.
- 23 lighting effects, exact-colour pipeline (the colour you pick is the
  colour that is previewed and sent), profiles with save/export/import, and
  per-channel device zones with select/sync.
- Lighting power on/off that restores the last look safely after a restart.

## Hardware status (honest labels)

- **VERIFIED:** ASUS TUF B850M-E WiFi Aura ARGB headers ? static, breathing
  and animated effects, brightness and speed.
- **DETECTED ONLY / BLOCKED:** RAM lighting and GPU lighting are detected and
  shown, but never written to.
- **PENDING CAPTURE (zero-write):** Bloody MS68, Glorious Model O and Razer
  devices are detected only. No guessed packets are ever sent; control is
  enabled only after a real capture and an owner-present test.

## Download

Get `NRGB-Setup-2.6-win-x64.exe` from the
[Releases](https://github.com/dawoodmusa01/NRGB/releases) page.

## Build from source

Requirements: Windows 10/11, .NET 8 SDK, Visual Studio C++ build tools for
the engine.

```powershell
dotnet publish NRGB-WinUI\NRGB.WinUI.csproj -c Release -r win-x64 --self-contained true
```

The C++ Neuro Engine source is in `engine\`. The installer script is in
`installer\NRGB-Setup-2.6.iss` (Inno Setup 6).

## History

The earlier Electron v1.00 app is preserved on the
`electron-v1.00-archive` branch.

## Licence

Copyright (C) 2026 Dawood Musa. N/RGB is free software under the
GNU General Public License v3.0 ? see [LICENSE](LICENSE).
