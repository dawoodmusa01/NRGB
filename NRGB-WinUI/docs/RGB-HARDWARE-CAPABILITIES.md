# NRGB RGB Hardware Capabilities & Zero-Write Policy

- **Zero-Write States**: `PENDING CAPTURE`, `DETECTED ONLY`, `UNSUPPORTED`, `NOT VERIFIED`, and `BLOCKED` enforce zero hardware writes.
- **Experimental Gate**: `EXPERIMENTAL` requires explicit owner approval (`owner_experimental_approved = true`).
- **ASUS TUF GAMING B850M-E WIFI**: Read-only discovery defaults to `PENDING CAPTURE` (`write_supported = false`) until the physical Aura controller, protocol, and zones are verified on Windows 10/11 x64 (`NOT VERIFIED`).
- **Memory Modules**: Detecting RAM modules (Corsair, G.SKILL, Kingston, TeamGroup) never implies RGB write capability.

## V2.0 Consolidation
- Zero-write enforcement and ASUS TUF GAMING B850M-E WIFI `PENDING CAPTURE` guard preserved (`NOT VERIFIED` on physical hardware).
