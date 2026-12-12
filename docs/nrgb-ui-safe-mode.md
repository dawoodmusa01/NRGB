# N/RGB — Minimal UI + MSI Mystic Light Safe Mode

The app name everywhere is **N/RGB**: window title, name alongside the sidebar logo, installer (`NRGB-Setup.exe`; a slash cannot be used in a file name), and documentation. The old name is not used anywhere.

## Layout (matching Musa01's photo, exactly as shown)
- Deep dark navy background, left sidebar: triangle logo + N/RGB, Home (selected in purple), Settings, About. A green Running dot at the top right.
- Top bar card: green tick, All Systems OK / RGB Controller Ready, Selected Devices (selected / total), Profile Default dropdown.
- Left card, Devices: Select All tick, each device icon + generic name + short detail (Motherboard/ARGB Header, RAM/DDR5, Keyboard/USB, Mouse/USB), purple toggle switch, status text. RGB ON is green only when control is actually CONTROL ACTIVE; otherwise the blueprint state is shown (DETECTED, SELECTED, UNSUPPORTED, SAFE MODE, etc.).
- Right card, Lighting Control: effect dropdown (Rainbow, coloured wheel), full rainbow colour bar, Brightness slider %, Speed slider %.
- No charts, analytics, decorative cards, news, or cloud.
- Only actually detected devices are shown; ARGB headers are shown in the number detected (1 if 1, 4 if 4). A specific model name is never shown in the UI.
- RAM is shown in its section but its toggle is disabled; testing is pending and will happen only at Musa01's instruction. The keyboard is UNSUPPORTED, mouse write testing is pending — status is shown truthfully, with no false claim of RGB ON.

## Device states
DETECTED, SELECTED, CONTROL ACTIVE, DESELECTED,
DEFAULT/FIRMWARE CONTROL, CONFLICT DETECTED, SAFE MODE, UNSUPPORTED,
DISCONNECTED, UNKNOWN OWNERSHIP. CONTROL ACTIVE only on an actually successful write; on tick/ownership alone, SELECTED.

## MSI Mystic Light safe mode
- MSI Center merely running is NOT proof of a conflict. A conflict is confirmed only by a verified ownership check, backend status, or exclusive-access error. If ownership cannot be determined, SAFE MODE applies for that device.
- On an actual conflict: writes to that device stop immediately, queued writes are cancelled, ownership is released, a firmware/default restoration is attempted (Confirmed / Unconfirmed / Unsupported — success is not shown if not verified), the device enters SAFE MODE — MSI CONFLICT, controls are disabled, other devices keep running, and a diagnostic log is written.
- Safe mode panel: "SAFE MODE — MSI CONFLICT", "N/RGB control: Released", "Hardware status: Ownership conflict", "RGB restoration: ...", "Check Again" button.
- Recovery: Check Again rechecks ownership; if the conflict has ended, safe mode ends but the device remains deselected, MSI settings are not overwritten, and the user selects it again themselves. Ownership is never taken back automatically, not even on reconnect.
- Never: closing the MSI Center/Mystic Light process, disabling services or startup, uninstalling/modifying MSI software, simultaneous writes, blind SMBus, repeated retry of a failed write, or shutting down the whole app over one device's conflict. These paths do not exist in the code.

## Deselect
Commands stop, pending writes are cancelled, ownership is released, firmware/default is restored where supported. Deselect never means RGB OFF.
