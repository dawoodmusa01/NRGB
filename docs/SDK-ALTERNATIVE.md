# ASUS SDK licence nahi — to alternative kya hai? (asaan alfaaz mein)

N/RGB v1.0.0 · 2026-12-13 · Owner: Musa01

## Sawal

ASUS ka SDK hum apni app ke saath bundle nahi kar sakte, kyunke
us ki redistribution licence saaf nahi mili, aur wo SDK asal mein
ASUS ki apni service (Lighting Service / Armoury Crate wala stack)
ke baghair chalta bhi nahi. To phir colour control hoga kaise?
OpenRGB aur SignalRGB ke paas bhi ASUS SDK nahi hota, phir bhi wo
itne brands par kaam karte hain — wo kaise?

## Jawab, seedha sa

**Wo SDK use hi nahi karte.** Har controller chip se baat karne ka
tareeqa (protocol) khud samajh kar apna driver likhte hain:

- Motherboard/peripheral ke RGB controller ko seedha USB HID
  packets bhejte hain — wohi packets jo vendor ki apni app bhejti
  hai, lekin code un ka apna hota hai.
- Kuch devices (khaas taur par RAM aur kuch motherboard
  controllers) SMBus/I2C par hote hain; wahan bhi wo apna driver
  likhte hain, jahan ye mehfooz aur samjha hua ho.
- OpenRGB khud apni README mein kehta hai ke wo "reverse
  engineered protocols" se direct hardware se baat karta hai aur
  use manufacturer software ki zaroorat nahi
  (https://github.com/CalcProgrammer1/OpenRGB).
- SignalRGB bhi isi tarah apne plugins/drivers use karta hai: har
  USB device ke liye ek JavaScript plugin hota hai jo device ko
  describe karta hai aur colours bhejta hai
  (https://docs.signalrgb.com/developer/plugins/).
- Itne hazaron devices is liye supported hain ke community ke log
  apna hardware bhej kar / test kar ke har naye controller ka
  protocol verify karte rehte hain. Ek ek device, ek ek driver —
  saalon ka kaam hai, koi jaadu nahi.

## Licence wala farq — code copy nahi karna

OpenRGB ka code GPL-2.0 licence par hai. Us ka code copy kar ke
N/RGB mein daalna theek nahi: ek to licence ki shartein lag jati
hain, doosra Dawood ka rule hai ke **method samajh kar apna code
likhna hai (clean-room)**. Protocol ke facts (packet ki shakal,
command bytes) samajhna aur phir apni implementation likhna —
yehi sahi tareeqa hai, aur N/RGB mein yehi hua hai.

## Hamara alternative bhi yehi hai

1. **ASUS (verified controller):** hamara apna driver pehle se
   hai — ASUS AURA USB HID controller (0B05:19AF) ke liye
   clean-room HID protocol (`cpp/src/aura_driver.cpp`). SDK ki
   zaroorat hi nahi, koi vendor DLL/service nahi, standard user
   par chalta hai. Sirf physical colour test baaki hai (owner
   Apply test) — is liye status PARTIALLY SUPPORTED aur colour
   UNVERIFIED likha hai.
2. **Baqi brands (MSI / Gigabyte / ASRock / Colorful / RAM):**
   jab kisi controller ka protocol documented ya mehfooz tareeqe
   se verified ho jaye, exact hardware par test ho, tab us ka
   adapter bane ga. Us se pehle wo DETECTED ONLY / UNSUPPORTED /
   UNKNOWN rahenge — fake support nahi, andazay se register ya
   SMBus write nahi, kyunke ghalat write motherboard/RAM ko nuqsan
   de sakti hai.
3. **Vendor SDK kabhi use ho to:** sirf tab jab licence saaf ho,
   service ki shartein samajh aa jayein, ownership chupke se na
   li jaye, aur physical test ho jaye. Tab bhi SDK bundle nahi
   hoga jab tak redistribution ki ijazat likhi hui na mile
   (`docs/VENDOR-SDK-RESEARCH.md`, `docs/ASUS-SDK-LICENSING.md`).

Seedhi baat: SDK na hona rukawat nahi hai — apna driver hi asal
raasta hai, OpenRGB/SignalRGB bhi yehi karte hain. Farq sirf itna
hai ke un ke paas saalon ki community testing hai; hum ek ek
controller verify kar ke aage barhenge, jhooti support ka dawa
kiye baghair.
