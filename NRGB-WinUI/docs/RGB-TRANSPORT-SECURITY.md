# NRGB RGB Transport & Hardware Security

- **ReadOnlyRgbTransport**: Enforces zero hardware writes for all unverified devices.
- **MockRgbTransport**: Strictly for automated unit/integration tests (`MOCK TESTED`); never reported as physical hardware verification.
- **Forbidden Hardware Operations**: Zero arbitrary USB/HID reports, zero guessed SMBus commands, zero RAM SPD writes, zero firmware flashing, zero unverified GPU RGB writes, zero fan/pump alterations, and `AUTOMATED_DRIVER_INSTALL_ALLOWED = false`.
