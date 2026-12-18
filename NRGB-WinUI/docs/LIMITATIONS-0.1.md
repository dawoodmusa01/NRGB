# N/RGB Native 0.1 — Limitations

15 December 2026. Plain list; nothing here is dressed up.

- **Not compiled or run on Windows yet.** All verification
  so far is Linux contract/static checks. First Windows
  build, clean install, first launch and owner-PC hardware
  test are BLOCKED / NOT RUN / NOT VERIFIED.
- **Only ASUS TUF GAMING B850M-E WIFI (`0B05:19AF`) is
  VERIFIED.** Third ARGB header unverified. EXPERIMENTAL
  families need per-device owner-present tests. PENDING
  CAPTURE (MS68, Model O, others) and BLOCKED paths (RAM,
  GPU, 12V) never write.
- **Unsigned.** No code-signing certificate; installer
  foundation scripts are NOT RUN on Windows; SmartScreen
  warnings expected.
- **Cancellation limit:** a queued operation cancels with
  zero writes; a started hardware command is awaited and
  recorded, never abandoned or repeated (no request ids in
  the protocol). Timeout/cancel-after-send = uncertain
  result, fresh detect required.
- **Power state is not reported by the engine.** After
  boot/disconnect/resume it is honestly Unknown/Unavailable
  until a confirmed command; last-confirmed is last-known.
- **Profile rename/duplicate/favourite/import/export are
  local-document operations.** The engine protocol has no
  evidenced commands for them; the engine profile itself is
  not renamed by these actions.
- **Colour alpha unsupported** everywhere; out-of-gamut
  OKLCH is clipped to the nearest hex and must be labelled.
  Aurora/Plasma/Fire/Ocean and Custom are preview-only
  unless the engine reports the exact effect name.
- **Shell & Studio wiring complete in source (Windows runtime NOT VERIFIED):**
  single-instance startup (`App.xaml.cs`), window/page restore
  and monitor-clamped bounds (`MainWindow.xaml.cs`), tray
  availability check with visible-window fallback (`TrayService`),
  Studio hex/alpha validation, OKLCH out-of-gamut labels,
  bounded Undo/Redo (`DraftHistory`), local profile-document
  operations (Rename, Duplicate, Favourite, Import, Export),
  unavailable-zone status display, and queued `PowerOff`
  (`AppController.PowerOffCoreAsync`) are wired and covered by
  Linux contract tests; Windows runtime behaviour remains
  NOT RUN / NOT VERIFIED until compiled and run on Windows.
- **2.5D preview (not true 3D):** the optional Advanced 2.5D
  preview in Lighting Studio uses WinUI `PlaneProjection`
  (perspective 2.5D software illustration) rather than a true
  3D mesh/scene, to keep CPU/RAM lightweight and avoid heavy
  rendering dependencies.
- **No auto-update download, no telemetry, no network.**
  Updates are manual, digest-verified, never auto-executed.
- **Performance unmeasured on Windows** (see
  PERFORMANCE-AUDIT): no CPU/memory/startup/frame numbers
  are claimed.
- Device-arrival OS wiring, real sleep/resume/USB/DPI
  behaviour, accessibility visual pass and localisation
  binding remain NOT VERIFIED on Windows.
- **NRGB V1.2–V1.4 (Unified Device Intelligence, Lighting Engine V2, Cross-Brand Adapters) implemented in source (Windows runtime NOT VERIFIED):**
  `DeviceIntelligenceService`, `IManufacturerAdapter` implementations, `CrossBrandSyncEngine`, `ConflictGuard`, `ExtendedEffectCatalog`, `ZoneLightingConfig`, `CustomEffectDefinition`, and their UI surfaces in `CompatibilityPage`, `SyncCenterPage`, and `LightingStudioPage` are wired and verified via Linux static/contract tests; Windows compilation, live UI screenshots, and physical hardware verification on Windows remain NOT RUN / NOT VERIFIED.
- **NRGB V1.5 Driver Center implemented in source (Windows runtime NOT VERIFIED):**
  `Models/DriverCenter.cs`, `Services/DriverCenterServices.cs`, `Services/DriverCenterController.cs`, `Pages/DriverCenterPage.xaml*`, and `MainWindow` Driver Center navigation are wired and verified by Linux static/contract tests; live Windows `Win32_PnPSignedDriver` enumeration, Authenticode signature checks, and Windows UI rendering remain NOT RUN / NOT VERIFIED until compiled and run on Windows.
- **NRGB V1.6 Universal Driver Center implemented in source (Windows runtime NOT VERIFIED):** Universal hardware discovery, metadata catalog, matching engine, HTTPS download/cache guards, backup/restore planning, offline assistant, and extended `DriverCenterPage` UI are implemented and covered by Linux tests; automated driver installation remains disabled, and Windows build/runtime/hardware checks remain NOT RUN / NOT VERIFIED.
