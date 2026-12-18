# Stage 1 expanded modules (clean-room)

GPL-3.0 - Copyright Dawood Musa.

Everything below is our own design and code, informed only by the
mechanisms our static analysis established (plugin lifecycle,
canvas/layout, component mapping, effects, macros, profiles,
catalogue categories). No other product's code, assets, names,
protocol bytes, packet layouts or register maps are used. The
design, preview and keyboard sections are unchanged; this is
backend model code only.

## Added

- **Device plugin model** (`Models/DevicePlugin.cs`): identity
  (name, brand, category, VID/PID when reported), canvas size,
  LED positions, settings schema with validation, and
  Initialize / Render / Shutdown lifecycle. Render validates a
  frame and never writes hardware.
- **Lighting canvas** (`Models/LightingCanvas.cs`): devices as
  rectangles on one canvas, whole-canvas effect sampling,
  component LED mapping in our format, overlap/bounds refusal.
  Unknown-layout devices are never given invented positions.
- **Verified ASUS headers in the model**
  (`Services/DevicePluginCatalogue.cs`): the ASUS TUF GAMING
  B850M-E WIFI (0B05:19AF) plugin layout comes from
  engine-reported headers/channels; identity is re-checked at
  Initialize. Hardware writes still use the existing gated Apply
  path, unchanged. This remains the only VERIFIED controller.
- **Dynamic detection**: only present devices are listed; backend
  unavailable shows nothing with a plain reason; labels are
  VERIFIED / DETECTED ONLY / PENDING CAPTURE / BLOCKED /
  NOT VERIFIED. RAM and GPU are BLOCKED. Bloody MS68 and
  Glorious Model O stay PENDING CAPTURE, zero-write.
- **Device target catalogue**
  (`backend/device-target-catalogue.json`,
  `Services/DeviceTargetCatalogue.cs`): 478 identity targets
  (brand, name, category, VID/PID) from our own analysis, in our
  schema. Roadmap/detection aid only - no entry is a driver and
  matching an entry authorises nothing.
- **Component target catalogue**
  (`backend/component-target-catalogue.json`,
  `Models/ComponentLayout.cs`): 209 component identities (brand,
  name, kind, LED count, canvas size) plus our own fan-ring /
  strip-linear / panel-grid position generation.
- **Local effects model** (`Models/EffectModel.cs`): effect
  definitions with parameter schema and a pure canvas colour
  engine (static, breathing, rainbow wave, spectrum cycle,
  gradient, comet). No timer, no hardware access.
- **Macro model** (`Models/MacroModel.cs`): lighting-only
  trigger/action definitions, validation and dry-run planning.
  OS-level actions are refused by design.
- **Profile schema** (`Models/ProfileSchema.cs`): versioned,
  validated-whole profile document (effect, parameters,
  gradient, placements, device settings, macro ids) with honest
  unrestorable-placement reporting.
- **Plugin lifecycle manager**
  (`Services/PluginLifecycleManager.cs`): explicit registration,
  error-isolated initialize/render/shutdown with per-plugin
  state and refusal reasons.

## Not done, and why (NOT VERIFIED / PENDING)

- **478 device drivers**: analysis recovered identity and export
  surfaces only - no protocol semantics, packet formats or
  runtime transport traces. Writing drivers from that would be
  guessing at hardware. Entries stay DETECTED ONLY /
  PENDING CAPTURE / BLOCKED until per-device capture on real
  hardware.
- **Bloody MS68**: no device plugin for it exists in the
  analysed set at all. PENDING CAPTURE, zero-write.
- **Server/marketplace effects, accounts, paid tiers**: no data
  and out of scope for a local open-source controller.
- **Effect scheduler / frame timing / audio or network sync**:
  no runtime behaviour was observed. The colour engine is pure;
  timing stays with the existing Apply path until measured.
- **Macro trigger runtime** (watching apps, audio, keys, idle):
  not observed and not implemented. Manual/profile/effect/layout
  triggers can be planned; the rest are labelled NOT VERIFIED.
- **Profile persistence wiring**: schema and validation exist;
  save/load UI wiring is a later stage so the design stays
  untouched here.
- **Background service**: service/background behaviour was not
  observed in analysis. Lifecycle is in-process only; no service
  is claimed or started.
- **Direct HID access from the UI**: the Neuro Engine owns
  device I/O and the verified ASUS path is unchanged. A second
  HID path would bypass the safety gates.
- **LCD screens, playlists, input injection**: named in macro
  analysis only; no data to build them honestly, and input
  injection is refused by design.
