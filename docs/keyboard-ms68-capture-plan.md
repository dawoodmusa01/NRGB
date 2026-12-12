# Bloody MS68 (1956:BA11) — protocol capture plan

Halat: **UNSUPPORTED**. Bloody ka RGB protocol documented nahi hai aur
OpenRGB ki supported list mein MS68 nahi mila. Jab tak asal capture se
protocol samajh na aaye, keyboard ko koi command nahi bhejna aur
support ka jhoota claim nahi karna. Keyboard apne Fn preset effects par
chalta rahega.

## Hal ka raasta (Dawood ke saamne, light aane ke baad)
1. Dawood ki ijazat se Bloody KeyDominator official software install
   karna (sirf capture ke liye; baad mein uninstall ka option Dawood ka).
2. USB traffic capture (Wireshark + USBPcap, ya Windows par HID report
   logger) chalate hue KeyDominator se ek ek kaam karna:
   - static rang badalna (laal, hara, neela alag alag),
   - brightness kam/zyada,
   - ek preset effect on karna,
   - lighting off karna.
3. Har action ke HID output/feature reports ko alag file mein save
   karke farq parhna: report ID, command byte, rang ke bytes ki jagah,
   checksum hai ya nahi, per-key data hai ya zone data.
4. Samjha hua packet apne driver se ek dafa bhejna, Dawood aankh se
   confirm kare ke rang asal mein badla. Sirf tab status
   PARTIALLY SUPPORTED hoga aur database update hoga.
5. Agar capture se protocol na samjhe to keyboard UNSUPPORTED hi
   rahega aur wajah report mein saaf likhi jayegi. Andaze se packet
   kabhi nahi bhejna — ghalat packet keyboard ki profile/macro memory
   kharab kar sakta hai.

## Waqt ka sachha andaza
Aadha din ya zyada lag sakta hai aur nateeja pakka nahi. Is liye ye
kaam pehle version (motherboard + fans + mouse) ke baad rakha hai.
