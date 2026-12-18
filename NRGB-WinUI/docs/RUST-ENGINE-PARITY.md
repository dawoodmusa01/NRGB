# N/RGB Neuro Engine — C++ / C# to Rust Parity Matrix

> **Rule:** Never run two competing hardware-write paths. The C++ engine (`backend/neuro-engine.exe`) remains the **sole active hardware writer** until Windows parity and fan tests pass against `nrg-backend`.

## Responsibility Matrix

| Responsibility | C++ Engine (Current Active) | WinUI C# App | Rust Engine (`crates/nrg-backend`, Staged) | Status |
|---|---|---|---|---|
| Line-JSON stdin/stdout protocol | `app/backend_main.cpp:2893` | `Services/NeuroEngineClient.cs` | `src/main.rs` + `src/protocol.rs` (stdout = JSON only) | Staged |
| `detect` reply & effect list (23 effects) | `src/app_session.cpp` | `Models/EffectRegistry.cs` | `src/protocol.rs` + `ALL_EFFECTS` | Staged |
| Calibrated swatches (`#FFA500`, `#FFEA00`) | `src/streaming.cpp` | `Models/AppState.cs` | `src/effects.rs` (`CALIBRATED_SWATCHES`) | Staged |
| Per-LED frame math (all 23 effects) | `src/streaming.cpp` | `Models/ColourEngine.cs` | `src/effects.rs` (`render_frame`) | Staged |
| Safety gates (MB verified, RAM/GPU blocked, Bloody/Glorious zero-write) | `src/safety.cpp` / `src/app_session.cpp` | `Services/SafetyGate.cs` | `src/safety.rs` (`check_channel_write`) | Staged |
| Profile save/load/list | `src/backend_profiles.cpp` | `Services/ProfileDocumentStore.cs` + `Controls/ProfileBarControl.xaml.cs` | `src/protocol.rs` (in-memory staged) | Partial (disk persistence still C#) |
| Diagnostics (`getStatus`, `getCapabilities`, `getConflicts`, `releaseOwnership`) | `app/backend_main.cpp` | `Services/NeuroEngineClient.cs` | `src/protocol.rs` | Staged |
| Live USB HID writes (`0x0B05:0x19AF`) | `src/board_lighting_driver.cpp` | None | **Not enabled** (`hardwareWriteActive: false`) | C++ owned |

## Cutover Rule

1. Build & run `cargo test -p nrg-backend` on Windows (not run in Linux sandbox — no Rust toolchain installed).
2. Run side-by-side frame parity comparing `renderStreamFrameInto` (C++) vs `render_frame` (Rust) for all 23 effects at fixed phase/speed/brightness.
3. Only after 100% parity + owner fan hardware verification, wire USB HID output into `nrg-backend` and retire the C++ writer in a single switch (never both active simultaneously).
