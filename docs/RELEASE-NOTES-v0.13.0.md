# N/RGB v0.13.0 — Universal RGB RAM support (detection stage)

- New modular RGB RAM backends for G.SKILL, CORSAIR, Kingston,
  ADATA, TEAMGROUP, Crucial, GeIL, Patriot, KLEVV and an extensible
  Other backend.
- Real RAM detection on Windows via SMBIOS Type 17 records:
  per-DIMM locator, manufacturer, part number, capacity and RGB
  capability from part-number evidence. Unknown modules are never
  declared compatible; plain modules are not assumed to have LEDs.
- RAM rows on the dashboard with honest status (COMPATIBLE /
  DETECTED ONLY / UNSUPPORTED). No brand is VERIFIED: no physical
  RAM test has been done.
- Safety gate: no SMBus/I2C register write exists in this build.
  Every physical RAM apply is refused with a clear reason until a
  protocol is verified and physically tested. Simulated applies in
  tests are labelled simulated.
- CORSAIR is COMPATIBLE through the official iCUE SDK path, which
  requires iCUE running; the SDK is not bundled.
- Motherboard support unchanged: currently works with ASUS
  motherboards only; support for other motherboards is coming soon.
- New RAM test suite; all suites pass. See
  docs/RAM-COMPATIBILITY-MATRIX.md.
