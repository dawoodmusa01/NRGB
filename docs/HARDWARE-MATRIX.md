# N/RGB — Hardware Compatibility Test Matrix

Aakhri update: 2026-12-12 · Version 0.4.0

Qaaida: koi device supported claim nahi hota jab tak us ki asal
hardware communication aur functionality verify na ho jaye. Is matrix
mein sirf **4 verified records** hain (Dawood ke asal PC ke devices,
`data/device-database.json`). Baaki tamam manufacturers research
catalog (`data/research-catalog.json`) mein `UNKNOWN HARDWARE` hain —
brand ka naam hona model support nahi hai.

Light jaane ki wajah se PC band hai, is liye 2026-12-12 tak asal
hardware par rang badalne ka visual test **nahi hua**. Jo verify hua
wo neeche saaf hai; jo baaki hai wo bhi.

## Verified records (4)

| Device (database record) | Connection / VID:PID | Status | Kya verify hua | Kya baaki hai | Tareekh |
|---|---|---|---|---|---|
| ASUS TUF GAMING B850M-E WIFI AURA LED Controller (firmware `AULA3-AR32-0309`) — motherboard onboard RGB + ARGB headers | USB HID `0B05:19AF` | PARTIALLY SUPPORTED | Probe verify: firmware parha gaya, config table se 3 ARGB channels mile. Onboard + har header alag channel/select; sirf selected channel ko packet jata hai (unit test). 15 hardware effects catalogue mein, sab `tested=false`. Restore = Aura default rainbow (code). | Rang/effect asal hardware par badal kar visual confirm; header ginati PC par probe se pakki karna; har effect ek ek karke Dawood ke saamne test (glitch wala hatana); deselect restore asal par; hot-plug asal USB par. Header mein fan/strip laga hai ya nahi — electrically detect nahi hota, kabhi claim nahi hoga. | 2026-12-12 (probe pehle Python prototype se; C++ driver Stage 2) |
| Glorious Model O (wired) — mouse | USB HID `258A:0036` | DETECTED ONLY | Config parhna verify: 520-byte report, effect=1 (rainbow) parse hua. Presence detect hoti hai. | Rang likhna: implement hi nahi kiya (EEPROM likhta hai). Write test Dawood ke saamne hoga; tab tak select disabled, wajah "write test baaki". DPI/buttons/profile kabhi nahi chhede jayenge. | 2026-12-12 |
| Bloody MS68 — keyboard | USB HID `1956:BA11` | UNSUPPORTED | Presence detect hoti hai; command kabhi nahi jata (unit test se refuse verify). | Protocol documented nahi. KeyDominator capture plan `docs/keyboard-ms68-capture-plan.md` mein hai; capture Dawood ke saamne, aadha din ya zyada, nateeja pakka nahi. Tab tak unsupported hi rahega. | 2026-12-12 |
| G.Skill Trident Z5 Neo RGB DDR5 2x16GB 6000MHz (`F5-6000J3636F16G`) — RAM | SMBus (koi VID/PID nahi) | DETECTED ONLY | Sirf record maujood hai, Dawood ki pabandi note ke saath. Detection engine SMBus record ko kabhi probe nahi karta (unit test). Select code mein disabled; profile/Select All se bhi nahi khulta. | Sab kuch baaki — aur tab tak baaki rahega jab tak Dawood khud na kahe: koi RAM test nahi, koi SMBus write nahi, PawnIO nahi, admin service nahi. | 2026-12-12 |

## Research catalog — UNKNOWN HARDWARE (19)

Ye entries sirf research ke liye hain. In mein se kisi model ki
hardware communication verify nahi hui, inhein koi command kabhi
nahi jata, aur UI mein ye supported nahi dikhte. Per-model research
aur asal hardware test ke baad hi koi entry database record banegi.

| Manufacturer / ecosystem | Categories (research scope) | Status | Tareekh |
|---|---|---|---|
| MSI Mystic Light | motherboard, gpu, ram, fan | UNKNOWN HARDWARE | 2026-12-12 |
| Gigabyte RGB Fusion | motherboard, gpu, ram | UNKNOWN HARDWARE | 2026-12-12 |
| ASRock Polychrome | motherboard, ram | UNKNOWN HARDWARE | 2026-12-12 |
| ASUS Aura Sync (dusre models) | motherboard, gpu, ram, peripheral | UNKNOWN HARDWARE | 2026-12-12 |
| Corsair iCUE | ram, fan, aio, keyboard, mouse, headset | UNKNOWN HARDWARE | 2026-12-12 |
| Logitech G HUB / Lightsync | keyboard, mouse, headset, speaker | UNKNOWN HARDWARE | 2026-12-12 |
| Razer Synapse / Chroma | keyboard, mouse, mousepad, headset, controller | UNKNOWN HARDWARE | 2026-12-12 |
| SteelSeries GG / PrismSync | keyboard, mouse, headset | UNKNOWN HARDWARE | 2026-12-12 |
| HyperX NGENUITY | keyboard, mouse, headset, ram | UNKNOWN HARDWARE | 2026-12-12 |
| Cooler Master MasterPlus+ | keyboard, mouse, fan, aio, controller | UNKNOWN HARDWARE | 2026-12-12 |
| NZXT CAM | fan, aio, controller, case | UNKNOWN HARDWARE | 2026-12-12 |
| Lian Li L-Connect | fan, aio, case, controller | UNKNOWN HARDWARE | 2026-12-12 |
| Thermaltake TT RGB PLUS | fan, aio, ram, controller | UNKNOWN HARDWARE | 2026-12-12 |
| DeepCool RGB software / motherboard sync | fan, aio, case, controller | UNKNOWN HARDWARE | 2026-12-12 |
| Kingston FURY CTRL | ram | UNKNOWN HARDWARE | 2026-12-12 |
| TeamGroup T-Force RGB | ram | UNKNOWN HARDWARE | 2026-12-12 |
| ADATA XPG RGB | ram, peripheral | UNKNOWN HARDWARE | 2026-12-12 |
| Sapphire TriXX / Nitro+ RGB | gpu | UNKNOWN HARDWARE | 2026-12-12 |
| PowerColor DevilZone RGB | gpu | UNKNOWN HARDWARE | 2026-12-12 |

Note: HyperX Cloud Core Wireless headset is project mein sirf audio
hai — us par koi RGB claim nahi. MSI safe-mode logic mock unit tests
se verify hai (67/67 blueprint tests), lekin asal MSI hardware par
test nahi hua — Dawood ke PC par MSI board hai hi nahi, motherboard
ASUS hai. Mock test hardware compatibility ka saboot nahi hai.

## Light aane ke baad hardware test checklist

1. PC par Qt6/MSVC build; UI ka photo layout se visual muqabla.
2. AURA probe: header ginati pakki karna.
3. Ek ek header + onboard ka rang/effect badal kar visual confirm;
   jo effect glitch kare, hataana; `tested=true` sirf confirm ke baad.
4. Select/deselect asal restore confirm; hot-plug asal USB par.
5. Mouse write test Dawood ke saamne (EEPROM ehtiyaat ke saath).
6. Installer build + Defender scan.
7. RAM: sirf tab jab Dawood khud kahe. Keyboard: capture plan ke mutabiq.
8. Har natija is matrix mein tareekh ke saath update karna — status
   tabhi badlega jab test asal mein pass ho.
