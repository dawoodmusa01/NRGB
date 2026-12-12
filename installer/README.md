# N/RGB Installer — build tareeqa

`NRGB.iss` Inno Setup script hai. **Asal installer file abhi bani
nahi hai** — light jaane ki wajah se PC band hai. Light aane ke baad
PC par ye steps honge:

## PC par chahiye hoga

1. **Inno Setup 6** (free, jrsoftware.org) — PC par install karna
   hoga; ye sirf installer *banane* ke liye hai, N/RGB chalane ke
   liye user ko nahi chahiye.
2. Qt 6 + MSVC Release build aur `windeployqt` output
   (`build\deploy\NRGB.exe` + Qt DLLs) — tafseel `docs/DEVELOPER.md`.

## Build

```bat
cd installer
"C:\Program Files (x86)\Inno Setup 6\ISCC.exe" NRGB.iss
```

Output: `dist\NRGB-Setup.exe`. Us ke baad **Defender scan** lazmi hai
— scan pass hue baghair installer kisi ko nahi diya jayega.

## Installer kya karta hai / nahi karta

- Per-user install `%LOCALAPPDATA%\Programs\NRGB` mein; admin
  password nahi maangta.
- Start menu shortcut + uninstaller (Settings → Apps mein entry).
- Desktop shortcut aur "Windows ke saath start" dono **optional
  checkbox** hain, default band. Autostart tick ho to HKCU Run entry
  banti hai, uninstall par khud hat jati hai.
- Koi vendor app (MSI Center, Armoury Crate, iCUE, Synapse...)
  band, disable ya uninstall **nahi** karta.
- Koi driver, RAM/SMBus backend, PawnIO ya admin service install
  **nahi** karta — Dawood ki pabandi ke mutabiq.
- Uninstall app files/shortcut/autostart entry hatata hai; user ke
  profiles/config chupke se nahi mitata.

Version badle to `NRGB.iss` ka `MyAppVersion`, root `VERSION` file
aur `CMakeLists.txt` — teeno sync rakho. `AppId` kabhi mat badlo.
