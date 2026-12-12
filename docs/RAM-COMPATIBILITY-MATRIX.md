# RGB RAM compatibility matrix (v0.14.0)

Detection is real: N/RGB reads SMBIOS Type 17 memory-device records
(manufacturer, part number, capacity, locator) on Windows. No admin
rights, no register access, no SMBus polling.

Control is honest: **no RAM module is VERIFIED yet** and no SMBus/I2C
register write exists in this build. RGB RAM controllers sit on the
SMBus behind chipset-specific access that needs a validated backend
(and usually a signed driver / admin service) plus a physical test.
Until then every apply is refused with a clear reason, and the RAM
toggle stays disabled with its status shown.

| Brand | Families | Status | Path / blocker |
|---|---|---|---|
| G.SKILL | Trident Z RGB, Trident Z Neo, Trident Z Royal | DETECTED ONLY | ENE-family SMBus controller identified; no verified safe SMBus write path yet |
| CORSAIR | Vengeance RGB, Vengeance RGB Pro, Dominator Platinum RGB, Dominator Titanium | COMPATIBLE | Official iCUE SDK path exists; requires iCUE running and owning the modules; SDK not bundled (licence not verified); physical test pending |
| Kingston | FURY Beast RGB, FURY Renegade RGB | DETECTED ONLY | SMBus controller identified; no verified safe write path yet |
| ADATA | XPG Spectrix RGB series | DETECTED ONLY | SMBus controller identified; no verified safe write path yet |
| TEAMGROUP | T-Force Delta RGB, supported RGB modules | DETECTED ONLY | SMBus controller identified; no verified safe write path yet |
| Crucial | RGB-equipped supported models | UNSUPPORTED | No verified control path established yet |
| GeIL | RGB memory series | DETECTED ONLY | SMBus controller identified; no verified safe write path yet |
| Patriot | Viper RGB series | DETECTED ONLY | SMBus controller identified; no verified safe write path yet |
| KLEVV | RGB-equipped supported models | UNSUPPORTED | No verified control path established yet |
| Other | Extensible modular backend | UNSUPPORTED | Backend added only with a verified protocol/SDK |

Status words: VERIFIED = physically tested (none yet);
COMPATIBLE = official SDK path established, physical test pending;
DETECTED ONLY = identified, no safe control path yet;
UNSUPPORTED = no verified control path known.

Conflicts: iCUE, Armoury Crate / Aura Sync, G.SKILL Trident Z
Lighting Control and other vendor RGB apps can own RAM lighting.
N/RGB never terminates them and never force-acquires ownership.

Motherboard support is unchanged: currently works with ASUS
motherboards only; support for other motherboards is coming soon.
