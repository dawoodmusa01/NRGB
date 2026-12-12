# N/RGB Hardening — Afterburner, Games, Motherboards, Resources

Dawood ki hidayat (2026-12-12): safety mein koi compromise nahi, code
strong ho, low resources, kisi bhi PC par chal jaye, har motherboard
ke saath compatible honay ki taraf kaam ho, kisi software — khaas taur
par MSI Afterburner — se conflict na ho, kisi game se conflict na ho.

## MSI Afterburner / RTSS — kabhi conflict nahi

- Afterburner monitoring/overclock app hai, RGB nahi chalata. RTSS us
  ka overlay saathi hai.
- Dono conflict catalogue mein companion (non-RGB) apps ke tor par
  pehchane jate hain (`controlsRgb = false`).
- In ke naam par aayi koi bhi observation device ko read-only nahi
  karti, chahe saboot kuch bhi kaha gaya ho — ye RGB device ke malik
  ho hi nahi sakte.
- App inhein kabhi band/disable/uninstall nahi karti, in ke
  sensors/GPU settings ko haath nahi lagati. Saath-saath chalti hai.
- Asal conflict record (masalan MSI Center verified vendor-owned)
  Afterburner/RTSS ki observation se saaf nahi hota; woh sirf verified
  free saboot se saaf hota hai.
- Tests: `cpp/tests/test_hardening.cpp` — har evidence qisam par
  Afterburner conflict nahi, asal conflict barqarar rehta hai.

## Games — koi conflict nahi

- N/RGB kabhi overlay nahi banati, kisi process mein injection/hook
  nahi karti, game ki memory nahi parhti. Anti-cheat ko trigger karne
  wali koi harkat app mein hai hi nahi; ye usool code mein bandhe hain
  (`game_guard.hpp`), setting se khul nahi sakte.
- Fullscreen game chalte waqt software animation FPS cap 10 par gir
  jata hai aur detection polling 10 second par sust ho jati hai, taake
  CPU/RAM game ke liye khaali rahe.
- Hardware-side effect game ke dauran bhi chalta rehta hai kyunki woh
  device khud chalata hai, CPU nahi khata.
- Tray/background mein animation timer band aur polling sust: app
  taqreeban soyi rehti hai.
- Polling kabhi 500ms se tez nahi, chahe setting kuch bhi kahe.

## Har motherboard — asal had, jhooti claim nahi

- Sirf wohi motherboard supported hai jo asal hardware par verified
  ho. Abhi database mein ek hi verified motherboard record hai:
  ASUS TUF GAMING B850M-E WIFI ka AURA controller (0B05:19AF),
  PARTIALLY SUPPORTED, visual colour test light aane ke baad baaki.
- Baaki manufacturers research catalogue mein UNKNOWN HARDWARE hain.
  Brand ka naam hona model support nahi hai.
- Unknown motherboard controller detect ho to screen par saaf
  UNKNOWN/unsupported likha aayega aur command kabhi nahi jayega.
- Database sakhti: koi record khud ko FULLY/PARTIALLY SUPPORTED likh
  de to code andha bharosa nahi karta. Supported status tabhi rehta
  hai jab USB VID/PID, driver version, verified effects aur
  manufacturer/model maujood hon; warna record load par hi DETECTED
  ONLY ho jata hai. Duplicate record id ya duplicate supported
  VID/PID par load refuse ho jata hai.
- Naya motherboard supported tabhi hoga jab exact model asal hardware
  par test ho jaye. Yehi raasta hai har motherboard tak — ek ek karke
  verified, andaza kabhi nahi.

## Low resources — naapa gaya, dawa nahi

- Frame buffer reuse hota hai; LED count na badle to per-frame
  allocation nahi hoti (test se verified).
- Hardening test frame generation naapta hai: 2000 frames x 120 LEDs,
  average ms/frame print hota hai aur 2ms se kam honay ki jaanch hoti
  hai. Ye is machine ka naapa gaya number hai, har PC ka target dawa
  nahi.
- Asal idle RAM/CPU Dawood ke PC par light aane ke baad naapa jayega;
  tab tak 30-60MB wala number andaza hi hai, pakka dawa nahi.

## Baaki hadain jo waisi ki waisi hain

- RAM scope se bahar hai Dawood ke kehne par; koi SMBus write nahi.
- Keyboard (Bloody MS68) unsupported hai jab tak protocol verified na
  ho. Mouse write test baaki hai.
- Motherboard safety ka sakht usool (ek galti par ruk jana, dobara
  koshish na karna) safety module mein alag se mazboot ho raha hai.
