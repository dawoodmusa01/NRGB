# NRGB Rust Manufacturer Adapters (`nrg-rgb-engine::adapters`)

| Brand | Adapter ID | Transport / API | Write Policy | Verification |
|---|---|---|---|---|
| ASUS | `asus-aura` | Official ASUS Aura SDK / documented USB HID `VID_0B05` | Zero-write until controller verified | `NOT VERIFIED` on physical B850M-E WIFI |
| MSI | `msi-vendor-lighting` | Official MSI Vendor Lighting SDK | Gated behind verified SDK session | `NOT VERIFIED` |
| GIGABYTE | `gigabyte-vendor-lighting` | Official GIGABYTE Vendor Lighting SDK | Gated behind verified SDK/controller | `NOT VERIFIED` |
| ASRock | `asrock-vendor-lighting` | Official ASRock Vendor Lighting SDK | Gated behind verified SDK/controller | `NOT VERIFIED` |
| Corsair | `corsair-vendor-lighting` | Official Corsair Vendor Lighting SDK | Gated behind verified SDK; RAM SPD untouched | `NOT VERIFIED` |
| G.SKILL | `gskill-trident` | Read-only module detection | Zero-write (`DETECTED ONLY`) | `NOT VERIFIED` |
| Kingston | `kingston-fury` | Read-only module detection | Zero-write (`DETECTED ONLY`) | `NOT VERIFIED` |
| TeamGroup | `teamgroup-tforce` | Read-only module detection | Zero-write (`DETECTED ONLY`) | `NOT VERIFIED` |
