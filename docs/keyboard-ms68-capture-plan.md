# Bloody MS68 (1956:BA11) — protocol capture plan

Status: **UNSUPPORTED**. Bloody's RGB protocol is not documented, and the
MS68 was not found in OpenRGB's supported list. Until the protocol is
understood from an actual capture, no command is to be sent to the
keyboard and no false support claim is to be made. The keyboard will keep
running on its Fn preset effects.

## Path to a solution (in Musa01's presence, after power returns)
1. With Musa01's permission, install the official Bloody KeyDominator
   software (only for the capture; the option to uninstall afterwards is
   Musa01's).
2. While running a USB traffic capture (Wireshark + USBPcap, or an HID
   report logger on Windows), perform each action one by one in
   KeyDominator:
   - change the static colour (red, green, and blue separately),
   - decrease/increase brightness,
   - turn on one preset effect,
   - turn lighting off.
3. Save each action's HID output/feature reports to a separate file and
   read the differences: report ID, command byte, position of the colour
   bytes, whether there is a checksum, and whether the data is per-key
   or zone data.
4. Send the understood packet once from the app's own driver, and Musa01
   confirms with his own eyes that the colour actually changed. Only then
   will the status become PARTIALLY SUPPORTED and the database be updated.
5. If the protocol cannot be understood from the capture, the keyboard
   will remain UNSUPPORTED and the reason will be written clearly in the
   report. A packet must never be sent on a guess — an incorrect packet
   could corrupt the keyboard's profile/macro memory.

## Honest time estimate
It could take half a day or more, and the outcome is not certain. That is
why this work is scheduled after the first version (motherboard + fans +
mouse).
