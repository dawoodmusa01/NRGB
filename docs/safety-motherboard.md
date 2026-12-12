# N/RGB Safety — Motherboard First

Musa01's instruction (2026-12-12): above all, nothing must happen to the motherboard. If there is even a slight error, the app must detect it itself, stop control, and clearly state what the issue is.

## Before every command

- Full validation: device status, ownership, conflict, whether the effect is verified, brightness/speed/direction within limits, LED count, payload, voltage (5V ARGB / 12V analog mismatch or unknown = refuse).
- Identification must be certain: the device must be detected as connected and exactly one verified driver must claim it. If no driver claims it or two drivers claim it, the command is refused and the hardware is not touched.
- A command never goes to RAM (out of scope until Musa01 instructs otherwise). Blind SMBus is always refused.
- If the motherboard controller's probe response (firmware + config table) does not arrive with the correct marker, identification is not certain and no command is sent. No packet is sent to the motherboard on an empty channel, an unknown LED count, or a strange channel name either; guessing is never allowed.

## If an error occurs

On any error, timeout, strange response, conflict, or doubt about ownership:

1. Commands to that device stop immediately; queued writes are cancelled.
2. Ownership is released, the device enters SAFE MODE, controls are disabled.
3. A clear message: what the issue is, restoration Confirmed / Unconfirmed / Unsupported, and that control is stopped.
4. Every issue is written to the log with its time (date + time).

Before stopping, one attempt is made to restore the previous lighting, only when identification is certain and there is no doubt about a conflict. Otherwise it is clearly stated that restoration was not confirmed. Lighting is not turned off without reason, and a device reset or firmware erase never happens.

## Strictest protection on the motherboard

Motherboard onboard RGB and the fans/strip connected to ARGB headers run from the same controller, so they are motherboard-critical:

- On a single error, **control of the entire app stops** (CONTROL STOPPED).
- **Absolutely no retry**: only one attempt to the motherboard, never an automatic second attempt. Remaining queued writes are also cancelled.
- Control is restored only on an **explicit reset by the user**, when ownership is confirmed free. Automatic recovery via Check Again, reconnect, or a timer never happens. After reset the device remains deselected; the user selects it again themselves.

For other devices (mouse, etc.), bounded retry happens only on a transient timeout/busy; on repeated errors only that device enters SAFE MODE and the rest keep running.

On an external vendor conflict (for example, MSI Mystic Light actually controlling a device), only that device enters SAFE MODE, the whole app does not stop, and the vendor app is never closed or uninstalled.

## Truthfulness

This safety logic is verified by mock unit tests (`cpp/tests/test_safety.cpp`). Colour testing on the actual motherboard/fans will happen on the PC after the light arrives; until then effects are "testing pending".
