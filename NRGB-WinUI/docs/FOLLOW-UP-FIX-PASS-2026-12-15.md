# N/RGB Native — Follow-up Fix Pass (2026-12-15)

## Scope actually changed

1. Lighting Studio Reset control wording now reads **Reset adjustments**.
   Its automation name, help text and tooltip describe the exact reset
   scope: hue shift, saturation, lightness, gamma and RGB gains reset;
   base colour, gradient stops, selected effect, brightness and speed
   remain preserved. The operation remains local and sends no hardware
   write. The icon remains RotateCcw at 16px.
2. Lighting Power OFF now enters the shared `OperationQueue`, alongside
   detect, Apply, restore and profile operations. The operation rechecks
   `Applying` and `PowerBusy` after it acquires the queue, preventing a
   stale queued request from acting on a changed state.
3. Queue-full and cancelled-before-start power-off requests are surfaced
   to the user as no-write outcomes.
4. An exception/transport throw during Power OFF is treated as an
   uncertain result: state becomes Unknown, the command is not repeated,
   diagnostics are recorded, and the user is asked to detect/reconcile.
5. The Lighting Studio mock now shows the corrected Reset adjustments
   label. Mock output is illustrative and is not a Windows screenshot.

## Verification

- `PYTHONDONTWRITEBYTECODE=1 python3 -W error tests/run_tests.py`:
  **782 passed, 0 failed**.
- `python3 tools/validate.py`: **0 failures**.
- XAML well-formedness and resource/handler checks: PASS through the
  existing validation suite.
- Windows build/runtime: NOT RUN in this Linux environment.
- Actual 3D rendering: NOT IMPLEMENTED. Existing Advanced preview is a
  perspective-based 2.5D `PlaneProjection` illustration; it is not a
  true 3D model. Classic remains the default.
- Real hardware Apply/power-off: NOT VERIFIED on physical hardware.

## Remaining known work

The source still documents outstanding shell hooks and runtime checks:
single-instance acquisition at launch, window/page restore and bounds
save, tray availability check, Studio colour-input and Undo/Redo wiring,
profile operation wiring, unavailable-zone display, Windows DPI and
multi-monitor validation, accessibility runtime verification, measured
performance, and real-device testing. These have not been represented
as fixed in this pass.
