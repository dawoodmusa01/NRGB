# Stage 3 — Device Selection System

## Halat ka model (ambiguous state nahi)
Har device ki do saaf halatein hain:
- **desired (tick ON/OFF)** — user ne select kiya hai; profile mein save hota hai.
- **active** — ownership asal mein hamare paas hai; sirf tab commands jate hain
  aur device global sync mein shamil hota hai.

Disconnect par active foran band, desired yaad rehta hai. Wapas lagne par
ownership khud recover ho jati hai (conflict na ho to). Profile restore par
jo device laga hi nahi wo **pending** rehta hai — jhooti active halat kabhi nahi.

## Select
- Sirf verified, command-allowed status wale device select hote hain.
- Select par exclusive ownership, configuration available, global sync shamil.
- RAM select hamesha disabled hai jab tak Dawood khud na kahe — ye gate
  category/connection par hai, status badalne se nahi khulta.
- Mouse (write test baaki), keyboard (unsupported) aur unknown hardware
  select nahi hote; wajah saaf alfaz mein milti hai.

## Deselect
1. Commands pehle band, ownership release.
2. Previous/firmware-default lighting restore jahan supported ho.
3. Restore supported na ho ya fail ho jaye to saaf warning; lighting
   jaisi hai waisi rehti hai — bila wajah off nahi, reset/firmware erase kabhi nahi.
4. Manufacturer software mein dakhal nahi; vendor app band karne ka raasta
   code mein hai hi nahi.

## Bulk aur category
Select All / Deselect All aur category select/deselect har device ka
natija alag batate hain: changed, refused (wajah ke saath), warnings.
Ek device refuse ho to baaki nahi rukte.

## UI naam aur headers (Dawood ki hidayat, 2026-12-12)
- UI mein specific model naam kabhi nahi: sirf **Motherboard, Mouse, RAM,
  Keyboard, ARGB Header 1...** Asal model naam sirf database/logs mein.
- ARGB headers utne hi jitne asal mein detect hon: 1 detect to UI mein 1,
  4 detect to 4. Detect na hon to ek bhi header nahi, sirf saaf line
  "ARGB headers detect nahi ho sake". Fixed ginati kabhi nahi dikhti.
- Header mein fan laga hai ya nahi, ye electrically detect nahi hota;
  halat "detect nahi ho saka" hi likhi jati hai, andaza nahi.

## Layout-ready structure
`ui_model.hpp/.cpp` layout se alag view-model hai (cards, zones, halat,
wajah). Dawood ka layout aane par sirf presentation badlegi; selection aur
hardware logic nahi chhedegi.
