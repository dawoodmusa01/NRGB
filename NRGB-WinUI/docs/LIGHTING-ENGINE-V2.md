# NRGB V1.3 — Advanced Lighting Engine Architecture

GPL-3.0 · © Dawood Musa  
Updated: 15 December 2026

## 1. Preservation of V1.1 Core Registry
- `Models/EffectRegistry.cs` retains the exact 12 V1.1 core effects (`RainbowWave` through `Ocean`) and canonical backend names without altering any V1.1 serialization or IPC contract.
- `Models/LightingEngineV2.cs` layers Phase 2 / V1.3 capabilities on top of `EffectRegistry` and `AppState`.

## 2. Extended Effect Catalog (`ExtendedEffectCatalog`)
- Wraps all 12 core `EffectRegistry` effects alongside the 7 Phase 2 extended effects:
  - `Colour Wave` (`colour-wave`, gradient stops, speed + direction)
  - `Colour Chase` (`colour-chase`, picked colour, speed + direction)
  - `Gradient Flow` (`gradient-flow`, gradient stops, speed + direction)
  - `Pulse` (`pulse`, picked colour, speed)
  - `Strobe` (`strobe`, picked colour, speed)
  - `Reactive` (`reactive`, picked colour, speed)
  - `Colour Transition` (`colour-transition`, gradient stops, speed)
- **Strict Capability Gating**: `ExtendedEffectCatalog.BuildCatalog(DetectResult?)` marks an effect `SupportedByEngine = true` only when the Neuro Engine reports that exact effect name in `DetectResult.Effects`. Unsupported effects remain preview-only and cannot be sent to hardware.

## 3. Multi-Zone & Custom Effect Support
- **`ZoneLightingConfig`**: Allows per-zone overrides (`ZoneId`, `FollowsMaster`, `Effect`, `Color`, `Brightness`, `Speed`, `Direction`) with strict `Validate()` bounds (`#RRGGBB`, `0..100` brightness/speed) stored in `AppState.ZoneConfigs`.
- **`EffectDirection`**: `Forward` / `Reverse` tracked in `AppState.Direction` and per-zone configurations.
- **`CustomEffectDefinition`**: User-defined custom gradient/animation descriptor (`Name`, 2–8 `#RRGGBB` `Stops`, `Speed`, `Direction`) validated strictly before preview or apply.
- **Lightweight Execution**: Zero background redraw timers or polling loops are added in services; live preview updates remain event-driven on user interaction.
