# NRGB Rust RGB Engine (`nrg-rgb-engine`)

## Architecture (`IMPLEMENTED` / `FFI INTEGRATED`)
- `RgbDeviceManager` & `RgbDeviceSession`: Device registry, session ownership, and disconnect tracking.
- `RgbCapabilityResolver`: Explicit 8-state capability enforcement (`Verified`, `Compatible`, `DetectedOnly`, `Unsupported`, `Experimental`, `PendingCapture`, `NotVerified`, `Blocked`).
- `RgbEffectRegistry` & `RgbEffectExecutor`: All 12 core + 7 extended (`19` total) NRGB effects.
- `RgbEffectScheduler` & `RgbOperationQueue`: Bounded 64-op queue, preview vs. hardware write separation, cancellation, and disconnect handling.
- `RgbConflictGuard`: Non-destructive conflict detection (never auto-terminates third-party apps).
- `RgbSyncCoordinator`: Cross-brand sync grouping, partial failure isolation, and unsupported-device skipping.
- `RgbCaptureStateManager`, `RgbCancellationManager`, `RgbDeviceHealthMonitor`.
