# N/RGB — User Manual

Version 1.0.0 · 2026-12-13 · by Musa01

This manual uses plain language. Anything that has not been tested
yet is stated clearly — there are no false claims.

## What N/RGB is

N/RGB is a lightweight Windows app for controlling the RGB lighting
on your PC, without heavy apps such as Armoury Crate or SignalRGB.
There is no account, no internet connection is required, and there
are no ads or telemetry. The app writes to a device only when you
apply something; it does not poll hardware continuously in the
background.

**Currently works with ASUS motherboards only. Support for other motherboards is coming soon.**

The app, installer and shortcuts use the **N logo** — look for the
N icon in the sidebar, on the installer, and on any shortcut.

## Window size — auto-scale

N/RGB opens large, using most of your screen, like a full app.
Drag any edge or corner to make the window bigger or smaller:
the whole interface scales with it automatically, in both
directions, keeping its shape — text and toggles never stretch
or overlap. It also stays the same physical size and sharp if
you move it to a display with different Windows scaling.

## Startup and tray (optional, off by default)

- Startup and tray behaviour are **optional**. Installing N/RGB does
  not turn anything on by itself, and the installer's startup and
  desktop-shortcut options are **unticked by default**.
- If you tick "Start with Windows" in Settings, N/RGB starts when
  the PC starts. If "Start Minimized" is also ticked, it opens
  minimized to the system tray (the small icons near the clock).
  Unticking removes the startup entry from the registry.
- The window minimizes to the tray only if "Minimize to Tray" is
  ticked; otherwise it minimizes normally.
- The tray icon dot is green while running, orange in SAFE MODE
  (control paused), and red when stopped.
- Double-click the tray icon to reopen the window. The right-click
  menu offers Open, Effects on/off, and Exit. Closing with X keeps
  the app in the tray only if "Background Mode" is ticked;
  otherwise X closes the app completely.
- Settings has clear toggles — "Start with Windows", "Start
  Minimized", "Minimize to Tray" and "Background Mode" — and **all
  of them are OFF by default**. Tick only what you want.

## The honest status — what still needs testing

Three different claims are used in this project, and they must not
be blurred: **implemented** (the code exists), **software-tested**
(unit and fake-controller simulation tests pass — that proves
software behaviour, not hardware compatibility), and
**hardware-verified** (proven on the real device and confirmed
visually, with a date).

- **Motherboard RGB + ARGB headers:** the controller has been
  identified (probe hardware-verified: firmware and 3 ARGB
  channels read from its config table). Sending colours/effects
  to it is implemented and simulation-tested, but changing
  colours on real hardware and confirming them visually is still
  pending, and no PC hardware test has been done for this build.
  Until that test is done with Musa01 present, treat applying a
  colour as an experiment, not as a proven feature.
- **RAM:** out of scope. RAM is **not shown in the device list at
  all**, is not controlled, and no RAM test will be run unless
  Musa01 explicitly asks for one.
- **Keyboard:** not supported yet. If detected, it is shown with an
  "UNSUPPORTED" note and receives no commands.
- **Mouse:** detected, and its configuration can be read, but
  writing colours is still disabled — the write test is pending.
  Mouse control opens only after that test, done with Musa01
  present.
- **Installer:** scan `NRGB-Setup.exe` with Windows Defender (or
  your antivirus) before installing.

## Installing

1. Scan `NRGB-Setup.exe` with Windows Defender (or your antivirus)
   first, then double-click it (N logo). It installs per-user into
   `%LOCALAPPDATA%\Programs\NRGB`; no administrator password is
   asked for.
2. Read the GPL-3.0 license page — it comes before any choices —
   then choose the optional extras: **Desktop shortcut** and
   **Start with Windows**. Both are optional and **off by
   default** — tick only what you want. These can be changed
   later in Settings.
3. Confirm the install folder and let setup finish. The finish page
   offers a "Launch N/RGB" tick.
4. A Start menu shortcut is created under **N-RGB**, together with
   an uninstall shortcut. A desktop shortcut is created only if you
   ticked that option.

Close N/RGB yourself before upgrading if it is running; setup will
not close it, or any other app, for you.

Setup does not close, disable or uninstall any other RGB app
(Armoury Crate, MSI Center, etc.). It installs no driver and no
admin service — in particular, no RAM/SMBus driver of any kind.

For the portable version, see `portable/README.txt` — the same
standalone build runs from a folder without installing, with no
Qt or extra DLLs. Settings are saved beside the EXE as
`nrgb-settings.json`, so keep the folder somewhere you can write
to (not Program Files).

## Keyboard shortcuts

- **Ctrl+1 / Ctrl+2 / Ctrl+3** — Home / Settings / About page.
- **F5** — Check Again: re-detects devices (read-only; it never
  sends a colour and never resumes control by itself — after a
  conflict you still select the device again yourself).
- **Ctrl+Q** — close the window (the same as the X button, so
  background mode / minimize-to-tray settings still apply).
- **Esc** — close an open effect or profile picker.

The window auto-scales: drag any edge or corner and the whole UI
scales with it, keeping its proportions, on any display scaling.

## First run

1. Open **N/RGB** from the Start menu (or the desktop shortcut, if
   you chose one). The sidebar shows the N logo next to "N/RGB".
2. The **Devices** card on the left shows **only devices that are
   actually detected**, under generic names: Motherboard, ARGB
   Header 1, ARGB Header 2, ..., Mouse, Keyboard. A device that is
   not detected is not shown, and RAM is never shown. Exact model
   names never appear on screen.
3. Exactly as many ARGB headers are shown as are actually detected.
   If no header is detected, the app says so plainly ("ARGB headers
   could not be detected") — it never shows a guessed count.
4. The status bar at the top shows "All Systems OK", the count of
   selected devices (for example 1 / 6), and the profile name
   (Default).

One thing to understand: software cannot detect whether a fan or
strip is plugged into an ARGB header — the ARGB data line is
one-way. That is why a header is labelled "could not be detected".
Which header has what plugged into it is confirmed by changing one
header's colour at a time during the hardware test.

## Selecting and deselecting devices

Every shown device has a toggle. This is the core of the app:

- **Select (toggle ON):** the device comes under N/RGB control.
  Colours and effects apply only to selected devices.
- **Deselect (toggle OFF):** commands to that device stop
  immediately, control is released, and where possible the previous
  or default lighting returns. Deselecting does not mean turning
  the light off. If the previous lighting cannot be restored, the
  app shows a clear warning.
- **Select All / Deselect All** switches all shown devices at once.
  A device that cannot be selected (keyboard, or mouse while its
  write test is pending) is skipped with the reason shown; the
  other devices are not blocked.

The toggle of a device that is currently unplugged is remembered —
when it is plugged back in, the selection recovers by itself if
there is no conflict.

## Changing colour and effect

1. Select the device whose colour you want to change.
2. In the **Lighting Control** card on the right, choose an effect:
   Off, Static, Breathing, Flashing, Spectrum Cycle, Rainbow,
   Spectrum Breathing, Chase Fade, Spectrum Chase Fade, Chase,
   Spectrum Chase, Wave, Chase Rainbow Pulse, Random Flicker, Music.
   These are the motherboard controller's own hardware modes, so
   they use no background CPU or memory.
3. Choose a colour and set **Brightness** with the slider. (A
   Speed control may be shown, but there is no verified speed
   setting for this controller yet, so speed is not claimed to
   change anything on the hardware.)
4. Only the selected device/header changes — everything else stays
   as it was.

Note: every effect above is implemented and simulation-tested but
**none is hardware-verified yet** — they are test-pending until
each one is confirmed visually on the real motherboard and fans
with Musa01 present, and any that glitches will be removed. Music
mode normally received its audio feed from Armoury Crate; on its
own it may do nothing — the hardware test will tell. "Restore
default" sends the Aura default rainbow (implemented; its result
on real hardware is part of the same pending test).

## Profiles

The profile name is shown at the top (currently **Default**). Your
selection — which devices are ticked and which are not — is saved
in the profile, so reopening the app restores the same state. A
device that was selected in the profile but is no longer plugged in
stays pending; the app never shows a false "active" state. Keyboard
and unknown devices cannot be selected through a profile either —
the restriction applies on every path. RAM is out of scope and is
not shown, so it never appears in a profile.

## Safe mode — when another app is using a device

If another RGB app (for example MSI Center / Mystic Light) is
controlling the same device, or it cannot be determined who
controls it, N/RGB enters **SAFE MODE** for that device:

- Writing to that device stops and control is released.
- A SAFE MODE panel appears: the reason, "N/RGB control:
  Released", and a **Check Again** button.
- Other devices keep working normally — the whole app does not
  shut down.
- N/RGB never closes, disables or uninstalls the other app itself.
  MSI Center merely running is not a conflict; a conflict exists
  only when it is actually controlling the same device.

Once the conflict is over, press **Check Again**. Safe mode ends,
but the device stays deselected — you select it again yourself.
The app never silently takes control back.

## Uninstalling

1. In Windows **Settings → Apps → Installed apps**, choose
   **N/RGB** and press **Uninstall**. (Or use the uninstall
   shortcut in the Start menu.)
2. The uninstaller removes the app files and shortcuts, including
   the desktop shortcut if you created one. If you ticked "Start
   with Windows" during install, that entry is removed too.
3. Your own data beside the EXE — `nrgb-settings.json`, profiles
   and logs — is **not** deleted. If such files remain, the
   install folder is left in place on purpose; delete it by hand
   if you want everything gone.
4. Uninstalling does not touch any other RGB app or driver.

## Troubleshooting

- **A device is not in the list:** only detected devices are shown,
  so check the device's USB cable/connection, then close and reopen
  the app. RAM is never shown — that is by design, not a fault.
  The app never sends commands to an unknown device; that is a
  safety feature, not a bug.
- **ARGB headers could not be detected:** the motherboard RGB
  controller is not responding. Try restarting the PC. If Armoury
  Crate or an Aura service is holding the device, close it yourself
  and then open N/RGB (N/RGB will not close it for you).
- **SAFE MODE appeared:** read the safe-mode section above — end
  the other app's control, press **Check Again**, then select the
  device yourself.
- **The colour did not change:** first check the device is selected
  (toggle ON) and its state is "CONTROL ACTIVE". "RGB ON" is shown
  only for real control. Physical colour is UNVERIFIED until the owner Apply test: colour
  sending is implemented and simulation-tested, but visual
  confirmation on real hardware is still pending, so a mode may
  not behave as expected yet. Note which device/effect it was and
  tell Musa01 — that report is exactly what the hardware test
  needs.
- **The keyboard or mouse toggle is disabled:** that is not a
  fault — the keyboard is unsupported and the mouse write test is
  pending.
- **The app will not open:** restart the PC and try again. If it
  still will not open, uninstall and reinstall. If the
  profile/selection file is corrupt, the app tries to recover from
  the previous valid copy by itself.

## Final word

This is version 1.0.0 — the final packaged build,
device detection, select/deselect and the UI are implemented, and
the unit and simulation tests pass, but the visual test of
changing colours on real hardware has not been done yet; it will
be done with Musa01 present, and no PC hardware test was done for
this build. Until that test passes, no device will be called
"fully supported".

## RGB RAM

Detected DIMMs appear on the dashboard with brand, capacity and
status. The toggle stays disabled until a verified control path
passes a physical test; the status line explains why.
