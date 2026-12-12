# N/RGB — Minimal UI Blueprint + MSI Mystic Light Safe Mode: Implementation Plan

Date: 2026-12-12. Dawood ka bheja hua layout hi approved layout hai; interface
redesign nahi hoga, unnecessary dashboard elements nahi aayenge. App ka naam
**N/RGB** hai (Dawood ki hidayat; purana naam kahin istemal nahi hoga).

## Existing project inspection (shuru karne se pehle)
- C++20 core `urgb_core`: types, device database, detection, ownership,
  driver manager (crash isolation, bounded retries), effects validation,
  AURA driver (onboard + ARGB header channels, detect shuda ginati),
  peripheral drivers (mouse read-only, keyboard unsupported), selection
  manager (Stage 3: desired/active, select/deselect, restore warning,
  hot-plug, vendor conflict device-level), layout-ready `ui_model`
  (generic naam, headers detect ginati par), config/profile atomic JSON.
- Qt6 UI abhi placeholder hai (`cpp/app/ui_main.cpp`), Qt is machine par
  nahi; UI build Dawood ke Windows PC par hoga (light gayi hai, PC band).
- Tests: Stage 1 28/28, Stage 2 32/32, Stage 3 39/39 pass thay.
- Pabandiyan barqarar: RAM test/select disabled jab tak Dawood na kahe,
  keyboard unsupported, mouse write test baaki, unknown device ko command
  kabhi nahi, MSI Center samet kisi vendor app ko band/disable/uninstall
  karne ka raasta code mein nahi, Noor SOUL/MEMORY/IDENTITY ko haath nahi.

## Plan
1. **Device states** (`device_state.hpp`): DETECTED, SELECTED,
   CONTROL ACTIVE, DESELECTED, DEFAULT/FIRMWARE CONTROL,
   CONFLICT DETECTED, SAFE MODE, UNSUPPORTED, DISCONNECTED,
   UNKNOWN OWNERSHIP. CONTROL ACTIVE sirf tab jab asal write kamyab ho
   kar control establish ho; sirf tick/ownership par SELECTED.
2. **Ownership evidence + MSI safe mode** (selection manager):
   evidence qismein — VerifiedFree, VerifiedVendorOwned,
   ExclusiveAccessConflict, UnknownOwnership, VendorAppRunningOnly.
   Sirf MSI Center chal raha hona conflict NAHI. Asal conflict ya
   unknown ownership par: us device ki writes foran band, queued writes
   cancel, ownership release, restore koshish (Confirmed / Unconfirmed /
   Unsupported sachhai se), device SAFE MODE, controls disable, baaki
   devices chalte rahen, diagnostic log. Conflict khatam honay par khud
   ownership wapas NAHI; "Check Again" ke baad bhi device deselected
   rahega, user khud dobara select karega.
3. **Write queue** (driver manager): queued applies, per-device cancel,
   shutdown par sab cancel aur nayi writes refuse (safe shutdown).
4. **N/RGB dashboard view-model** (`ui_model` extension): sidebar
   Home/Settings/About, top bar (System Status, Selected x/total,
   Active Profile), left Devices (generic naam + category, toggle,
   Select All/Deselect All, status indicator, sirf asal detected
   devices, headers detect ginati par), right Lighting Control
   (Effect dropdown, Color picker, Brightness, Speed). Safe-mode panel
   fields: "SAFE MODE — MSI CONFLICT", "N/RGB control: Released",
   "Hardware status: Ownership conflict", "RGB restoration:
   Confirmed/Unconfirmed/Unsupported", "Action: Check Again".
   Koi charts/analytics/decorative cards/news/cloud nahi.
5. **Qt UI** (`ui_main.cpp`): blueprint layout bilkul waisa hi, dashboard
   view-model se wired, detection asal transport se (na mile to khaali
   list aur saaf status, invented device kabhi nahi). Build PC par.
6. **Naam**: UI title, docs, installer naam sab jagah N/RGB. Internal
   target/file naam mein slash nahi chal sakta, wahan `nrgb` istemal hoga;
   display naam hamesha N/RGB.
7. **Tests** (`test_nrgb.cpp` — file naam internal hai, display naam
   N/RGB): MSI installed not running, running without Mystic control,
   Mystic actively controlling, exclusive-access conflict, unknown
   ownership, ek device conflict baaki active, deselect restoration
   (confirmed/unconfirmed/unsupported), disconnect/reconnect, shutdown
   during operation (queued cancel), repeated conflict/recovery,
   dashboard model (generic naam, headers ginati, selected/total,
   safe-mode panel fields), RAM/keyboard/mouse pabandiyan regression.
   Mock sirf unit test; hardware compatibility claim nahi.
8. **Report**: benefits/gains, losses/risks, what changed/planned,
   files changed, tests/results, hardware verification status,
   known limitations. Mock par completion claim nahi.
