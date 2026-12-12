# N/RGB — User Manual (Dawood ke liye)

Version 0.4.0 · 2026-12-12

Ye manual saada alfaaz mein hai. Jo cheez abhi test nahi hui, wo saaf
likhi hai — koi jhoota dawa nahi.

## N/RGB kya hai

N/RGB ek halki si Windows app hai jo aap ke PC ki RGB lights control
karti hai, baghair Armoury Crate / SignalRGB jaisi bhaari apps ke.
Koi account nahi, internet nahi chahiye, koi ads ya telemetry nahi.
App device ko sirf tab likhti hai jab aap kuch apply karte hain —
background mein lagataar polling nahi hoti.

## Tray aur startup

- Startup aur tray OPTIONAL hai: install honay se kuch khud on
  nahi hota. Installer ka checkbox bhi default untick hai.
- Agar aap Settings mein "Start with Windows" tick karen to PC on
  hotay hi N/RGB khud start ho jayegi; "Start Minimized" tick ho
  to minimize hokar side par system tray (ghari ke paas wale
  chhote icons) mein khulegi. Tick hatane par ye band ho jata hai,
  registry entry bhi hat jati hai.
- "Minimize to Tray" tick ho tab hi minimize karne par window
  tray mein jati hai; warna aam minimize hota hai.
- Tray icon par hara nuqta matlab chal rahi hai, narangi matlab
  SAFE MODE (control ruka hua), surkh matlab band.
- Tray icon par double click karne se window wapas khul jati hai.
  Right click menu mein Open, Effects on/off aur Exit hai.
  "Background Mode" tick ho tab hi X dabane par tray mein rehti
  hai; warna X se asal band ho jati hai.
- Settings mein saaf toggles hain: "Start with Windows",
  "Start Minimized", "Minimize to Tray" aur "Background Mode" —
  sab default OFF hain, jo chahiye sirf usi par tick lagayen.

## Pehle sachhai — abhi kya test baaki hai

- **Motherboard RGB + ARGB headers:** controller pehchana gaya hai
  (probe verify), lekin rang asal mein badal kar aankh se confirm
  karna abhi baaki hai. Light jaane ki wajah se PC band tha; light
  aane ke baad ye test aap ke saamne hoga.
- **RAM:** abhi control nahi hoti. List mein RAM dikhegi lekin us ka
  toggle band (disabled) hoga, saath "test baaki" likha hoga. Jab tak
  aap khud na kahen, RAM par koi test nahi hoga.
- **Keyboard:** abhi support nahi hai. List mein "UNSUPPORTED" note ke
  saath dikhega, usay koi command nahi jata.
- **Mouse:** pehchana jata hai aur us ki setting parhi ja sakti hai,
  lekin rang likhna abhi band hai — "write test baaki" likha aayega.
  Ye test bhi aap ke saamne hoga, us ke baad hi mouse control khulega.
- **Installer:** installer script tayyar hai, lekin asal installer
  file PC par light aane ke baad banegi aur Defender scan bhi tabhi
  hoga. Tab tak install ka tareeqa neeche likha hai, lekin file abhi
  bani nahi hai.

## Install karna

1. `NRGB-Setup.exe` par double click karen.
2. Setup aap ke apne user folder mein install karega
   (`%LOCALAPPDATA%\Programs\NRGB`) — admin password nahi maangega.
3. Ek option aayega: **"Windows ke saath khud start ho"** — ye
   optional hai, default band hai. Chahen to tick karen, na chahen to
   rehne den. Baad mein bhi badla ja sakta hai.
4. Finish par Start menu mein **N/RGB** ka shortcut ban jayega.

Setup koi doosri RGB app (Armoury Crate, MSI Center waghera) band,
disable ya uninstall nahi karta. Koi driver ya admin service bhi
install nahi hoti — RAM/SMBus wala koi driver bilkul nahi.

Portable version chahen to `portable/README.txt` dekhen — wo install
kiye baghair folder se chalta hai.

## Pehli dafa chalana

1. Start menu se **N/RGB** kholen.
2. Left side **Devices** card mein aap ke devices generic naamon se
   dikhenge: Motherboard, ARGB Header 1, ARGB Header 2, ... Mouse,
   Keyboard, RAM. (Model ke asal naam screen par nahi aate.)
3. ARGB headers utne hi dikhenge jitne asal mein detect hon. Agar
   header detect na ho to saaf likha aayega "ARGB headers detect nahi
   ho sake" — andazay se ginati nahi dikhayi jati.
4. Upar status bar mein "All Systems OK", selected devices ki ginati
   (masalan 1 / 6) aur profile ka naam (Default) dikhega.

Ek baat samajh len: ARGB header mein fan ya strip laga hai ya nahi,
ye software detect nahi kar sakta — ARGB ki data line ek-tarfa hoti
hai. Is liye header ke saath "detect nahi ho saka" likha aata hai.
Kis header par kya laga hai, ye ek ek header ka rang badal kar aap
khud confirm karenge (light aane ke baad walay test mein).

## Device select / deselect karna

Har device ke saamne ek toggle (tick) hai. Yehi is app ka asal kaam hai:

- **Select (tick ON):** device N/RGB ke control mein aa jata hai.
  Rang/effect sirf selected devices par lagta hai.
- **Deselect (tick OFF):** us device ko commands foran band ho jate
  hain, control chhod diya jata hai, aur jahan mumkin ho wahan purani
  ya default lighting wapas aa jati hai. Deselect ka matlab light
  band karna nahi hai. Agar purani lighting wapas laana mumkin na ho
  to app saaf warning dikhayegi.
- **Select All / Deselect All** se saaray devices ek saath on/off ho
  sakte hain. Jo device select ho hi nahi sakta (RAM, keyboard,
  mouse — test baaki), wo skip ho jayega aur wajah likhi aayegi;
  baaki devices rukenge nahi.

Jo device is waqt laga hi nahi, us ka tick yaad rehta hai — wapas
lagne par selection khud recover ho jati hai, agar koi conflict na ho.

## Rang aur effect badalna

1. Pehle wo device select karen jis ka rang badalna hai.
2. Right side **Lighting Control** card mein effect chunen:
   Off, Static, Breathing, Flashing, Spectrum Cycle, Rainbow,
   Spectrum Breathing, Chase Fade, Spectrum Chase Fade, Chase,
   Spectrum Chase, Wave, Chase Rainbow Pulse, Random Flicker, Music.
   Ye motherboard controller ke apne hardware modes hain, is liye
   background mein CPU/RAM nahi lagta.
3. Rang chunen, **Brightness** aur **Speed** slider se set karen.
4. Sirf selected device/header badlega — baaki waisay ke waisay rahenge.

Note: jo effect asal hardware par abhi test nahi hua, us ke saath
"test baaki" likha aayega. Music mode ko audio feed aam tor par
Armoury Crate deta tha; akele mode lagane se shayad kuch na ho — test
mein pata chalega, aur jo effect glitch karega wo hata diya jayega.
"Default wapas" se lighting Aura default rainbow par wapas chali
jati hai.

## Profile

Upar profile ka naam dikhta hai (abhi **Default**). Aap ki selection —
konsa device tick hai, konsa nahi — profile mein save ho jati hai, taake
app dobara khulne par wohi halat wapas mile. Jo device profile mein
select tha lekin ab laga nahi, wo pending rehta hai; app jhooti
"active" halat nahi dikhati. RAM, keyboard ya unknown device profile
se bhi select nahi hote — pabandi har raastay par hai.

## Safe mode — jab koi doosri app device use kar rahi ho

Agar koi doosri RGB app (masalan MSI Center / Mystic Light) usi device
ko control kar rahi ho, ya ye pata na chale ke device kis ke control
mein hai, to N/RGB us device ke liye **SAFE MODE** mein chala jata hai:

- Us device ko likhna band ho jata hai, control chhod diya jata hai.
- Screen par SAFE MODE panel aata hai: wajah, "N/RGB control:
  Released", aur **Check Again** button.
- Baaki devices aam tor par chalte rehte hain — poori app band nahi hoti.
- N/RGB doosri app ko kabhi khud band, disable ya uninstall nahi karta.
  Sirf MSI Center ka chal raha hona conflict nahi hai; conflict tab hai
  jab wo asal mein usi device ko control kar raha ho.

Conflict khatam ho jaye to **Check Again** dabayen. Safe mode khatam ho
jayega, lekin device deselected hi rahega — aap khud dobara select
karenge. App khud chupke se control wapas nahi leti.

## Uninstall karna

1. Windows **Settings → Apps → Installed apps** mein **N/RGB** chunen,
   **Uninstall** dabayen. (Ya Start menu mein N/RGB ke saath wala
   uninstall shortcut use karen.)
2. Uninstaller app ki files aur shortcut hata dega. Agar install ke
   waqt "Windows ke saath start" wala option tick kiya tha, wo entry
   bhi hat jayegi.
3. Uninstall kisi doosri RGB app ya driver ko haath nahi lagata.

## Masla ho to kya karen

- **Device list mein nahi dikh raha:** device ki USB cable/connection
  check karen, phir app band karke dobara kholen. Unknown device ko
  app kabhi command nahi bhejti — ye hifazat hai, bug nahi.
- **ARGB headers detect nahi ho sake:** motherboard ka RGB controller
  jawab nahi de raha. PC restart karke dekhen. Agar Armoury Crate ya
  koi Aura service device pakde hue hai to usay khud band karke phir
  N/RGB kholen (N/RGB usay khud band nahi karega).
- **SAFE MODE aa gaya:** upar wala hissa parhen — doosri app ka
  control khatam karke **Check Again** dabayen, phir device khud
  select karen.
- **Rang nahi badla:** pehle check karen device select (tick ON) hai
  aur halat "CONTROL ACTIVE" hai. "RGB ON" sirf asal control par
  dikhta hai. Phir bhi na badle to ye hardware test wala masla ho
  sakta hai — note kar len konsa device/effect tha, Noor ko batayen.
- **RAM / keyboard / mouse ka toggle band hai:** ye kharabi nahi —
  RAM test aap ke kehne par hoga, keyboard abhi unsupported hai,
  mouse ka write test baaki hai.
- **App khul hi nahi rahi:** PC restart karke dekhen. Phir bhi na
  khule to uninstall karke dobara install karen. Profile/selection
  ki file kharab ho jaye to app purani sahi copy se khud recover
  karne ki koshish karti hai.

## Aakhri baat

Ye version 0.4.0 hai — bunyaad, device pehchan, select/deselect aur
UI tayyar hain aur unit tests pass hain, lekin asal hardware par rang
badalne ka visual test light aane ke baad aap ke saamne hoga. Us test
ke baghair koi device "fully supported" nahi kaha jayega.
