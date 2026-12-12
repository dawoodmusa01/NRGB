N/RGB — Portable Version
=========================
Version 0.4.0 · 2026-12-12

Portable version ka matlab: install kiye baghair, sirf folder se
chalana. Koi admin nahi, Start menu entry nahi, registry mein kuch
nahi likha jata.

Sachhai pehle: portable package abhi bana NAHI hai. Light jaane ki
wajah se PC band hai; Qt6/MSVC build light aane ke baad PC par hoga,
aur portable zip usi build se banegi. Ye file us ka tareeqa hai.

Package mein kya hoga
---------------------
  NRGB.exe                  <- asal app
  Qt6*.dll, platforms\      <- windeployqt ka output (app ke saath lazmi)
  data\device-database.json <- verified devices (sirf 4 records)
  data\research-catalog.json
  docs\USER-MANUAL.md
  docs\KNOWN-LIMITATIONS.md
  VERSION, CHANGELOG.md
  README.txt                <- ye file

Chalane ka tareeqa
------------------
1. Zip ko kisi bhi folder mein extract karo (masalan Desktop\NRGB).
2. NRGB.exe par double click karo. Bas.
3. Band karna ho to app band karo aur folder delete kar do —
   uninstall ki zaroorat nahi, kyun ke kuch install hua hi nahi.

Dhyaan den
----------
- NRGB.exe ko folder se akela kahin aur copy mat karo; Qt DLLs aur
  data\ folder us ke saath rehne chahiye, warna app nahi khulegi ya
  devices detect nahi honge.
- Portable ho ya installed, hadein wohi hain: RAM control band hai
  (test Dawood ke kehne par), keyboard unsupported hai, mouse ka
  write test baaki hai, aur rang ka asal hardware test light aane ke
  baad hoga. Tafseel docs\KNOWN-LIMITATIONS.md mein hai.
- Portable version bhi koi vendor app band nahi karta aur koi
  driver/service install nahi karta.
- Agar "Windows ke saath khud start" chahiye to installed version
  use karo (installer mein optional checkbox hai); portable mein
  autostart nahi lagta.
