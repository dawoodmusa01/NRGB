# Stage 3 Report — Device Selection System (2026-12-12)

Dawood ki approval par Stage 3 shuru hua. Workflow ke mutabiq Stage 3
mukammal karke yahan rukna hai; Stage 4 approval ke baghair shuru nahi
hoga. Light gayi hai, PC band hai, is liye hardware test abhi nahi hua —
jo baaki hai wo neeche saaf likha hai, koi jhooti completion claim nahi.

## Kya bana
- **SelectionManager** (`cpp/include/urgb/selection.hpp`,
  `cpp/src/selection.cpp`): har device ki saaf ON/OFF halat —
  desired tick (profile mein save) aur active ownership alag alag,
  ambiguous state nahi.
  - Select: exclusive ownership, configuration available, global sync
    mein shamil, selection profile mein save.
  - Deselect: commands pehle band, ownership release, phir previous/
    firmware-default lighting restore jahan supported ho. Restore
    supported na ho ya fail ho to saaf warning; lighting bila wajah off
    nahi, device reset/firmware erase kabhi nahi, unrelated settings
    nahi chhedi jateen, manufacturer software mein dakhal nahi.
  - Select All / Deselect All, category select/deselect, individual
    select — har device ka natija alag: changed, refused wajah ke
    saath, warnings. Ek refuse ho to baaki nahi rukte.
  - Selection save aur last selection restore: jo device laga hi nahi
    wo pending rehta hai, tick yaad rehta hai, jhooti active halat nahi.
  - Automatic detection + hot-plug: har scan diff deti hai
    (appeared/disappeared). Disconnect par commands band aur ownership
    release, tick yaad; wapas lagne par ownership khud recover
    (conflict na ho to) — disconnect recovery.
  - Vendor conflict par sirf wohi device read-only, baaki chalte hain.
    MSI Center samet kisi vendor app ko terminate/disable/uninstall
    karne ka raasta code mein hai hi nahi.
- **Pabandiyan code mein, sirf UI mein nahi:**
  - RAM select hamesha disabled hai jab tak Dawood khud na kahe. Ye
    gate category/connection par hai; status badal bhi jaye to nahi
    khulta. Profile se bhi RAM select nahi hota. Koi SMBus write nahi.
  - Mouse DETECTED ONLY (write test baaki) select nahi hota, wajah
    "write test baaki hai" saaf milti hai.
  - Keyboard UNSUPPORTED select nahi hota, command kabhi nahi jata.
  - Unknown hardware select/command kabhi nahi.
- **UI naam generic (Dawood ki hidayat):** UI par sirf Motherboard,
  Mouse, RAM, Keyboard, ARGB Header 1... Specific model naam UI par
  kabhi nahi; wo sirf database/logs ke andar hain.
- **Headers detect shuda ginati par:** ARGB headers utne hi UI mein
  aate hain jitne asal mein detect hon — 1 detect to 1, 4 detect to 4.
  Detect na hon to ek bhi header nahi, sirf saaf line "ARGB headers
  detect nahi ho sake". Purani fixed 3-header fallback hata di gayi hai;
  detect na hue header ko command bhi nahi jata.
- **Layout-ready UI model** (`ui_model.hpp/.cpp`): cards/zones/halat/
  wajah wala view-model layout se alag hai. Dawood ka layout aane par
  sirf presentation badlegi, selection/hardware logic nahi chhedegi.
- Ownership manager ka ek bug theek kiya: conflict lagne par ghalat
  device deselect ho sakta tha; ab sirf wohi device read-only hota hai.
- Docs: `docs/stage3-selection.md`. Version 0.3.0.

## Tests (is machine par, asal run)
- CMake configure + build: pass (g++ 13.3, C++20, -Wall -Wextra, koi
  warning nahi).
- Stage 1 unit tests: **28/28 pass** (regression nahi).
- Stage 2 unit tests: **32/32 pass** (ek naya test: probe se pehle
  koi header nahi dikhta).
- Stage 3 unit tests: **39/39 pass** — individual select/deselect,
  global sync, deselect restore, restore unsupported/fail warning,
  RAM/mouse/keyboard/unknown refuse, RAM gate status se na khulna,
  Select All/Deselect All, category select/deselect, selection
  save/restore, profile se RAM/keyboard/unknown refuse, absent device
  pending, hot-plug recovery, disconnect release, vendor conflict
  device-level, asal database records par sirf Motherboard select,
  UI generic naam, headers 0/1/4 detect ginati.
- Mock driver sirf unit tests mein hai; ye hardware compatibility ka
  saboot nahi hai.

## Kya baaki hai (sach, claim nahi)
- Light gayi hai, PC band hai: asal hardware test nahi hua. Select/
  deselect ka asal rang/restore visual confirm, header ginati probe,
  hot-plug asal USB par, installer aur Defender scan light aane ke
  baad PC par honge.
- Qt6 UI build PC par hoga; Dawood ka layout aane par UI usi par
  transfer hogi (view-model tayyar hai).
- Mouse write test baaki hai, is liye mouse select disabled hai.
- Keyboard protocol capture baaki hai, keyboard unsupported hai.
- RAM tabhi jab Dawood khud kahe; tab tak select disabled, koi test nahi.
- Resource targets abhi claim nahi; benchmark Stage 10 mein.

## Agla stage (approval par)
Stage 4 — RGB Effects Engine: static, rainbow, breathing, wave, color
cycle, gradient, flash, strobe, pulse, meteor, reactive, temperature,
music sync, custom — har effect sirf device ke supported settings ke
saath, per-device aur synchronized, hardware-side animation preferred.

**Stage 3 yahan rukta hai. Stage 4 ki approval chahiye.**
