# NRGB V1.6 — Driver Source & Catalog Architecture

GPL-3.0 · © Dawood Musa  
Updated: 15 December 2026

## 1. Providers (`IDriverSourceProvider`)
- **`MicrosoftDriverDiscoveryProvider`**: Queries Windows Update / Microsoft Update Catalog (`https://www.catalog.update.microsoft.com/`) with honest manual lookup fallback when offline or COM APIs are unavailable.
- **`OfficialOemSourceProvider`**: Covers ASUS, MSI, GIGABYTE, ASRock, Intel, AMD, NVIDIA, Realtek, Qualcomm, MediaTek, Broadcom, Corsair, G.SKILL, Kingston, and TeamGroup using official HTTPS support portals only.

## 2. Metadata-First Catalog (`DriverCatalogService`)
- `DriverCatalogSnapshot` tracks `SchemaVersion`, `CatalogSequence`, `PublishedUtc`, `ExpiresUtc`, and `CatalogSignature`.
- Rollback protection (`TryApplyRemoteCatalog`) rejects older `CatalogSequence` values, unsigned remote catalogs, and non-official URLs.
- Built-in metadata remains available offline when remote catalogs are unreachable.
