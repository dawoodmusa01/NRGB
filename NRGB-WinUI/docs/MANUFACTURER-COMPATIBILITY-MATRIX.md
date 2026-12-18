# Universal Manufacturer Compatibility Matrix (V2.2)

Brand detection alone never grants RGB write capability. Every profile in `MANUFACTURER_CAPABILITY_PROFILES` (`nrg-hardware/src/capability_registry.rs`) tracks 7 independent verification flags:

| Manufacturer | Manufacturer ID | Model ID | Controller ID | RGB Doc'd | Protocol Verified | Read-Only Inspected | Write Verified | Unknown Model Default |
|---|---|---|---|---|---|---|---|---|
| **ASUS** | `true` | `true` (`B850M-E WIFI`) | `false` | `true` | `false` | `false` | `false` | `NOT VERIFIED` |
| **MSI** | `true` | `false` | `false` | `true` | `false` | `false` | `false` | `NOT VERIFIED` |
| **GIGABYTE** | `true` | `false` | `false` | `true` | `false` | `false` | `false` | `NOT VERIFIED` |
| **ASRock** | `true` | `false` | `false` | `true` | `false` | `false` | `false` | `NOT VERIFIED` |
| **Corsair** | `true` | `false` | `false` | `true` | `false` | `false` | `false` | `NOT VERIFIED` |
| **G.SKILL** | `true` | `false` | `false` | `true` | `false` | `false` | `false` | `DETECTED ONLY` |
| **Kingston** | `true` | `false` | `false` | `true` | `false` | `false` | `false` | `DETECTED ONLY` |
| **TeamGroup** | `true` | `false` | `false` | `true` | `false` | `false` | `false` | `DETECTED ONLY` |
