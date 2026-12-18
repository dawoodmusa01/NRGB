# NRGB Cross-Brand Synchronization (`RgbSyncCoordinator`)

- **Isolation**: Unsupported or `DETECTED ONLY` devices are skipped cleanly without blocking verified devices.
- **Honest Outcomes**: `overall_success` is `true` only when `failed_count == 0` and at least one supported device succeeded.
- **Conflict Guard**: `RgbConflictGuard` detects competing controllers and duplicate sessions without auto-terminating third-party apps.
