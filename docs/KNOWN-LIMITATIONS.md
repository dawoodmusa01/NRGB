# N/RGB — Known Limitations (saari hadein, saaf)

Version 0.4.0 · 2026-12-12

Ye file wo sab likhti hai jo N/RGB abhi **nahi** karta ya jo abhi
verify nahi hua. Koi cheez yahan se hatayegi to sirf asal test ke
baad, tareekh ke saath.

## Hardware test baaki hai (light gayi hai, PC band hai)

- Rang/effect asal hardware par badal kar visual confirm **nahi
  hua**. AURA probe (firmware + config table, 3 ARGB channels) aur
  mouse config read verify hain; us se aagay ka dawa nahi.
- ARGB header ginati PC par probe chala kar pakki karni hai. UI mein
  headers utne hi aate hain jitne detect hon; detect na hon to ek
  bhi nahi — fixed ginati kabhi nahi dikhayi jati.
- Qt6 UI ka asal Windows build aur layout photo se visual muqabla
  baaki hai. UI code aur dashboard model test shuda hain, screen par
  dekha nahi gaya.
- Windows HID transport (`hid_transport_win.cpp`) MSVC par compile
  verify nahi hua (development Linux par hui). Windows build ka dawa
  PC build ke baad hi hoga.
- Installer script tayyar hai, lekin asal `NRGB-Setup.exe` build aur
  Defender scan light aane ke baad PC par honge. Portable package bhi
  usi build se banega.
- Resource targets (idle RAM 30–60 MB, CPU 0–1%) sirf targets hain —
  benchmark asal Windows app par hoga, abhi koi dawa nahi.

## Devices ki hadein

- **Sirf 4 verified records hain** (`data/device-database.json`):
  ASUS AURA controller (PARTIALLY SUPPORTED), Glorious Model O mouse
  (DETECTED ONLY), Bloody MS68 keyboard (UNSUPPORTED), G.Skill RAM
  (DETECTED ONLY, band). Baaki 19 manufacturer ecosystems research
  catalog mein `UNKNOWN HARDWARE` hain — universal compatibility ka
  koi dawa nahi, brand support model support nahi.
- **RAM control nahi hoti.** Dawood ki pabandi: jab tak wo khud na
  kahe, koi RAM test nahi, SMBus write nahi, PawnIO nahi, admin
  service nahi. RAM select code mein disabled hai; profile ya
  Select All se bhi nahi khulta.
- **Keyboard unsupported hai.** Bloody MS68 ka protocol documented
  nahi; capture plan maujood hai lekin capture baaki hai (aadha din
  ya zyada, nateeja pakka nahi). Keyboard ko koi command nahi jata.
- **Mouse sirf parha jata hai.** Config read verify hai; rang likhna
  implement hi nahi kiya kyun ke wo EEPROM likhta hai. Write test
  Dawood ke saamne hoga; tab tak mouse select disabled hai.
- **ARGB header occupancy detect nahi hoti.** Kis header mein
  fan/strip laga hai, ye electrically pata nahi chal sakta (data line
  ek-tarfa hai). UI saaf "detect nahi ho saka" kehti hai; confirm
  rang badal kar khud karna hoga.
- **Effects sab "test baaki" hain.** 15 AURA hardware modes catalogue
  mein hain, koi bhi asal par confirm nahi. Jo glitch karega, hata
  diya jayega. Music mode ko audio feed aam tor par Armoury Crate
  deta tha — akele shayad kuch na ho, test mein pata chalega.
- **Reactive / Temperature effects nahi hain** — un ke liye lagataar
  polling/streaming chahiye jo low-resource waday ke khilaf hai.
  Per-LED / per-key control bhi abhi nahi hai.
- **GPU, AIO, fan controller, headset, mousepad waghera** — koi
  verified support nahi; sab research catalog mein unknown hain.
  HyperX headset is project mein sirf audio hai, RGB claim nahi.

## Conflict / safe mode ki hadein

- MSI safe mode logic mock unit tests se verify hai, asal MSI
  hardware par test nahi hua (Dawood ke PC par MSI board nahi hai).
- "Check Again" ka asal ownership check backend PC par verify hoga;
  tab tak UI unknown ownership bhejti hai aur safe mode barqarar
  rehta hai — jhoota "free hai" dawa nahi kiya jata.
- N/RGB kisi vendor app (MSI Center, Armoury Crate, iCUE, Synapse
  waghera) ko kabhi band/disable/uninstall nahi karta, aur
  simultaneous control ka koi waada nahi — conflict par device
  safe mode mein jata hai, baaki devices chalte rehte hain.
- Deselect par purani/default lighting restore jahan supported ho
  wahan hoti hai; supported na ho ya fail ho to warning aati hai —
  restore ki guarantee har device par nahi hai.

## Software ki hadein

- Profile system ki bunyaad hai (selection save/restore, Default
  profile, corrupt file par purani sahi copy se recovery), lekin
  profile banane/rename/import/export wala poora UI abhi nahi bana.
- Settings page abhi placeholder hai (Start with Windows / tray
  options installer aur config mein hain, UI se badalna baaki hai).
- Unknown device ko command bhejne ka raasta code mein band hai —
  naya device tabhi chalega jab us ka verified record aur driver
  bane. Ye hifazat hai, lekin is ka matlab hai naye hardware par
  foran support nahi milega.
- Mock devices sirf unit tests mein hain (166/166 pass, 2026-12-12);
  ye hardware compatibility ka saboot nahi hain.
- OpenRGB code shamil nahi hai (GPL-2.0; license faislay ke baghair
  copy/link nahi hoga) — is liye OpenRGB ki device list N/RGB ki
  support list nahi hai.
- App Windows 10/11 ke liye hai; Linux/macOS version nahi hai
  (core library wahan test hoti hai, lekin hardware transport
  Windows ka hai).
