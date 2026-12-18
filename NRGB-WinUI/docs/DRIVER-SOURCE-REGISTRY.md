# NRGB V1.5 — Official Driver Source Registry

GPL-3.0 · © Dawood Musa  
Updated: 15 December 2026

## 1. Source Policy
`DriverSourceRegistry` (`Models/DriverCenter.cs`) uses official manufacturer HTTPS domains only (`asus.com`, `rog.asus.com`, `msi.com`, `gigabyte.com`, `asrock.com`, `corsair.com`, `gskill.com`, `kingston.com`, `teamgroupinc.com`, `intel.com`, `amd.com`, `nvidia.com`).
- Unofficial driver-download websites and third-party driver updater utilities are never used or advertised.
- Package versions and release dates are never fabricated; when a source or package version cannot be independently verified, the UI displays `SOURCE NOT VERIFIED` and `UpdateAvailable` remains `false`.

## 2. Registered Manufacturer Sources (Checked 2026-12-15)

| Manufacturer | Product Family | Official Source URL | Status |
|---|---|---|---|
| ASUS | TUF GAMING AM5 Motherboards (`TUF GAMING B850M-E WIFI`) | `https://www.asus.com/motherboards-components/motherboards/tuf-gaming/tuf-gaming-b850m-e-wifi/helpdesk_download/` | `VERIFIED` |
| AMD | AMD AM5 / AM4 Chipset & Radeon Display | `https://www.amd.com/en/support/download/drivers.html` | `VERIFIED` |
| Intel | Intel Desktop Chipset / Wi-Fi / Bluetooth | `https://www.intel.com/content/www/us/en/download-center/home.html` | `VERIFIED` |
| NVIDIA | GeForce Display Drivers (display only, GPU RGB blocked) | `https://www.nvidia.com/en-us/geforce/drivers/` | `VERIFIED` |
| MSI | MSI Motherboard Support | `https://www.msi.com/support/download` | `SOURCE NOT VERIFIED` |
| GIGABYTE | GIGABYTE Motherboard Support | `https://www.gigabyte.com/Support/Consumer/Download` | `SOURCE NOT VERIFIED` |
| ASRock | ASRock Motherboard Support | `https://www.asrock.com/support/index.asp?cat=Drivers` | `SOURCE NOT VERIFIED` |
| Corsair | Corsair RGB Controllers & Memory | `https://www.corsair.com/us/en/s/downloads` | `SOURCE NOT VERIFIED` |
| G.SKILL | G.SKILL DDR5 / DDR4 RGB Memory | `https://www.gskill.com/downloads` | `SOURCE NOT VERIFIED` |
| Kingston | Kingston FURY Memory & Peripherals | `https://www.kingston.com/en/support` | `SOURCE NOT VERIFIED` |
| TeamGroup | TeamGroup T-FORCE RGB Memory | `https://www.teamgroupinc.com/en/support/download.php` | `SOURCE NOT VERIFIED` |

## 3. V1.6 Component & Catalog Providers
- `OfficialOemSourceProvider` adds Realtek, Qualcomm, MediaTek, and Broadcom support references; `MicrosoftDriverDiscoveryProvider` provides Windows Update / Microsoft Update Catalog lookup.
