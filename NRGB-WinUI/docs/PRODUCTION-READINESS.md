# N/RGB Native — Production Readiness

Native version: **0.1** (Dawood, 2026-12-15; assembly/file version
0.1.0.0). The final version is decided later when perfectly ready.
Package name stays unversioned: `NRGB-NATIVE-COMPLETE.zip`.
Electron is unchanged and read-only for this work.

Evidence below is from the Linux-verifiable contract test suite
(`tests/run_tests.py`, `tools/validate.py`): code contracts,
deterministic simulations and static checks. Anything that needs a
real Windows PC, a real installer run, or real hardware is marked
NOT RUN / NOT VERIFIED / BLOCKED — it is not claimed as done.

Hardware safety is absolute and unchanged: only the ASUS board is
VERIFIED; PENDING CAPTURE devices (incl. MS68 / Model O) are
zero-write; RAM/GPU/firmware writes are disabled; no colour was
sent to any PC during this work; clean-room code only.

## Evidence table

| # | Item | Status | Evidence / notes |
|---|------|--------|------------------|
| 1.1 | Engine crash detection (empty reply, write failure, not running) | PASS | `EngineErrorKind.Crash` in NeuroEngineClient; contract tests |
| 1.2 | Engine hang detection (bounded timeout 1–120 s clamp) | PASS | `CancelAfter(Math.Clamp(...))`, kind `Timeout` |
| 1.3 | Cancellation: queued = zero-write, after send = uncertain, never repeated | PASS | Client cancellation paths; kind `Cancelled` |
| 1.4 | Session isolation (new process = new session, stale reply cannot confirm) | PASS | `SessionId` per client |
| 1.5 | Response validation: malformed / incomplete / wrong-type rejected whole | PASS | `EngineResponseValidation` + malformed-frame stop |
| 1.6 | Oversized reply rejected whole, never truncated | PASS | `MaxReplyChars`, kind `OversizedResponse` |
| 1.7 | stdout/stderr independent, stderr drained bounded+redacted, no deadlock | PASS | Separate drain task, 50-line ring |
| 1.8 | Controlled restart: bounded attempts (3) + backoff, no infinite loop | PASS | `EngineRestartPolicy`; start-only, no command re-send |
| 1.9 | Never auto-repeat unsafe write after uncertain result | PASS | `_needsRedetect` gate preserved; restart sends nothing |
| 1.10 | Error kinds distinct: timeout/crash/device/unsupported/partial/conflict | PASS | `EngineErrorKind` end to end (result + service + text) |
| 1.11 | UI-facing engine state with text label | PASS | `EngineState` + `StateText`; visual binding is page work |
| 1.12 | Clean handle release, idempotent dispose, no orphan on shutdown | PASS (contract) | Dispose closes stdin/stdout/stderr/process/gate |
| 1.13 | Real engine crash/hang/restart on Windows | NOT VERIFIED | Needs Windows PC run; not run here |
| 2.1 | Sleep: optional confirmed lights-off first, then writes block | PASS (contract) | SettingsStore power callback ordering |
| 2.2 | Resume / fast-startup wake: block writes, drop capabilities, fresh detect, no auto-reapply | PASS (contract) | Resume notifications + `HandleLifecycleAsync` |
| 2.3 | Hibernate / shutdown / sign-out decisions | PASS (contract) | `LifecyclePolicy`; OS delivery NOT VERIFIED |
| 2.4 | USB disconnect/reconnect: never assume controllable, refresh capabilities | PASS (contract) | `DeviceRemoved`/`DeviceArrived` decisions + service gate |
| 2.5 | Removal during apply: uncertain, never repeated, confirmed cleared | PASS (contract) | `DeviceRemovalDuringApply` |
| 2.6 | DPI change: display-only, no redetect/write | PASS (contract) | `DpiChanged` decision |
| 2.7 | Close while busy: refuse new writes, bounded channel close | PASS (contract) | `CloseWhileBusy` + `ShutdownAsync` |
| 2.8 | Real sleep/resume/USB/DPI behaviour on Windows | NOT VERIFIED | Needs Windows PC; device-arrival OS wiring not present |
| 2.9 | Confirmed vs requested vs saved stay separate | PASS | LightingTruth preserved; lifecycle clears confirmed only |
| 3.1 | Settings / saved-look / profile internal schema versioning | PASS | `PersistenceSchema` (internal only, never displayed) |
| 3.2 | Deterministic migrations (legacy → current, defaults filled) | PASS | `Inspect` decision + simulation tests |
| 3.3 | Backup before destructive migration; abort if backup fails | PASS | `BackupBeforeMigration` |
| 3.4 | Atomic writes (temp + flush + replace, .bak kept) | PASS | AtomicFileStore (existing, preserved) |
| 3.5 | Corrupt detection, quarantine, original preserved, no silent default-overwrite | PASS | Quarantine + .bak + outcome reporting |
| 3.6 | Future-schema file preserved untouched, saves refused | PASS | `_futureSchemaPreserved` |
| 3.7 | Oversized document refused/quarantined | PASS | `MaxDocumentBytes` |
| 3.8 | Path traversal / unsafe filename / reserved-name protection | PASS | `SafePath`, wired into profile-name gate |
| 3.9 | Backup/quarantine retention bounded; rollback from .bak | PASS | `PruneQuarantine` (5), `RestoreFromBackup` |
| 3.10 | Engine-owned profile file format on disk | NOT VERIFIED | Profiles live in the engine; local `ProfileDocument` contract only |
| 4.1 | Update package name exact, unversioned | PASS | `NRGB-NATIVE-COMPLETE.zip` only |
| 4.2 | Integrity verification (SHA-256), invalid rejected, never executed | PASS (contract) | `UpdateContract.VerifyPackageAsync` / `MayExecute` |
| 4.3 | Settings preserved on update/rollback | PASS (contract) | Per-user folder never part of package |
| 4.4 | Rollback on failed startup validation; no installed claim until verified | PASS (contract) | `StartupValidation` marker + decision |
| 4.5 | Visible update status text | PASS (contract) | `StatusText` per decision; visual binding is page work |
| 4.6 | Installer execution on Windows | NOT RUN | No installer run here; not claimed |
| 4.7 | Updater download/install execution on Windows | BLOCKED | Needs Windows + release digest; contract only |
| 5.1 | Structured timestamped severity logs | PASS | `DiagnosticsLog` |
| 5.2 | Rotation + bounded ring/generations | PASS | 500-entry ring, 512 KB file, 3 generations |
| 5.3 | Redaction (secrets, long hex, user paths); no secrets stored | PASS | `Redact` + simulation |
| 5.4 | No auto-upload / telemetry / network | PASS | `AutoUploadEnabled = false`; no network code in Services |
| 5.5 | Explicit user export with contents explanation | PASS (contract) | `ExportAsync` header; UI trigger is page work |
| 5.6 | Never block UI (ring enqueue, async flush, never throws) | PASS (contract) | DiagnosticsLog design |
| 5.7 | Diagnostics shows Native 0.1 + build date (no invented commit) | PASS | `BuildIdentifier` |
| 6.1 | Least privilege: no silent elevation | PASS | No runas/manifest elevation in Services/Models |
| 6.2 | UI/backend boundary validation (gates + reply validation) | PASS | SafetyGate + EngineResponseValidation |
| 6.3 | Path traversal / config protection | PASS | SafePath; per-user LocalAppData; schema checks |
| 6.4 | No unnecessary listeners/network | PASS | Static check: no listener/HttpClient in Services |
| 6.5 | Dependency provenance/licences minimal | PASS | DEPENDENCY-LICENSE-AUDIT.md; two Microsoft packages only |
| 7.1 | Accessible names in visual tree (≥62) | PASS | Existing XAML (frozen, untouched here) |
| 7.2 | Errors not colour-only (text labels/announcements) | PASS | `EngineHealthText`, `ErrorAnnouncement` |
| 7.3 | Reduced motion respected | PASS | `AnimationAllowed` contract + existing page checks |
| 7.4 | Focus order / visible focus | PASS (contract) / NOT VERIFIED (visual) | `FocusOrder` declared; visual tree frozen |
| 7.5 | Localization-ready resources | PASS (contract) / BLOCKED (binding) | `LocalizedStrings` English fallback; XAML not bound yet |
| 8.1 | Leak/unbounded collection audit in Services | PASS | Bounded rings/retention; one guarded timer only |
| 8.2 | Polling/redraw/timer audit | PASS | Auto-profile poll guarded; no DispatcherTimer in Services |
| 8.3 | Page-change cleanup contract | PASS (contract) | `OnPageChanged`; pages unsubscribe on Unloaded |
| 8.4 | Repeated startup/shutdown simulation | PASS | 50-cycle state simulation in tests |
| 8.5 | Long-run soak on Windows (memory/handles over hours) | NOT RUN | Needs Windows PC |
| 9.1 | Acceptance tests added, existing tests preserved | PASS | See counts below |
| 9.2 | Windows compile of the WinUI app | NOT RUN | No Windows build available here |
| 9.3 | Clean install / first run on a real PC | NOT RUN | `tests/windows-clean-install-check.ps1` exists, not run |
| 9.4 | Hardware apply on the verified ASUS board | NOT VERIFIED | No colour sent; Dawood PC test only |
| 9.5 | Single-instance launch, window/page restore + monitor clamping, tray fallback | PASS (contract) / NOT RUN (Windows) | Wired in `App.xaml.cs`, `MainWindow.xaml.cs`, `TrayService.cs` |
| 9.6 | Studio Undo/Redo (`DraftHistory`), hex/alpha rejection, OKLCH gamut label | PASS (contract) / NOT RUN (Windows) | Wired in `LightingStudioPage.xaml` & `.xaml.cs` |
| 9.7 | Local profile ops (Rename, Duplicate, Favourite, Import, Export) | PASS (contract) / NOT RUN (Windows) | Wired in `PageHelpers.cs`, `SyncCenterPage`, `SettingsPage` |
| 9.8 | `PowerOff` operation queue & `LIMITATIONS-0.1.md` accuracy | PASS | `AppController.PowerOffCoreAsync` + updated docs |

## Known gaps (honest)

- Device-arrival/removal OS notifications are not wired (no window
  handle access in the owned layer); the lifecycle decision and
  service gate exist and are tested, OS delivery is NOT VERIFIED.
- Shutdown/sign-out OS delivery relies on the existing window-close
  path; the policy decision exists, delivery is NOT VERIFIED.
- Diagnostics export, engine-state text and update status have
  service contracts; their visual triggers/labels belong to the
  page/visual work and were not touched here.
- README / RELEASE-MANIFEST still carry the superseded ZERO-version
  wording at the time of writing; Native version is 0.1.
- Installer/updater execution, Windows compile, clean install and
  hardware verification remain NOT RUN / BLOCKED / NOT VERIFIED
  until run on Dawood's PC.

## Test counts

Recorded from the actual run that produced this document; see the
final report for the exact numbers (`tests/run_tests.py` and
`tools/validate.py`, both must show 0 failures).
