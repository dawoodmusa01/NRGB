using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text.Json;
using Microsoft.UI.Dispatching;
using Microsoft.Win32;
using NrgbWinUI.Models;

namespace NrgbWinUI.Services;

public sealed class AppSettings
{
    /// <summary>Internal storage schema (never displayed).</summary>
    public int SchemaVersion { get; set; } =
        PersistenceSchema.SettingsSchema;
    public bool Startup { get; set; }
    public bool MinimiseToTray { get; set; } = false; // Electron default: off
    public bool Restore { get; set; } = false; // Electron default: off
    public bool LowCpu { get; set; }
    public bool SleepOff { get; set; }
    public bool AutoProfile { get; set; }
    public int LedsPerHeader { get; set; } = 60;
}

/// <summary>
/// Local settings only, cached in <see cref="Current"/>. The startup entry
/// is verified by reading the Run key back after writing it; a mismatch is
/// reported as a failed save instead of being assumed. Also owns the
/// last-look persistence, turn-lights-off-on-sleep and auto-profile
/// switching behaviours behind the Settings toggles.
/// </summary>
public static class SettingsStore
{
    private static AppSettings? _current;
    private static bool? _persistedStartup;
    private static DispatcherQueue? _uiQueue;
    private static string? _lastSavedLookSignature;
    private static bool _restoreAttempted;
    /// <summary>Staged startup-restore gate: the hardware-write
    /// stage runs at most once per process however many callers
    /// (shell boot path, state watcher) ask for it.</summary>
    private static readonly StartupRestoreGate RestoreGate = new();
    private static bool _snapshotSeen;

    private static string Folder => Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
        "NRGB-WinUI");

    private static string FilePath => Path.Combine(Folder, "settings.json");
    private static string LookPath => Path.Combine(Folder, "last-look.json");

    /// <summary>Cached settings; loaded from disk on first access.</summary>
    public static AppSettings Current
    {
        get
        {
            CaptureUiQueue();
            if (_current is null)
            {
                _current = LoadFromDisk();
                _persistedStartup = _current.Startup;
            }
            return _current;
        }
    }

    /// <summary>Why the last <see cref="Save"/> failed, if it did.</summary>
    public static string? LastSaveError { get; private set; }

    static SettingsStore()
    {
        try
        {
            // Apply paths do not call SaveLastLook themselves, so watch the
            // confirmed snapshot: when it changes, persist the look. The
            // first detect with controllable channels also triggers the
            // one-time restore of the previous look.
            AppController.StateChanged += OnStateChanged;
            // Lifecycle: timers/native registrations never outlive
            // the process; exit stops them explicitly.
            AppDomain.CurrentDomain.ProcessExit += (_, _) =>
            {
                StopAutoProfile();
                StopSleepWatch();
            };
            CaptureUiQueue();
            ApplyRuntimeServices();
            // Boot may already have finished before first access.
            OnStateChanged();
        }
        catch
        {
            // Never let service setup brick settings access.
        }
    }

    /// <summary>Kept for existing callers; returns the cached settings.</summary>
    public static AppSettings Load() => Current;

    /// <summary>How the settings file loaded, for honest reporting.</summary>
    public static string LastLoadOutcome { get; private set; } = "not loaded";
    private static bool _futureSchemaPreserved;

    private static AppSettings LoadFromDisk()
    {
        // Schema inspection first: a future-schema file is
        // preserved untouched (defaults in memory only, saves
        // refused) rather than overwritten by older code. Legacy
        // files migrate deterministically after a pre-migration
        // backup. Corrupt settings are quarantined, the .bak
        // backup is tried, and only then do defaults apply; the
        // corrupt original is never silently default-overwritten
        // (quarantine copy + .bak both survive). Never a crash.
        try
        {
            if (File.Exists(FilePath) &&
                new FileInfo(FilePath).Length <=
                    PersistenceSchema.MaxDocumentBytes)
            {
                // Bounded inspection: an oversized file is never
                // loaded whole; the recovery read quarantines it.
                var decision = PersistenceSchema.Inspect(
                    File.ReadAllText(FilePath),
                    PersistenceSchema.SettingsSchema);
                if (decision == PersistenceSchema.SchemaDecision.FuturePreserve)
                {
                    _futureSchemaPreserved = true;
                    LastLoadOutcome =
                        "future schema preserved untouched; defaults in memory";
                    DiagnosticsLog.Write(LogSeverity.Warning, "settings",
                        LastLoadOutcome);
                    return new AppSettings();
                }
                if (decision == PersistenceSchema.SchemaDecision.LegacyMigrate &&
                    !AtomicFileStore.BackupBeforeMigration(FilePath))
                {
                    LastLoadOutcome =
                        "migration backup failed; file left untouched";
                    return new AppSettings();
                }
                LastLoadOutcome = decision.ToString();
            }
            else
            {
                LastLoadOutcome = File.Exists(FilePath)
                    ? "oversized file; recovery read used"
                    : "new file; defaults";
            }
        }
        catch
        {
            LastLoadOutcome = "inspection failed; recovery read used";
        }
        var loaded = AtomicFileStore.ReadJsonWithRecovery(
                FilePath, NrgbJsonContext.Default.AppSettings)
                     ?? new AppSettings();
        loaded.SchemaVersion = PersistenceSchema.SettingsSchema;
        loaded.LedsPerHeader = Math.Clamp(loaded.LedsPerHeader, 1, 120);
        return loaded;
    }

    /// <summary>
    /// Persists settings and applies the Windows startup entry. Returns
    /// false when the startup entry could not be verified by read-back
    /// (the Startup value is then reverted to what Windows actually has)
    /// or when the settings file could not be written.
    /// </summary>
    private static readonly object SaveGate = new();

    public static bool Save(AppSettings settings)
    {
        // Serialised: rapid toggles / async saves can never
        // interleave registry and file writes into a state
        // neither save asked for.
        lock (SaveGate)
        {
            CaptureUiQueue();
            if (_futureSchemaPreserved)
            {
                // Never overwrite a file this build cannot understand.
                LastSaveError =
                    "Settings were written by a newer format and were " +
                    "preserved untouched, so nothing was saved over them.";
                return false;
            }
            if (settings.LedsPerHeader is < 1 or > 120)
            {
                // Refused, never silently clamped into a value
                // the user did not choose.
                LastSaveError =
                    "LEDs per header must be 1-120; nothing was saved.";
                return false;
            }
            settings.SchemaVersion = PersistenceSchema.SettingsSchema;
            var previousStartup = _persistedStartup ?? settings.Startup;
            var startupChanged = settings.Startup != previousStartup;
            LastSaveError = null;

            // File first: if the settings write fails, the
            // Windows startup entry is left exactly as it was
            // (no cross-reset between registry and file).
            try
            {
                AtomicFileStore.WriteJsonAtomic(
                    FilePath, settings,
                    NrgbJsonContext.Default.AppSettings);
            }
            catch (Exception ex)
            {
                LastSaveError = $"Settings could not be saved: {ex.Message}";
                return false;
            }

            var startupOk = true;
            if (startupChanged)
            {
                startupOk = ApplyStartupVerified(settings.Startup);
                if (!startupOk)
                {
                    // Revert to what Windows actually holds and
                    // persist that truth; read-back is the only
                    // verification claimed, nothing beyond it.
                    settings.Startup = previousStartup;
                    LastSaveError =
                        "The Windows startup entry could not be " +
                        "verified by read-back, so \"Launch at " +
                        "startup\" was reverted.";
                    try
                    {
                        AtomicFileStore.WriteJsonAtomic(
                            FilePath, settings,
                            NrgbJsonContext.Default.AppSettings);
                    }
                    catch
                    {
                        LastSaveError +=
                            " The reverted value also could not " +
                            "be written to the settings file.";
                    }
                }
            }

            _current = settings;
            _persistedStartup = settings.Startup;
            ApplyRuntimeServices();
            return startupOk;
        }
    }

    /// <summary>Async save so file IO never blocks the UI thread.</summary>
    public static Task<bool> SaveAsync(AppSettings settings) =>
        Task.Run(() => Save(settings));

    /// <summary>
    /// Writes (or removes) the per-user Run entry, then reads it
    /// back. True only when what Windows holds matches what was
    /// asked for; read-back is the only verification claimed.
    /// Reversible: a pre-existing different "NRGB" entry (for
    /// example from another install) is preserved in the app
    /// data folder before being replaced, and restored when
    /// launch-at-startup is turned off again, instead of being
    /// silently destroyed.
    /// </summary>
    private static string StartupBackupPath =>
        Path.Combine(Folder, "startup-entry-backup.txt");

    private static bool ApplyStartupVerified(bool enabled)
    {
        try
        {
            using var key = Registry.CurrentUser.OpenSubKey(
                @"Software\Microsoft\Windows\CurrentVersion\Run",
                writable: true);
            if (key is null) return false;
            var existing = key.GetValue("NRGB") as string;

            if (enabled)
            {
                var exe = Environment.ProcessPath;
                if (string.IsNullOrEmpty(exe)) return false;
                var expected = $"\"{exe}\" --minimised";
                if (!string.IsNullOrEmpty(existing) &&
                    !string.Equals(existing, expected,
                        StringComparison.OrdinalIgnoreCase) &&
                    !File.Exists(StartupBackupPath))
                {
                    Directory.CreateDirectory(Folder);
                    AtomicFileStore.WriteTextAtomic(
                        StartupBackupPath, existing);
                }
                key.SetValue("NRGB", expected);
                return string.Equals(
                    key.GetValue("NRGB") as string, expected,
                    StringComparison.OrdinalIgnoreCase);
            }

            if (File.Exists(StartupBackupPath))
            {
                var preserved = File.ReadAllText(StartupBackupPath);
                if (!string.IsNullOrWhiteSpace(preserved) &&
                    preserved.Length <= 4096)
                {
                    key.SetValue("NRGB", preserved.Trim());
                    var restored = string.Equals(
                        key.GetValue("NRGB") as string,
                        preserved.Trim(),
                        StringComparison.OrdinalIgnoreCase);
                    if (restored) File.Delete(StartupBackupPath);
                    return restored;
                }
                File.Delete(StartupBackupPath);
            }
            key.DeleteValue("NRGB", throwOnMissingValue: false);
            return key.GetValue("NRGB") is null;
        }
        catch
        {
            return false;
        }
    }

    // ---------- last look ----------

    internal sealed class SavedLook
    {
        public SavedLook() { }

        /// <summary>Internal storage schema (never displayed).</summary>
        public int SchemaVersion { get; set; } =
            PersistenceSchema.SavedLookSchema;

        public int Effect { get; set; }
        public string Color { get; set; } = "#A020F0";
        public int Brightness { get; set; } = 100;
        public int Speed { get; set; } = 50;
        public int HueShift { get; set; }
        public int ColourSaturation { get; set; } = 50;
        public int ColourLightness { get; set; } = 50;
        public int Gamma { get; set; } = 100;
        public int RedGain { get; set; } = 100;
        public int GreenGain { get; set; } = 100;
        public int BlueGain { get; set; } = 100;
        // Legacy gradient fields (feature removed in v1.9): kept
        // only so an old saved look still parses. Stops are
        // ignored; CustomMode maps the look to Static on load.
        // New saves write them empty/false.
        public string[] GradientStops { get; set; } = Array.Empty<string>();
        public bool CustomMode { get; set; }
        public bool Enabled { get; set; } = true;
        public List<string> Selected { get; set; } = new();
    }

    private static readonly object LookGate = new();

    /// <summary>Persists the current look to local JSON.</summary>
    public static void SaveLastLook()
    {
        lock (LookGate)
        try
        {
            var s = App.State;
            // Only an engine-confirmed look may become the saved
            // look. An edited-but-unapplied draft must never
            // overwrite it: prefer the power machine's confirmed
            // look; otherwise require the draft to match the
            // confirmed snapshot exactly.
            var confirmed = s.Power.LastConfirmedLook;
            if (confirmed is null &&
                (s.Snapshot is null || s.Truth.ConfirmedStale ||
                 s.Snapshot.Effect != s.Effect ||
                 s.Snapshot.Color != s.Color ||
                 s.Snapshot.Brightness != s.Brightness ||
                 s.Snapshot.Speed != s.Speed))
                return;
            var look = confirmed is not null
                ? new SavedLook
                {
                    Effect = (int)confirmed.Effect,
                    Color = confirmed.Color,
                    Brightness = confirmed.Brightness,
                    Speed = confirmed.Speed,
                    HueShift = 0,
                    ColourSaturation = confirmed.ColourSaturation,
                    ColourLightness = confirmed.ColourLightness,
                    Gamma = confirmed.Gamma,
                    RedGain = confirmed.RedGain,
                    GreenGain = confirmed.GreenGain,
                    BlueGain = confirmed.BlueGain,
                    GradientStops = Array.Empty<string>(),
                    CustomMode = false,
                    Enabled = true,
                    Selected = confirmed.Channels.ToList()
                }
                : new SavedLook
                {
                    Effect = (int)s.Effect,
                    Color = s.Color,
                    Brightness = s.Brightness,
                    Speed = s.Speed,
                    HueShift = 0,
                    ColourSaturation = s.ColourSaturation,
                    ColourLightness = s.ColourLightness,
                    Gamma = s.Gamma,
                    RedGain = s.RedGain,
                    GreenGain = s.GreenGain,
                    BlueGain = s.BlueGain,
                    GradientStops = Array.Empty<string>(),
                    CustomMode = false,
                    Enabled = s.Snapshot!.Enabled,
                    Selected = s.Snapshot.Channels.ToList()
                };
            AtomicFileStore.WriteJsonAtomic(
                LookPath, look,
                NrgbJsonContext.Default.SavedLook);
            // Saved state is recorded as saved only; it never
            // claims to be the confirmed hardware state.
            s.Truth.MarkSaved(new AppliedSnapshot(
                (EffectId)look.Effect, look.Color, look.Brightness,
                look.Speed, look.Enabled, look.Selected.ToList()));
            _lastSavedLookSignature = LookSignature();
        }
        catch
        {
            // A failed look save must never break applying lighting.
        }
    }

    private static SavedLook? LoadLastLook()
    {
        lock (LookGate) return LoadLastLookLocked();
    }

    private static SavedLook? LoadLastLookLocked()
    {
        // Corrupt last-look data is quarantined and the .bak
        // backup tried; invalid values are refused whole rather
        // than repaired into a look the user never saved.
        var look = AtomicFileStore.ReadJsonWithRecovery(
            LookPath, NrgbJsonContext.Default.SavedLook);
        if (look is null) return null;
        // Legacy schema 1 stored the pre-v1.9 EffectId ordinal
        // (Gradient=5, CustomRainbow=6, MultiColour=7, then
        // Aurora..Ocean at 8..11) and a CustomMode flag. Map a
        // gradient/custom look to Static and shift the preview
        // effects down; stops are ignored. Schema 2 stores the
        // current ordinal directly.
        if (look.SchemaVersion < PersistenceSchema.SavedLookSchema)
        {
            look.Effect = look.CustomMode || look.Effect is >= 5 and <= 7
                ? (int)EffectId.Static
                : look.Effect >= 8 ? look.Effect - 3 : look.Effect;
            look.CustomMode = false;
            look.GradientStops = Array.Empty<string>();
            look.SchemaVersion = PersistenceSchema.SavedLookSchema;
        }
        if (look.SchemaVersion > PersistenceSchema.SavedLookSchema ||
            !Enum.IsDefined(typeof(EffectId), look.Effect) ||
            !EffectRegistry.IsValidColour(look.Color) ||
            look.Brightness is < 0 or > 100 ||
            look.Speed is < 0 or > 100 ||
            // Same ranges as the profile document / UI contract.
            look.HueShift is < 0 or > 360 ||
            look.ColourSaturation is < 0 or > 100 ||
            look.ColourLightness is < 0 or > 100 ||
            look.Gamma is < 50 or > 150 ||
            look.RedGain is < 50 or > 150 ||
            look.GreenGain is < 50 or > 150 ||
            look.BlueGain is < 50 or > 150)
            return null;
        look.Selected = (look.Selected ?? new List<string>())
            .Where(c => !string.IsNullOrWhiteSpace(c) &&
                        c.Trim() == c && c.Length <= 128)
            .Distinct(StringComparer.Ordinal).Take(64).ToList();
        return look;
    }

    /// <summary>
    /// Reapplies the saved look when Restore is on, a look exists and the
    /// engine authorised controllable channels. Failure surfaces through
    /// the normal banner; success is only what the engine confirms.
    /// </summary>
    public static async Task RestoreLastLookAsync()
    {
        if (!Current.Restore) return;
        var look = LoadLastLook();
        if (look is null) return;

        var s = App.State;
        // Never override a power state the user (or an earlier
        // restore) already confirmed this session.
        if (s.Power.State is LightingPowerState.ConfirmedOn
            or LightingPowerState.ConfirmedOff
            or LightingPowerState.TurningOn
            or LightingPowerState.TurningOff)
            return;
        // Validate stage: authorised (not merely controllable)
        // channels, no conflict/backend failure. Prerequisites
        // not met = deferred, not consumed: a later successful
        // detect may still restore, exactly once.
        if (s.Detect is null || !s.Detect.Ok || s.SafeMode ||
            s.BackendUnavailable)
            return;
        var controllable = s.EnabledChannels;
        if (controllable.Count == 0) return;

        var channels = look.Selected.Where(controllable.Contains).Distinct().ToArray();
        if (channels.Length == 0)
        {
            s.Banner = new BannerMessage("Last look not restored",
                "The zones from your last look are not available on this " +
                "hardware right now, so nothing was applied.",
                Retry: true);
            AppController.Notify();
            return;
        }
        // Authorised-hardware-write stage: claimed exactly
        // once. Duplicate restore calls (shell + watcher) are
        // no-ops from here, whatever the outcome.
        if (!RestoreGate.TryClaim(
                StartupStage.AuthorisedHardwareWrite))
            return;
        _restoreAttempted = true;
        var missingZones = look.Selected
            .Where(c => !controllable.Contains(c)).Distinct().ToList();

        if (Enum.IsDefined(typeof(EffectId), look.Effect))
            s.Effect = (EffectId)look.Effect;
        s.Color = look.Color;
        s.Brightness = look.Brightness;
        s.Speed = look.Speed;
        s.HueShift = 0; // saved hue ignored (feature removed)
        s.ExactColourMode = true; // saved transform never recolours
        s.ColourSaturation = look.ColourSaturation;
        s.ColourLightness = look.ColourLightness;
        s.Gamma = look.Gamma;
        s.RedGain = look.RedGain;
        s.GreenGain = look.GreenGain;
        s.BlueGain = look.BlueGain;
        // Preserve any existing selection; restored zones join
        // it instead of replacing it wholesale.
        s.Selected = s.Selected.Union(channels)
            .Distinct(StringComparer.Ordinal).ToList();
        s.SelectionInitialised = s.Selected.Count > 0;
        AppController.RefreshUnavailableSelected();

        // The saved look is the intended config, seeded as such;
        // it becomes confirmed only from appliedChannels. A
        // saved-off state sends a real off through the power
        // machine, never just a UI claim.
        var intended = PowerLook.FromDraft(s, channels);
        s.Power.SeedIntendedLook(intended);
        if (!look.Enabled)
        {
            await AppController.PowerOffAsync(
                OwnerOperationContext.StandingOptIn(
                    "restore-last-look-setting"));
            return;
        }

        await AppController.PowerOnAsync(intended,
            OwnerOperationContext.StandingOptIn(
                "restore-last-look-setting"));
        if (missingZones.Count > 0 &&
            s.Power.State == LightingPowerState.ConfirmedOn)
        {
            // Partial restore is explained, never presented as
            // the whole saved look.
            s.Banner = new BannerMessage("Last look partly restored",
                "Some zones from your last look are not " +
                "available right now, so only the available " +
                "zones were restored.", Retry: true);
            AppController.Notify();
        }
        if (s.Power.State != LightingPowerState.ConfirmedOn &&
            s.Banner is null)
        {
            s.Banner = new BannerMessage("Last look not restored",
                "The Neuro Engine did not confirm the restored lighting.",
                Retry: s.BackendUnavailable);
            AppController.Notify();
        }
    }

    private static string LookSignature()
    {
        var s = App.State;
        return string.Join("|",
            s.Effect, s.Color, s.Brightness, s.Speed, s.ExactColourMode,
            s.ColourSaturation, s.ColourLightness, s.Gamma,
            s.RedGain, s.GreenGain, s.BlueGain,
            s.LightingEnabled,
            string.Join(",", s.Selected));
    }

    private static void OnStateChanged()
    {
        try
        {
            var s = App.State;

            if (s.Snapshot is not null)
            {
                _snapshotSeen = true;
                // Confirmed look changed: persist it.
                if (LookSignature() != _lastSavedLookSignature)
                    SaveLastLook();
                return;
            }

            // Lights confirmed off after being on: remember the off state
            // without overwriting the look itself with defaults.
            if (_snapshotSeen && !s.LightingEnabled &&
                LookSignature() != _lastSavedLookSignature)
            {
                var look = LoadLastLook();
                if (look is not null && look.Enabled)
                {
                    look.Enabled = false;
                    lock (LookGate)
                        AtomicFileStore.WriteJsonAtomic(
                            LookPath, look,
                            NrgbJsonContext.Default.SavedLook);
                }
                _lastSavedLookSignature = LookSignature();
            }

            // One-time restore once a detect actually authorises
            // channels (not during conflict/backend failure),
            // unless the user already applied something
            // themselves. The gate inside RestoreLastLookAsync
            // is the authority; this is only the trigger.
            if (!_restoreAttempted && !_snapshotSeen &&
                s.Detect is { Ok: true, SafeMode: false,
                              BackendUnavailable: false } &&
                s.EnabledChannels.Count > 0)
            {
                _ = RestoreLastLookAsync();
            }
        }
        catch
        {
            // State watching must never break the UI.
        }
    }

    // ---------- runtime behaviours (sleep / auto-profile) ----------

    private static void CaptureUiQueue()
    {
        // First access normally happens on the UI thread; remember its
        // queue so background callbacks can marshal back to it.
        _uiQueue ??= DispatcherQueue.GetForCurrentThread();
    }

    private static void ApplyRuntimeServices()
    {
        try
        {
            // Power watch is always registered so resume always
            // forces a fresh detect; only the lights-off action is
            // gated by the SleepOff toggle inside the callback.
            StartSleepWatch();
            if (Current.AutoProfile) StartAutoProfile(); else StopAutoProfile();
        }
        catch
        {
            // Optional behaviours must never break saving settings.
        }
    }

    // ----- turn lights off on sleep -----

    private const uint DeviceNotifyCallback = 0x00000002;
    private const uint PbtApmSuspend = 0x0004;
    private const uint PbtApmResumeSuspend = 0x0007;
    private const uint PbtApmResumeAutomatic = 0x0012;

    private delegate uint DeviceNotifyCallbackRoutine(
        IntPtr context, uint type, IntPtr setting);

    [StructLayout(LayoutKind.Sequential)]
    private struct DeviceNotifySubscribeParameters
    {
        public IntPtr Callback;
        public IntPtr Context;
    }

    [DllImport("powrprof.dll", SetLastError = true)]
    private static extern uint PowerRegisterSuspendResumeNotification(
        uint flags, IntPtr recipient, out IntPtr registrationHandle);

    [DllImport("powrprof.dll", SetLastError = true)]
    private static extern uint PowerUnregisterSuspendResumeNotification(
        IntPtr registrationHandle);

    private static DeviceNotifyCallbackRoutine? _sleepCallback;
    private static GCHandle _sleepParamsHandle;
    private static IntPtr _sleepRegistration;

    private static void StartSleepWatch()
    {
        if (_sleepRegistration != IntPtr.Zero) return;
        _sleepCallback = OnPowerEvent;
        var parameters = new DeviceNotifySubscribeParameters
        {
            Callback = Marshal.GetFunctionPointerForDelegate(_sleepCallback),
            Context = IntPtr.Zero
        };
        _sleepParamsHandle = GCHandle.Alloc(parameters, GCHandleType.Pinned);
        var result = PowerRegisterSuspendResumeNotification(
            DeviceNotifyCallback, _sleepParamsHandle.AddrOfPinnedObject(),
            out _sleepRegistration);
        if (result != 0)
        {
            _sleepRegistration = IntPtr.Zero;
            _sleepParamsHandle.Free();
            _sleepCallback = null;
        }
    }

    private static void StopSleepWatch()
    {
        if (_sleepRegistration == IntPtr.Zero) return;
        PowerUnregisterSuspendResumeNotification(_sleepRegistration);
        _sleepRegistration = IntPtr.Zero;
        if (_sleepParamsHandle.IsAllocated) _sleepParamsHandle.Free();
        _sleepCallback = null;
    }

    private static uint OnPowerEvent(IntPtr context, uint type, IntPtr setting)
    {
        try
        {
            if (type is PbtApmResumeSuspend or PbtApmResumeAutomatic)
            {
                // Resume (incl. fast-startup style wake): hardware
                // may have reset. Writes block, capabilities are
                // dropped, and a fresh detect runs; the saved look
                // is preserved and nothing is auto-reapplied here.
                App.Engine.OnLifecycleEvent(LifecycleEvent.Resume);
                void Redetect() => _ = AppController.BootAsync();
                if (_uiQueue is not null && !_uiQueue.HasThreadAccess)
                    _uiQueue.TryEnqueue(Redetect);
                else
                    Redetect();
                return 0;
            }
            // Suspend: the optional confirmed lights-off runs
            // FIRST; only afterwards are writes blocked, so the
            // lifecycle gate can never refuse the sleep-off itself.
            if (type == PbtApmSuspend && Current.SleepOff &&
                App.State.LightingEnabled)
            {
                var done = new TaskCompletionSource();
                void TurnOff()
                {
                    _ = TurnOffAsync();
                    async Task TurnOffAsync()
                    {
                        try
                        {
                            await AppController.PowerOffAsync(
                                OwnerOperationContext.StandingOptIn(
                                    "sleep-off-setting"));
                        }
                        catch { /* suspend continues regardless */ }
                        finally
                        {
                            App.Engine.OnLifecycleEvent(
                                LifecycleEvent.Suspend, busy: false);
                            done.TrySetResult();
                        }
                    }
                }

                if (_uiQueue is not null && !_uiQueue.HasThreadAccess)
                    _uiQueue.TryEnqueue(TurnOff);
                else
                    TurnOff();

                // Give the engine a brief chance to confirm the off
                // before the machine actually sleeps.
                done.Task.Wait(TimeSpan.FromSeconds(2));
            }
            else if (type == PbtApmSuspend)
            {
                App.Engine.OnLifecycleEvent(LifecycleEvent.Suspend,
                    busy: App.State.Applying || App.State.PowerBusy);
            }
        }
        catch
        {
            // Never block or fail suspend.
        }
        return 0; // ERROR_SUCCESS
    }

    // ----- auto-profile switching -----

    private static Timer? _profileTimer;
    private static int _pollRunning;
    private static string? _candidateApp;
    private static DateTime _candidateSince;
    private static string? _lastForegroundApp;

    [DllImport("user32.dll")]
    private static extern IntPtr GetForegroundWindow();

    [DllImport("user32.dll", SetLastError = true)]
    private static extern uint GetWindowThreadProcessId(
        IntPtr window, out uint processId);

    private static void StartAutoProfile()
    {
        _profileTimer ??= new Timer(
            _ => _ = PollForegroundAsync(), null,
            TimeSpan.FromSeconds(1), TimeSpan.FromSeconds(1));
    }

    private static void StopAutoProfile()
    {
        _profileTimer?.Dispose();
        _profileTimer = null;
        _candidateApp = null;
        _lastForegroundApp = null;
    }

    /// <summary>
    /// Polls the foreground process name once a second (no injection, no
    /// hooks). A name must stay in front for 1.5s before a profile with
    /// that exact name is applied.
    /// </summary>
    private static async Task PollForegroundAsync()
    {
        // One poll at a time: a slow engine reply must never stack
        // up overlapping polls or leak tasks.
        if (Interlocked.Exchange(ref _pollRunning, 1) == 1) return;
        try
        {
            if (!Current.AutoProfile) return;

            var window = GetForegroundWindow();
            if (window == IntPtr.Zero) return;
            GetWindowThreadProcessId(window, out var pid);
            if (pid == 0 || pid == (uint)Environment.ProcessId) return;

            string name;
            using (var process = Process.GetProcessById((int)pid))
                name = process.ProcessName;

            if (!string.Equals(name, _candidateApp, StringComparison.OrdinalIgnoreCase))
            {
                _candidateApp = name;
                _candidateSince = DateTime.UtcNow;
                return;
            }

            if (DateTime.UtcNow - _candidateSince < TimeSpan.FromMilliseconds(1500))
                return;
            if (string.Equals(name, _lastForegroundApp, StringComparison.OrdinalIgnoreCase))
                return;
            _lastForegroundApp = name;

            // Profile apply is an Apply: it writes only while
            // lighting is confirmed on and never turns lighting
            // on silently from off/unknown/error.
            if (!App.State.Power.CanApply || App.State.Applying ||
                App.State.PowerBusy)
                return;
            var channels = App.State.Selected
                .Where(App.State.EnabledChannels.Contains)
                .Distinct(StringComparer.Ordinal).ToArray();
            if (channels.Length == 0) return;

            var profiles = await App.Engine.ProfileListAsync();
            var match = profiles.FirstOrDefault(p =>
                string.Equals(p, name, StringComparison.OrdinalIgnoreCase));
            if (match is null) return;

            // Serialised with detect/apply/power through the
            // one operation queue; never interleaves a write.
            ApplyResult? queuedResult = null;
            var outcome = await AppController.Queue.RunAsync(
                "auto-profile apply", async () =>
                    queuedResult = await App.Engine
                        .ProfileApplyAsync(match, channels,
                            OwnerOperationContext.StandingOptIn(
                                "auto-profile-setting")));
            if (outcome != OperationOutcome.Ran ||
                queuedResult is null)
                return;
            var result = queuedResult;
            var confirmed = result.AppliedChannels
                .Where(channels.Contains)
                .Distinct(StringComparer.Ordinal).ToList();
            if (result.Ok && confirmed.Count > 0)
            {
                App.State.Applied = confirmed;
                // Selection is preserved; confirmed channels do
                // not replace the user's zones. The applied look
                // itself is the profile's, so the draft snapshot
                // no longer describes confirmed truth.
                App.State.Snapshot = null;
                App.State.ConfirmedDraftSignature = null;
                App.State.ConfirmedApplyComplete = false;
                App.State.Truth.MarkConfirmedStale();
                var partial = confirmed.Count < channels.Length ||
                    result.SkippedChannels.Count > 0;
                App.State.LastApplyOk = !partial;
                App.State.LastApplyMessage = partial
                    ? $"Profile \"{match}\" applied to " +
                      $"{confirmed.Count} of {channels.Length} " +
                      "channels \u2014 the rest were not confirmed"
                    : $"Profile \"{match}\" applied";
                AppController.Notify();
            }
            else
            {
                // Failure is surfaced, never silent; the write
                // is not repeated by the next poll for the same
                // foreground app.
                App.State.LastApplyOk = false;
                App.State.LastApplyMessage =
                    $"Profile \"{match}\" was not applied";
                App.State.Banner = new BannerMessage(
                    "Auto-profile not applied",
                    result.Error ??
                    "The Neuro Engine did not confirm the profile.",
                    Retry: result.BackendUnavailable);
                DiagnosticsLog.Write(LogSeverity.Warning,
                    "auto-profile",
                    $"profile apply not confirmed: {result.Error}");
                AppController.Notify();
            }
        }
        catch (Exception ex)
        {
            // Foreground polling is best-effort, but not silent.
            DiagnosticsLog.Write(LogSeverity.Warning,
                "auto-profile", $"poll failed: {ex.Message}");
        }
        finally
        {
            Interlocked.Exchange(ref _pollRunning, 0);
        }
    }
}
