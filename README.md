# N/RGB v1

Dawood ke PC ke liye halka ARGB control software. Armoury Crate / SignalRGB
ka bhaari bojh nahi — koi polling nahi, device ko sirf Apply par likha
jata hai, ek hi instance, tray icon, proper install/uninstall.

## Devices (v1)
- **Motherboard onboard RGB** ASUS TUF B850M-E WiFi — AURA USB controller
  `0B05:19AF`, firmware `AULA3-AR32-0309` par probe verify hua. Alag tick.
- **ARGB headers** — jitne asal mein detect hon utne hi UI mein aate hain
  (1 detect to 1, 4 detect to 4; fixed ginati kabhi nahi), har header alag tick, sirf
  tick wala header badalta hai. Channel ginati controller ki config table
  se probe mein parhi jati hai (channel discovery); asal ginati light
  aane ke baad PC par probe chala kar pakki hogi, us se pehle fallback
  3 headers "test baaki" label ke saath dikhte hain.

## Auto-detect halat
Har device/header ke saath halat dikhti hai, sirf jo asal mein parha ja
sake:
- Onboard RGB: config table mein LED ginati mile to "laga hua hai
  (N LEDs)", warna "pata nahi chal saka".
- ARGB headers: controller sirf headers ki ginati batata hai, kis header
  mein fan/strip laga hai ye detect nahi hota (ARGB data line ek-tarfa
  hai) — is liye saaf "detect nahi ho saka" likha hai, andaza nahi.
  Light ke baad ek ek header ka rang badal kar Dawood confirm karega.
- Mouse/keyboard: USB par mile to "laga hua hai", na mile to
  "kuch nahi laga".
- RAM: "detect nahi ho saka, test baaki, Dawood ke kehne par" — tick
  disabled, koi test nahi.
- **Mouse** Glorious Model O `258A:0036` — config parhna verify hua,
  likhna v1 mein band hai (EEPROM likhta hai, Dawood ke saamne test baaki).
- **Keyboard** Bloody MS68 `1956:BA11` — abhi support nahi (protocol
  documented nahi), tick list mein note ke saath dikhta hai.
- **RAM** G.Skill Trident Z5 Neo — devices list mein tick dikhta hai
  lekin disabled hai, saath "test baaki, Dawood ke kehne par" likha hai.
  Dawood ke kehne par RAM par test bilkul nahi karna jab tak wo khud na
  kahe: RAM/SMBus par koi likhai nahi, koi PawnIO install nahi, koi
  admin service nahi.

## Effects
AURA controller ke saare hardware modes: Off, Static, Breathing,
Flashing, Spectrum Cycle, Rainbow, Spectrum Breathing, Chase Fade,
Spectrum Chase Fade, Chase, Spectrum Chase, Wave (Spectrum),
Chase Rainbow Pulse, Random Flicker, Music + rang chunna + brightness.
Ye sab controller ke apne modes hain, software streaming nahi, is liye
background mein CPU/RAM nahi lagta. Jo effect asal device par test nahi
hua UI mein "test baaki" likha aata hai; light aane ke baad ek ek karke
Dawood ke saamne test hoga, glitch wala hata diya jayega.
Reactive / Temperature hardware mode nahi hain — un ke liye lagataar
polling/streaming chahiye jo low-resource waday ke khilaf hai, is liye
shamil nahi. Music mode ko audio feed Armoury Crate deta tha, akele mode
lagane se shayad kuch na ho, test mein pata chalega.
Har device alag tick select/deselect; sirf selected badalta hai.
"Default wapas" button Aura default rainbow par le jata hai.

## Tareeqa kyun yehi chuna
Python + Windows HID API (ctypes), koi third-party driver nahi, admin
nahi chahiye. OpenRGB service ke muqable mein ye bohat halka hai aur
kisi aur app se takraav nahi karta. GUI tkinter (stdlib), tray pystray.
Ek hi exe installer + app + uninstaller hai; per-user install
`%LOCALAPPDATA%\Programs\NRGB`, Start menu shortcut, Settings mein
uninstall entry.

## Build (PC par)
```
pip install pyinstaller
pyinstaller --onefile --noconsole --name NRGB-Setup src\noor_argb.py
```
(hidwin.py aur devices.py src mein saath rakho; PyInstaller imports utha lega.)

## Test halat
- AURA probe (firmware + config table) PC par verify: 3 ARGB channels.
- Mouse config read verify: effect=1 (rainbow), 520-byte report.
- Rang badalne ka test shuru hua tha lekin light chali gayi, PC band ho
  gaya, is liye visual confirm baaki hai. Installer build + Defender
  scan bhi light aane ke baad PC par hoga.
- Code yahan tayyar hai: `src/noor_argb.py`, `src/devices.py`,
  `src/hidwin.py`. Syntax compile check pass hai.

## N/RGB minimal UI + MSI safe mode
Dawood ke photo walay layout par dashboard transfer ho gaya hai: sidebar
Home/Settings/About, top status bar, Devices card, Lighting Control card.
Naam har jagah N/RGB hai. Tafseel: `docs/nrgb-ui-safe-mode.md`,
report: `NRGB-UI-REPORT.md`, plan: `NRGB-UI-PLAN.md`.


## License

Copyright (C) 2026 Dawood Musa.

N/RGB is licensed under the **GNU General Public License v3.0**
(GPL-3.0). See the [LICENSE](LICENSE) file for the full text.

- You may use, study, share and modify this code.
- If you use or redistribute this code, you **must keep the copyright
  notice and give credit to Dawood Musa** — you may not present this
  work as your own.
- If you distribute a modified version, it **must stay open source
  under this same GPL-3.0 license**, with its source code available.
- This software comes with no warranty.
