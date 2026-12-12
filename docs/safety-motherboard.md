# N/RGB Safety — Motherboard sab se pehle

Dawood ka order (2026-12-12): sab se pehle motherboard ko kuch nahi hona
chahiye. Thodi si bhi galti ho to app khud detect karke control band kar
de aur saaf bata de ke issue kya hai.

## Har command se pehle

- Poori validation: device status, ownership, conflict, effect verified
  hai ya nahi, brightness/speed/direction had mein, LED count, payload,
  voltage (5V ARGB / 12V analog mismatch ya unknown = refuse).
- Pehchan pakki hona lazmi hai: device laga hua detect ho aur bilkul ek
  verified driver usay apna kahe. Koi driver na kahe ya do driver dawa
  karein to command refuse, hardware ko haath nahi lagta.
- RAM ko kabhi command nahi jata (Dawood ke kehne tak scope se bahar).
  Blind SMBus hamesha refuse hai.
- Motherboard controller ka probe jawab (firmware + config table) sahi
  marker ke saath na aaye to pehchan pakki nahi, command nahi jata.
  Khaali channel, na-maloom LED ginati ya ajeeb channel naam par bhi
  motherboard ko packet nahi jata, andaza kabhi nahi.

## Galti ho jaye to

Koi bhi error, timeout, ajeeb jawab, conflict ya ownership ka shak aaye:

1. Us device ko commands foran band, queued writes cancel.
2. Ownership release, device SAFE MODE mein, controls disable.
3. Saaf message: issue kya hai, restoration Confirmed / Unconfirmed /
   Unsupported, aur control band hai.
4. Har issue log mein waqt (date + time) ke saath likha jata hai.

Band honay se pehle purani roshni wapas lane ki ek koshish hoti hai,
sirf jab pehchan pakki ho aur conflict ka shak na ho. Warna saaf likha
aata hai ke restoration confirm nahi hua. Lighting bila wajah off nahi
hoti, device reset ya firmware erase kabhi nahi hota.

## Motherboard par sab se sakht hifazat

Motherboard onboard RGB aur ARGB headers par lage fans/strip ek hi
controller se chalte hain, is liye motherboard-critical hain:

- Ek galti par **poori app ka control band** (CONTROL STOPPED).
- **Retry bilkul nahi**: motherboard ko sirf ek koshish, khud dobara
  koshish kabhi nahi. Queue ki baaki writes bhi cancel.
- Control sirf **user ke pakke reset** par wapas milta hai, ownership
  pakki free honay par. Check Again, reconnect ya timer se khud
  recovery kabhi nahi. Reset ke baad device deselected rehta hai, user
  khud dobara select karta hai.

Baaki devices (mouse waghera) par sirf aarzi timeout/busy par bounded
retry hoti hai; lagataar galti par sirf wohi device SAFE MODE mein jata
hai, baaki chalte rehte hain.

Bahari vendor conflict (masalan MSI Mystic Light asal mein control kar
raha ho) par sirf woh device SAFE MODE mein jata hai, poori app band
nahi hoti, aur vendor app ko kabhi band/uninstall nahi kiya jata.

## Sachhai

Ye safety logic mock unit tests se verify hai
(`cpp/tests/test_safety.cpp`). Asal motherboard/fans par rang test
light aane ke baad PC par hoga; tab tak effects "test baaki" hain.
