# N/RGB P4+P8+P9 independent verification (2026-12-12)

Scope: PC test nahi, koi rang command nahi, code change nahi. Linux Release build
(/tmp/nrgb-p489-build), ctest, render tool copy (output verification/render/),
benchmark_core 3 runs. Asal Windows screenshot/idle CPU-RAM = UNVERIFIED.

## Build + tests
- VERIFIED: clean cmake Release configure+build exit 0 (p489-build.log).
  Note: pehle stale /tmp/nrgb-verify-build reuse par link fail hua tha
  (atomicWriteFile 4-arg undefined) — woh purana build dir tha; saaf naye
  dir mein build pass. Source defect sabit nahi hua.
- VERIFIED: ctest 10/10 passed, 0 failed, 1.00s (p489-ctest.log).
- VERIFIED checks: urgb 28, stage3 40, stage2 44, nrgb 74, stage456 155,
  stage678 116, safety 59, tray 34, hardening 113, simulation 29
  = kul 692 checks, 0 FAIL (p489-pass-counts.log).

## P4 Safe Mode
Core (simulation/code):
- VERIFIED: MSI Center/Mystic Light/Armoury Crate catalogue mein hain
  (conflict.cpp:24-33, ownership.cpp:86-87); sirf chal raha hona conflict
  nahi (VendorAppRunningOnly, selection.cpp:431-436, tests nrgb/stage456).
- VERIFIED: verified vendor-owned / exclusive-access / unknown ownership
  -> device SAFE MODE, queued cancel, desired=false, ownership release,
  restore write bhi nahi (selection.cpp:388-424, 441-447; test_nrgb 74 pass).
- VERIFIED: unknown ownership par write nahi — mayWrite conflict par false
  (ownership.cpp:65-69), applyEffect safe mode mein refuse (selection.cpp:551-556).
- VERIFIED: vendor app terminate ka koi raasta nahi — TerminateProcess/
  taskkill/Stop-Process/ControlService/DeleteService grep = NONE
  (p489-code-audit-grep.log).
- VERIFIED (core): Check Again sirf VerifiedFree par safe mode kholta hai,
  device deselected rehta hai, explicit select lazmi (selection.cpp:450-498);
  galti/trip wala band Check Again se nahi khulta, user reset lazmi.
- VERIFIED (core): HID timeout — overlapped IO, WAIT_TIMEOUT par CancelIoEx
  sirf usi operation par, read timeout error nahi (hid_transport_win.cpp:104-137);
  motherboard timeout -> control halt + safe mode, mouse bounded retry
  (test_safety 59 pass). Asal HID hardware par UNVERIFIED.
- VERIFIED (core): disconnect par ownership release; safe-mode device
  reconnect par auto-recover nahi (test_nrgb:193-214, hardening:596-614).
- NOTE/FAILED (rule sakhti se): aam disconnect (bina safe mode) par desired
  tick yaad rehta hai aur reconnect par ownership khud wapas mil jati hai
  (selection.cpp:123-129) — ye design feature hai (stage3 doc), lekin
  "auto-resume bilkul nahi, har dafa explicit select" wali sakht paribhasha
  par ye auto-resume hai. Safe-mode/conflict ke baad auto-resume nahi hai.
- VERIFIED (core): restart restore plan — ownership unknown/vendor par
  apply skip, MSI sirf chal raha ho to apply allowed, autoProfileLoading
  off ho to apply nahi (test_stage678:196-303). Win32 app restart par
  kuch pre-ticked nahi, profile look restore hota hai, command nahi jata
  (win32_main.cpp:626-641, 744-782).
- FAILED (shipped Win32 wiring): win32_main.cpp assessOwnership/
  ConflictManager/evidenceFromFacts kabhi call nahi karta — MSI Center/
  Mystic Light/Armoury Crate ki asal process/conflict detection shipped
  app mein wired nahi hai. Sirf core simulation mein hai.
- FAILED (shipped Win32 wiring): UI Check Again hamesha
  OwnershipEvidence::UnknownOwnership bhejta hai (win32_main.cpp:664-665),
  is liye safe mode UI se kabhi clear nahi hoga, conflict khatam honay par
  bhi nahi. Reset bhi UnknownOwnership bhejta hai (2381-2382); conflict
  record ho to core reset refuse karega. Recovery raasta shipped app mein
  band gali hai jab tak verified-free evidence wired na ho.
- UNVERIFIED: asal Windows par MSI/Armoury ke saath live conflict, asal
  exclusive-access error, asal disconnect/reconnect — PC test mana tha.

## P8 UI/UX
- VERIFIED: render tool dobara chalaya (copy, output verification/render/),
  8/8 tasveerein ~/workspace/your_files/nrgb-layout/ se byte-identical
  (dashboard 1600x1025 sha256 08eeb53323c7..., small 880x564, baaki 1280x820;
  p8-render.log).
- VERIFIED (render read-back): dashboard par koi overlap/clipping nahi;
  6 rows (Motherboard, ARGB Header 1-3 LED stepper 60, Keyboard
  UNSUPPORTED toggle off, Mouse DETECTED ONLY toggle off), Select all
  "selectable only", 4 of 6 selected, Profile Default, effect Rainbow,
  colour bar + #8000FF + selected colour, Brightness 100%, Speed 50%,
  Applies-to 4 chips, Check again button. RAM screen par nahi hai.
- VERIFIED (render read-back): Effects (16), Profiles, Settings (7 toggles,
  logging, polling 2000ms, log), Logs pages par overlap nahi
  (verification/render/contact-sheet.png).
- VERIFIED (code): Win32 UI mein device toggle, Select All (sirf
  toggleEnabled rows, win32_main.cpp:2038-2100), colour hue bar, effect
  picker (driver table se, fake effect nahi), profiles (Save/New/Rename/
  Delete/Import/Export/Set default), settings 7 toggles default OFF
  (startup walay), activity log Settings mein + nrgb.log (200 entries cap),
  safe-mode par toggles disabled + status/toast, RAM row kabhi screen par
  nahi (win32_main.cpp:853, embedded DB mein RAM absent:468).
- VERIFIED (code): DPI/responsive — 1280x820 design canvas uniform scale
  (stretch nahi), min client 880x564 @96DPI, GetDpiForWindow,
  WM_DPICHANGED, per-monitor DPI awareness, WM_SIZING aspect lock
  (win32_main.cpp:2596-2673, 2903-2970, 3332-3345).
- UNVERIFIED: asal Windows screenshot, asal font rendering/overlap,
  hover/animation smoothness, DPI badal kar asal behaviour — render
  tasveer Python mock hai (hardcoded 6 devices/4 selected/60 LED),
  shipped Win32 paint ka saboot nahi.
- NOTE: render ke Effects/Profiles/Compatibility/Logs alag pages hain;
  shipped Win32 mein sirf Home/Settings/About hain, effects/profiles
  panels hain, logs Settings ke andar hain — render aur asal UI ki
  page structure mukhtalif hai.

## P9 Performance (measured, Linux shared VM, AMD EPYC 9D25, nproc=4)
benchmark_core -O2, 3 runs, har effect 5000 frames (p9-benchmark-runs.log):
- VERIFIED frame ms/frame range (3 runs): 120 LED rainbow 0.0946-0.1150,
  meteor 0.0616-0.0993, wave 0.0597-0.0861, custom 0.0003-0.0008;
  360 LED rainbow 0.1207-0.2778, meteor 0.0851-0.2213, wave 0.1138-0.3157,
  custom 0.0004-0.0026. Shared CPU ki wajah se variance zyada hai.
- VERIFIED database load: 10.430 / 30.031 / 44.679 ms avg (20 iterations,
  4 verified + 494 identification records, file 484172 bytes).
- VERIFIED profile save (20 devices, atomic+fsync): 0.306-2.120 ms avg;
  load: 0.074-0.319 ms avg (50 iterations).
- VERIFIED RSS: start 3488-3648 kB; database load ke baad 7992-8220 kB.
  sizeof DeviceRecord=408, SafetySupervisor=120, SelectionManager=312,
  EffectsEngine=72 bytes.
- UNVERIFIED: asal Windows idle CPU/RAM, Win32 paint/frame time, HID
  write latency — PC test mana tha; Linux numbers Windows ke saboot nahi.
- NOTE: benchmark_core CMake target nahi hai, haath se g++ se build hota
  hai (file header mein command likhi hai).

## Evidence
verification/p489-cmake-configure.log, p489-build.log, p489-ctest.log,
p489-pass-counts.log, p489-test-counts.log, p489-code-audit-grep.log,
p8-render.log, verification/render/*.png, p9-benchmark-runs.log
