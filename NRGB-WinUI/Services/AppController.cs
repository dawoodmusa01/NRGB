using NrgbWinUI.Models;

namespace NrgbWinUI.Services;

/// <summary>
/// Honest state changes: the UI only claims what the Neuro Engine
/// confirmed. Failure rolls the selection back and shows the reason.
///
/// Power and Apply are different operations (Dawood, 2026-12-15):
/// - Power On restores the last engine-confirmed look (or the
///   seeded saved look, or — only when nothing has ever been
///   confirmed — the validated current draft, which is then the
///   only intended config there is). It never commits an
///   arbitrary unconfirmed draft over a confirmed look.
/// - Power Off is a safe disable that preserves the last look,
///   the selection and profiles.
/// - Apply writes the current draft and is allowed only from
///   ConfirmedOn; it never turns lighting on silently.
/// Both confirm only from backend appliedChannels. The single
/// authoritative power state is App.State.Power; every page
/// reads it, and navigation preserves it.
/// </summary>
public static class AppController
{
    public static event Action? StateChanged;

    /// <summary>The single serial queue owning detect / apply /
    /// deselect-restore / profile-apply ordering (P1). One
    /// operation at a time; see OperationQueue for the
    /// cancellation limitation (queued = zero-write cancel,
    /// started = awaited, never abandoned or repeated).</summary>
    public static OperationQueue Queue { get; } = new();

    /// <summary>Notify subscribers, isolating a throwing
    /// subscriber so it can never break the operation that
    /// changed state or wedge Applying/pending flags.</summary>
    private static System.Threading.Timer? _coalesceTimer;
    private static readonly object _coalesceLock = new();

    /// <summary>Slider-drag notify: coalesces a burst of ticks into
    /// one StateChanged ~120ms after the last tick, so pages do not
    /// rebuild (ghost/layout shift) on every drag tick. Preview
    /// strips re-read App.State every frame, so motion stays live.</summary>
    public static void NotifyCoalesced()
    {
        lock (_coalesceLock)
        {
            _coalesceTimer ??= new System.Threading.Timer(
                _ => Notify(), null,
                System.Threading.Timeout.Infinite,
                System.Threading.Timeout.Infinite);
            _coalesceTimer.Change(120,
                System.Threading.Timeout.Infinite);
        }
    }

    public static void Notify()
    {
        lock (_coalesceLock)
        {
            _coalesceTimer?.Change(
                System.Threading.Timeout.Infinite,
                System.Threading.Timeout.Infinite);
        }
        var handlers = StateChanged;
        if (handlers is null) return;
        foreach (var handler in handlers.GetInvocationList())
        {
            try { ((Action)handler)(); }
            catch (Exception ex)
            {
                DiagnosticsLog.Write(LogSeverity.Warning, "state",
                    $"state subscriber failed: {ex.Message}");
            }
        }
    }

    /// <summary>Recompute unavailable-selected from the last
    /// detect. Selection itself is never changed here.</summary>
    public static void RefreshUnavailableSelected()
    {
        var s = App.State;
        var authorised = s.EnabledChannels;
        s.UnavailableSelected = s.Selected
            .Where(c => !authorised.Contains(c, StringComparer.Ordinal))
            .Distinct(StringComparer.Ordinal).ToList();
    }

    /// <summary>
    /// Lifecycle/device event at the UI-state layer: confirmed
    /// truth is cleared when the decision requires it, saved state
    /// survives, capabilities refresh only via a fresh detect, and
    /// nothing is auto-reapplied. Requested vs confirmed stays
    /// separate; an uncertain in-flight write is never repeated.
    /// Power truth follows the same rule: after a disconnect or
    /// resume the state is Unknown/Unavailable until a command or
    /// a preserved redetect re-confirms it.
    /// </summary>
    public static async Task HandleLifecycleAsync(LifecycleEvent evt)
    {
        var s = App.State;
        var decision = App.Engine.OnLifecycleEvent(
            evt, busy: s.Applying || s.PowerBusy);
        if (decision.ClearConfirmed)
        {
            DeviceIntelligenceService.InvalidateCache();
            // Confirmed becomes last-known (stale), never deleted;
            // selection, draft, profiles and page are preserved.
            // Disappeared zones stay selected-but-unavailable and
            // recover on a later detect with no re-apply.
            s.Truth.ResetForRedetect();
            s.UnavailableSelected = s.Selected.ToList();
            s.Power.ResetForRedetect(
                controllable: s.EnabledChannels.Count > 0,
                unavailableReason: UnavailableReason(s));
        }
        s.Banner = new BannerMessage(
            AccessibilityContract.ErrorAnnouncement(
                App.Engine.LastErrorKind, null),
            decision.TextLabel, Retry: decision.RequireRedetect);
        Notify();
        if (evt is LifecycleEvent.Resume or LifecycleEvent.DeviceArrived
            or LifecycleEvent.FastStartup)
            await BootAsync();
    }

    /// <summary>
    /// Page-change cleanup contract: leaving a page must not leak
    /// subscriptions, timers or in-flight UI work. Pages already
    /// unsubscribe StateChanged on Unloaded; this is the service
    /// side of the contract (no timers/redraw loops live here, and
    /// a page change never sends a lighting command). The power
    /// state lives in App.State, so navigation preserves it
    /// exactly, including a pending or error state.
    /// </summary>
    public static void OnPageChanged(NavId page)
    {
        App.State.CurrentPage = page;
        DiagnosticsLog.Write(LogSeverity.Debug, "navigation",
            $"page {page}");
        // Navigation persistence contract: remember the page
        // (validated, atomic, bounded). Restoring it at launch
        // is the shell's one-line hook; see docs P2.
        WindowStateStore.SavePage(page);
    }

    /// <summary>Why power is unavailable right now, in words.
    /// Null when at least one channel is controllable.</summary>
    public static string? UnavailableReason(AppState s)
    {
        if (s.Detect is null)
            return "Detecting the controller\u2026";
        if (s.BackendUnavailable)
            return "The Neuro Engine is unavailable, so lighting " +
                   "cannot be controlled right now.";
        if (s.SafeMode)
            return "Safe mode is on: another lighting program may " +
                   "be controlling this device, so lighting " +
                   "commands are paused.";
        if (!s.ControllerPresent)
            return "No supported motherboard controller was detected.";
        if (s.EnabledChannels.Count == 0)
            return "No controllable lighting channel was authorised. " +
                   "Detected-only devices (RAM, GPU, peripherals " +
                   "awaiting capture) are never written.";
        return null;
    }

    /// <summary>Detect (boot / Retry Detection / reconnect),
    /// serialised through the operation queue so it can never
    /// interleave with an in-flight apply. Retry preserves
    /// selection, confirmed state, draft, profiles, power look
    /// and page; it only refreshes authorisation. Nothing is
    /// re-applied automatically.</summary>
    public static async Task BootAsync()
    {
        var outcome = await Queue.RunAsync("detect", BootCoreAsync);
        if (outcome == OperationOutcome.QueueFull)
        {
            App.State.Banner = new BannerMessage(
                "Too many operations queued",
                "Wait for the current lighting operation to " +
                "finish, then check again. Nothing was sent.",
                Retry: true);
            Notify();
        }
    }

    private static async Task BootCoreAsync()
    {
        var s = App.State;
        DetectResult result;
        try
        {
            result = await App.Engine.DetectAsync();
        }
        catch (Exception ex)
        {
            // DetectAsync is designed not to throw; if it ever
            // does, state stays preserved and the failure is
            // shown, never swallowed.
            DiagnosticsLog.Write(LogSeverity.Error, "detect",
                $"detect failed: {ex.Message}");
            s.Truth.MarkConfirmedStale();
            s.Banner = new BannerMessage(
                "Controller check failed",
                "The Neuro Engine could not be checked. Your " +
                "selection and saved look are kept; nothing " +
                "was sent.", Retry: true);
            Notify();
            return;
        }
        DeviceIntelligenceService.InvalidateCache();
        s.Detect = result;
        _ = DeviceIntelligenceService.Discover(result);
        var reconciliation = DetectReconciler.Reconcile(
            s.SelectionInitialised, s.Selected,
            s.Truth.Confirmed?.Channels, result);
        s.Selected = reconciliation.Selected;
        s.UnavailableSelected = reconciliation.UnavailableSelected;
        s.SelectionInitialised = reconciliation.SelectionInitialised;
        // Conflict state follows this detect, and only this
        // detect. Confirmed state is preserved while its
        // channels stay authorised and becomes last-known
        // (stale) otherwise; it is never deleted by a detect.
        // The engine does not report power state, so power is
        // Unknown when channels are controllable and
        // Unavailable when they are not; the last confirmed
        // look survives for turn-on.
        if (result.SafeMode) s.Truth.MarkConflict();
        else
        {
            s.Truth.ClearConflict();
            if (reconciliation.ConfirmedPreserved)
                s.Truth.MarkConfirmedCurrent();
            else
                s.Truth.MarkConfirmedStale();
        }
        // Power follows the same preservation: a confirmed
        // snapshot whose channels stay authorised keeps
        // ConfirmedOn across Retry Detection; otherwise the
        // honest state is Unknown/Unavailable and the last
        // confirmed look survives for turn-on.
        if (reconciliation.ConfirmedPreserved &&
            s.Truth.Confirmed is not null &&
            s.EnabledChannels.Count > 0)
            s.Power.ConfirmOn(
                s.Power.LastConfirmedLook ??
                PowerLook.FromDraft(s, s.Truth.Confirmed.Channels),
                s.Truth.Confirmed.Channels);
        else
            s.Power.ResetForRedetect(
                controllable: s.EnabledChannels.Count > 0,
                unavailableReason: UnavailableReason(s));
        // Applied/Snapshot mirrors follow confirmed truth only.
        s.Applied = s.Truth.Confirmed?.Channels.ToList()
                    ?? new List<string>();
        s.Snapshot = s.Truth.Confirmed;
        if (s.Snapshot is null)
        {
            s.ConfirmedDraftSignature = null;
            s.ConfirmedApplyComplete = false;
        }

        if (result.SafeMode)
            s.Banner = new BannerMessage("Safe mode is on",
                result.SafeModeWarning ??
                "Another lighting program may be controlling this device. Close it fully, then check again.",
                Retry: true);
        else if (result.BackendUnavailable)
            s.Banner = new BannerMessage("Controller not detected",
                result.Error ?? result.StatusMessage, Retry: true);
        else if (!result.ControllerPresent)
            s.Banner = new BannerMessage("Controller not detected",
                reconciliation.Explanation ??
                result.StatusMessage ?? "No supported motherboard controller was found.",
                Retry: true);
        else if (reconciliation.Explanation is not null)
            s.Banner = new BannerMessage(
                "Some zones are unavailable",
                reconciliation.Explanation, Retry: true);
        else
            s.Banner = null;

        Notify();
    }

    private enum ApplyPurpose { UserApply, PowerOn }

    private sealed record ApplyOutcome(
        bool Confirmed, bool Partial, ApplyResult? Result,
        string? Refusal);

    /// <summary>
    /// User Apply: writes the current draft to the selected
    /// controllable zones. Allowed only from ConfirmedOn — from
    /// ConfirmedOff the refusal is "Turn lighting on before
    /// applying" and nothing is sent; Apply never turns lighting
    /// on silently.
    /// </summary>
    public static async Task ApplyAsync(
        OwnerOperationContext ownerContext,
        string[]? channelOverride = null, string[]? newlyAdded = null,
        CancellationToken cancellationToken = default) =>
        await ApplyCoreAsync(channelOverride, newlyAdded,
            ApplyPurpose.UserApply, lookOverride: null,
            ownerContext, cancellationToken);

    private static async Task<ApplyOutcome> ApplyCoreAsync(
        string[]? channelOverride, string[]? newlyAdded,
        ApplyPurpose purpose, PowerLook? lookOverride,
        OwnerOperationContext ownerContext,
        CancellationToken cancellationToken = default)
    {
        ApplyOutcome? outcome = null;
        var queued = await Queue.RunAsync(
            purpose == ApplyPurpose.PowerOn ? "power-on apply" : "apply",
            async () =>
            {
                try
                {
                    outcome = await ApplyCoreInnerAsync(
                        channelOverride, newlyAdded, purpose,
                        lookOverride, ownerContext, cancellationToken);
                }
                catch (Exception ex)
                {
                    // Lock/flag release on every path: a throwing
                    // apply can never wedge Applying or leave a
                    // request pending forever. The write, if it
                    // was sent, is uncertain and never repeated.
                    var s = App.State;
                    s.Applying = false;
                    s.ConfirmedApplyComplete = false;
                    s.Truth.FailCurrent(ex.Message);
                    s.LastApplyOk = false;
                    s.LastApplyMessage = "Apply failed";
                    s.Banner = new BannerMessage(
                        "Could not apply lighting",
                        "The lighting command did not complete " +
                        "and was not repeated. Check the " +
                        "connection, then detect again.",
                        Retry: true);
                    DiagnosticsLog.Write(LogSeverity.Error,
                        "apply", $"apply failed: {ex.Message}");
                    Notify();
                    outcome = new ApplyOutcome(false, false, null,
                        s.Banner.Detail);
                }
            }, cancellationToken);
        if (queued == OperationOutcome.CancelledBeforeStart)
        {
            var s = App.State;
            s.LastApplyOk = false;
            s.LastApplyMessage =
                "Apply cancelled \u2014 nothing was sent";
            Notify();
            return new ApplyOutcome(false, false, null,
                s.LastApplyMessage);
        }
        if (queued == OperationOutcome.QueueFull)
        {
            var s = App.State;
            s.LastApplyOk = false;
            s.LastApplyMessage =
                "Too many operations queued \u2014 nothing was sent";
            s.Banner = new BannerMessage(
                "Too many operations queued",
                "Wait for the current lighting operation to " +
                "finish. Nothing was sent.", Retry: false);
            Notify();
            return new ApplyOutcome(false, false, null,
                s.LastApplyMessage);
        }
        return outcome ?? new ApplyOutcome(false, false, null,
            "The lighting operation did not run; nothing was sent.");
    }

    private static async Task<ApplyOutcome> ApplyCoreInnerAsync(
        string[]? channelOverride, string[]? newlyAdded,
        ApplyPurpose purpose, PowerLook? lookOverride,
        OwnerOperationContext ownerContext,
        CancellationToken cancellationToken = default)
    {
        var s = App.State;
        if (s.Applying)
            return new ApplyOutcome(false, false, null,
                "An apply is already in progress.");
        // Cancellation before anything is sent is a clean zero-write
        // cancel. Once a request is sent it is never abandoned or
        // repeated: the engine answer is awaited and recorded, so
        // requested/confirmed truth can never desync.
        if (cancellationToken.IsCancellationRequested)
        {
            s.LastApplyOk = false;
            s.LastApplyMessage = "Apply cancelled \u2014 nothing was sent";
            Notify();
            return new ApplyOutcome(false, false, null,
                s.LastApplyMessage);
        }
        // Power gate: Apply is not a power switch.
        if (purpose == ApplyPurpose.UserApply && !s.Power.CanApply)
        {
            var reason = s.Power.State switch
            {
                LightingPowerState.ConfirmedOff =>
                    "Turn lighting on before applying",
                LightingPowerState.TurningOn =>
                    "Lighting is still turning on; wait for it to " +
                    "finish before applying.",
                LightingPowerState.TurningOff =>
                    "Lighting is still turning off; wait for it to " +
                    "finish before applying.",
                LightingPowerState.Error =>
                    "The last power change failed. Retry it from " +
                    "the lighting power control before applying.",
                LightingPowerState.Unavailable =>
                    UnavailableReason(s) ??
                    "Lighting is unavailable right now.",
                _ => "The lighting state is unknown. Turn lighting " +
                     "on from the power control before applying."
            };
            s.LastApplyOk = false;
            s.LastApplyMessage = reason;
            s.Banner = new BannerMessage(
                s.Power.State == LightingPowerState.ConfirmedOff
                    ? "Turn lighting on before applying"
                    : "Apply not sent",
                reason, Retry: s.BackendUnavailable);
            Notify();
            return new ApplyOutcome(false, false, null, reason);
        }
        if (s.SafeMode)
        {
            s.LastApplyOk = false;
            s.Banner = new BannerMessage("Safe mode is on",
                s.Detect?.SafeModeWarning ?? "Lighting commands are paused until the conflict resolves.",
                Retry: true);
            Notify();
            return new ApplyOutcome(false, false, null,
                s.Banner.Detail);
        }
        var channels = (channelOverride ?? s.Selected.ToArray())
            .Distinct(StringComparer.Ordinal).ToArray();
        if (channels.Length == 0)
        {
            // Zero controllable selected is explained, never a
            // silent no-op and never a write to a detected-only
            // device.
            var reason = s.Selected.Count == 0
                ? "Select a device zone first. Only zones the " +
                  "Neuro Engine authorised can be controlled."
                : "None of the selected zones is controllable " +
                  "right now. Detected-only devices are never " +
                  "written, so nothing was sent.";
            s.LastApplyOk = false;
            s.Banner = new BannerMessage("Nothing to apply to",
                reason, Retry: false);
            Notify();
            return new ApplyOutcome(false, false, null, reason);
        }

        // Only engine-authorised channels may be written. An
        // unauthorised channel refuses the whole apply; channels
        // are never silently dropped or substituted.
        var authorised = s.EnabledChannels;
        if (channels.Any(c => !authorised.Contains(c)))
        {
            s.LastApplyOk = false;
            s.Banner = new BannerMessage("Zone not authorised",
                "Only zones the Neuro Engine authorised can be " +
                "controlled, so nothing was sent.",
                Retry: false);
            Notify();
            return new ApplyOutcome(false, false, null,
                s.Banner.Detail);
        }

        var look = lookOverride ?? PowerLook.FromDraft(s, channels);
        // Capture the exact draft being sent, at request time:
        // an edit made while this apply is in flight must flip
        // Apply back to "Apply to device", never read "Applied".
        // A power-on restore only counts when the restored look
        // is the current draft.
        var requestedSignature = ApplyButtonLogic.DraftSignature(s);
        var lookMatchesDraft = lookOverride is null ||
            (look.Effect == s.Effect && look.Color == s.Color &&
             look.Brightness == s.Brightness &&
             look.Speed == s.Speed &&
             look.ColourSaturation == s.ColourSaturation &&
             look.ColourLightness == s.ColourLightness &&
             look.Gamma == s.Gamma && look.RedGain == s.RedGain &&
             look.GreenGain == s.GreenGain &&
             look.BlueGain == s.BlueGain &&
             look.ExactColourMode == s.ExactColourMode);

        // The exact look being sent is validated whole: draft
        // ranges for a user apply, stored-look ranges for a
        // power-on restore. Never clamped, never repaired.
        var lookError = lookOverride is null
            ? EffectRegistry.DraftError(s)
            : look.ValidationError();
        if (lookError is not null)
        {
            s.LastApplyOk = false;
            s.Banner = new BannerMessage("Lighting not applied",
                lookError, Retry: false);
            Notify();
            return new ApplyOutcome(false, false, null, lookError);
        }

        // Capability comes from the backend report via the single
        // registry. An effect the engine does not offer is
        // preview-only: labelled, disabled, and never sent under
        // a guessed or substituted name.
        var capability = s.Capability(look.Effect);
        if (!capability.Enabled || capability.BackendName is null)
        {
            var label = AppState.EffectLabel(look.Effect);
            s.LastApplyOk = false;
            s.Banner = new BannerMessage("Effect not available",
                $"{label} is preview only \u2014 " +
                "the Neuro Engine does not offer it on this " +
                "hardware, so nothing was sent.",
                Retry: false);
            Notify();
            return new ApplyOutcome(false, false, null,
                s.Banner.Detail);
        }

        s.Applying = true;
        s.ConfirmedApplyComplete = false;
        s.Banner = null;
        // Requested state: explicitly not success until the engine
        // confirms this exact generation.
        var request = s.Truth.BeginRequest(
            look.Effect, look.Color, look.Brightness, look.Speed,
            enabled: true, channels);
        Notify();

        ApplyResult result;
        try
        {
            // BackendName was required non-null by the
            // capability gate above.
            DiagnosticsLog.Write(LogSeverity.Info, "apply",
                $"payload channels=[{string.Join(",", channels)}] " +
                $"effect={look.Effect} colour={look.Color}");
            _ = DiagnosticsLog.FlushAsync();
            result = await App.Engine.ApplyAsync(
                channels, capability.BackendName!, look.Color,
                look.Brightness, look.Speed, s, ownerContext, look);
        }
        finally
        {
            s.Applying = false;
        }
        var partial = result.AppliedChannels.Count > 0 &&
            (result.SkippedChannels.Count > 0 ||
             result.AppliedChannels.Count < channels.Length);
        if (result.Ok && s.Truth.Confirm(request, result.AppliedChannels))
        {
            // Mirrors of confirmed state only, from the truth object.
            s.Snapshot = s.Truth.Confirmed;
            s.Applied = s.Truth.Confirmed?.Channels.ToList()
                        ?? new List<string>();
            s.Selected = s.Selected.Where(c => !result.SkippedChannels.Contains(c)).ToList();
            if (lookMatchesDraft)
                s.ConfirmedDraftSignature = requestedSignature;
            // "Applied" only after a full confirmation; a
            // partial or safe-mode result keeps Apply enabled
            // as "Apply to device" for a retry.
            s.ConfirmedApplyComplete = !partial && !result.SafeMode &&
                lookMatchesDraft;
            s.LastApplyOk = !partial && !result.SafeMode;
            s.LastApplyMessage = partial
                ? $"Applied to {result.AppliedChannels.Count} of " +
                  $"{channels.Length} channels \u2014 the rest were not confirmed"
                : $"Applied to {result.AppliedChannels.Count} channel{(result.AppliedChannels.Count == 1 ? "" : "s")}";
            if (purpose == ApplyPurpose.UserApply)
                s.Power.NoteConfirmedOn(look, result.AppliedChannels);
            if (result.SafeMode)
            {
                // Confirmed state becomes last-known only; further
                // writes stay paused until a fresh conflict-free detect.
                s.Truth.MarkConflict();
                if (purpose == ApplyPurpose.UserApply)
                    s.Power.MarkUnavailable(
                        "Safe mode is on: lighting commands are " +
                        "paused until the conflict resolves.");
                s.Banner = new BannerMessage("Safe mode is on",
                    "Commands are paused until the conflict resolves.", Retry: true);
            }
            Notify();
            return new ApplyOutcome(true, partial, result, null);
        }

        // Failed/stale/conflict answer: confirmed truth is
        // untouched and the request is never shown as success.
        // No automatic retry of the hardware operation.
        if (result.SafeMode) s.Truth.MarkConflict();
        else s.Truth.Fail(request, result.Error);
        if (newlyAdded is not null)
            s.Selected = s.Selected.Except(newlyAdded).ToList();
        // A failed apply never reads "Applied".
        s.ConfirmedApplyComplete = false;
        s.LastApplyOk = false;
        s.LastApplyMessage = "Apply failed";
        s.Banner = new BannerMessage("Could not apply lighting",
            result.Error, Retry: result.BackendUnavailable);
        Notify();
        return new ApplyOutcome(false, partial, result,
            result.Error ?? "The Neuro Engine did not confirm " +
            "the lighting change.");
    }

    /// <summary>
    /// Zone selected/deselected. Selection is local only and has
    /// no connection to the lighting power button: selecting an
    /// ARGB header never writes and never turns lighting on.
    /// Only the power button turns lighting on/off, and only an
    /// explicit Apply (while confirmed on) writes a look.
    /// </summary>
    public static Task SelectChannelsAsync(string[] channels)
    {
        var s = App.State;
        var authorised = s.EnabledChannels;
        var newlyAdded = channels
            .Where(c => authorised.Contains(c) && !s.Selected.Contains(c))
            .ToArray();
        if (newlyAdded.Length == 0) return Task.CompletedTask;
        s.Selected.AddRange(newlyAdded);
        s.SelectionInitialised = true;
        RefreshUnavailableSelected();
        s.LastApplyMessage = s.Power.State ==
                LightingPowerState.ConfirmedOff
            ? "Selected \u2014 turn lighting on to light it."
            : "Selected \u2014 selection alone sends nothing.";
        Notify();
        return Task.CompletedTask;
    }

    public static Task DeselectChannelsAsync(string[] channels)
    {
        var s = App.State;
        s.Selected = s.Selected
            .Where(c => !channels.Contains(c)).ToList();
        s.SelectionInitialised = true;
        RefreshUnavailableSelected();
        s.LastApplyMessage =
            "Deselected \u2014 its current light stays as-is; " +
            "nothing was sent to it or to other channels.";
        Notify();
        return Task.CompletedTask;
    }

    // ---------- lighting power ----------

    /// <summary>Transport-level failure: no reliable confirmation
    /// exists, so the honest state is Unknown (never a restored
    /// claim, never a repeated write). Explicit refusals and
    /// partial confirmations are Error instead.</summary>
    private static bool IsTransportFailure(ApplyResult result) =>
        result.BackendUnavailable ||
        result.ErrorKind is EngineErrorKind.Timeout
            or EngineErrorKind.Crash
            or EngineErrorKind.MalformedResponse
            or EngineErrorKind.OversizedResponse
            or EngineErrorKind.Cancelled;

    /// <summary>
    /// The power control's one entry point. ConfirmedOn turns
    /// off, ConfirmedOff/Unknown turn on, Error retries only the
    /// failed direction, and pending/unavailable clicks are
    /// refused by the machine — repeated clicks can never queue
    /// a second hardware command.
    /// </summary>
    public static async Task TogglePowerAsync()
    {
        var s = App.State;
        if (s.Applying || s.PowerBusy) return;
        switch (s.Power.ClickDirection)
        {
            case PowerDirection.On:
                await PowerOnAsync(ownerContext:
                    OwnerOperationContext.Explicit("power-button"));
                break;
            case PowerDirection.Off:
                await PowerOffAsync(
                    OwnerOperationContext.Explicit("power-button"));
                break;
            default:
                // Pending or unavailable: say why, send nothing.
                if (s.Power.State == LightingPowerState.Unavailable)
                {
                    s.Banner = new BannerMessage(
                        "Lighting unavailable",
                        UnavailableReason(s), Retry: true);
                    Notify();
                }
                break;
        }
    }

    /// <summary>
    /// Turn lighting on with the intended config only: the last
    /// engine-confirmed look if one exists, else the seeded
    /// saved look, else the validated current draft. Device,
    /// channels, safety and the effect draft are all validated
    /// before anything is sent, and ConfirmedOn is entered only
    /// when the backend confirms every intended channel in
    /// appliedChannels. A partial confirmation is an error with
    /// the confirmed subset recorded, never a full success.
    /// </summary>
    public static async Task PowerOnAsync(
        PowerLook? intended = null,
        OwnerOperationContext? ownerContext = null)
    {
        var s = App.State;
        if (s.Applying || s.PowerBusy) return;
        var authorised = s.EnabledChannels;
        if (authorised.Count == 0)
        {
            s.Power.MarkUnavailable(UnavailableReason(s) ??
                "No controllable lighting channel is available.");
            s.Banner = new BannerMessage("Lighting unavailable",
                UnavailableReason(s), Retry: true);
            Notify();
            return;
        }

        var look = intended ?? s.Power.LastConfirmedLook ??
                   s.Power.IntendedLook;
        // Channels: ONLY the channels whose sync toggle is
        // enabled right now (Selected), intersected with the
        // authorised list. A restored look must never light a
        // channel the user disabled, and there is no
        // fall-back to every authorised channel (Dawood bug,
        // 2026-12-17: first channel on, light also applied to
        // the second). No enabled channel = no payload, with
        // a clear message.
        var channels = s.Selected
            .Where(authorised.Contains)
            .Distinct(StringComparer.Ordinal).ToArray();
        if (channels.Length == 0)
        {
            s.Banner = new BannerMessage("No channel enabled",
                "Turn on a channel toggle first. Nothing was sent.",
                Retry: false);
            s.LastApplyMessage =
                "No channel enabled \u2014 nothing was sent.";
            Notify();
            return;
        }
        look ??= PowerLook.FromDraft(s, channels);
        look = look with { Channels = channels };

        if (!s.Power.Begin(PowerDirection.On)) return;
        var generation = s.Power.Generation;
        s.Banner = null;
        Notify();

        var outcome = await ApplyCoreAsync(channels, newlyAdded: null,
            ApplyPurpose.PowerOn, look,
            ownerContext ?? OwnerOperationContext.None);
        // A lifecycle/redetect reset during the command wins:
        // this answer no longer describes current truth.
        if (s.Power.Generation != generation ||
            s.Power.State != LightingPowerState.TurningOn)
        {
            Notify();
            return;
        }

        if (outcome.Confirmed && !outcome.Partial &&
            outcome.Result is not null)
        {
            s.Power.ConfirmOn(look, outcome.Result.AppliedChannels);
            s.LastApplyOk = true;
            s.LastApplyMessage = "Lighting on";
            s.Banner = null;
        }
        else if (outcome.Confirmed && outcome.Partial &&
                 outcome.Result is not null)
        {
            // Some channels confirmed lit, the rest not: record
            // exactly the confirmed subset and offer a safe retry
            // of turn-on. Never claim the whole look is on.
            var reason =
                $"Only {outcome.Result.AppliedChannels.Count} of " +
                $"{channels.Length} channels were confirmed on; " +
                "the rest were not confirmed.";
            s.Power.Fail(PowerDirection.On, reason);
            s.LastApplyOk = false;
            s.LastApplyMessage = "Lighting partly on";
            s.Banner = new BannerMessage(
                "Could not turn all lighting on", reason,
                Retry: false);
        }
        else if (outcome.Result is not null &&
                 IsTransportFailure(outcome.Result))
        {
            // No reliable confirmation: Unknown, last confirmed
            // preserved as last-known, nothing repeated.
            s.Power.MarkUnknown(outcome.Refusal);
            s.LastApplyOk = false;
            s.Banner = new BannerMessage(
                "Lighting state unknown",
                (outcome.Refusal ??
                 "The Neuro Engine did not answer.") +
                " The command was not repeated; check the " +
                "connection, then detect again.",
                Retry: true);
        }
        else if (outcome.Result?.SafeMode == true)
        {
            s.Power.MarkUnavailable(
                "Safe mode is on: lighting commands are paused " +
                "until the conflict resolves.");
            s.Banner = new BannerMessage("Safe mode is on",
                s.Detect?.SafeModeWarning ??
                "Commands are paused until the conflict resolves.",
                Retry: true);
        }
        else
        {
            var reason = outcome.Refusal ??
                "The Neuro Engine did not confirm turning lighting on.";
            s.Power.Fail(PowerDirection.On, reason);
            s.LastApplyOk = false;
            s.Banner = new BannerMessage(
                "Could not turn the lighting on", reason,
                Retry: outcome.Result?.BackendUnavailable == true);
        }
        Notify();
    }

    /// <summary>
    /// Turn lighting off: a safe disable of the confirmed-lit
    /// plus selected authorised channels. The last confirmed
    /// look, the selection and profiles are preserved, and no
    /// unconfirmed draft is committed. ConfirmedOff only when
    /// the backend confirms every intended channel; a partial
    /// off is an error with the still-lit remainder recorded.
    /// </summary>
    public static async Task PowerOffAsync(
        OwnerOperationContext? ownerContext = null)
    {
        var s = App.State;
        if (s.Applying || s.PowerBusy) return;

        // Power-off shares the same serial operation owner as detect,
        // Apply, restore and profile operations. Do not bypass the
        // queue: a power request racing a detect/apply must never
        // issue a second command concurrently to the engine.
        var queued = await Queue.RunAsync(
            "lighting-power-off",
            () => PowerOffCoreAsync(
                ownerContext ?? OwnerOperationContext.None));
        if (queued == OperationOutcome.QueueFull)
        {
            s.LastApplyOk = false;
            s.LastApplyMessage =
                "Too many operations queued — nothing was sent";
            s.Banner = new BannerMessage(
                "Lighting power-off was not started",
                "Wait for the current operation to finish, then try again. Nothing was sent.",
                Retry: false);
            Notify();
        }
        else if (queued == OperationOutcome.CancelledBeforeStart)
        {
            s.LastApplyOk = false;
            s.LastApplyMessage =
                "Lighting power-off cancelled — nothing was sent";
            Notify();
        }
    }

    private static async Task PowerOffCoreAsync(
        OwnerOperationContext ownerContext)
    {
        var s = App.State;
        // Re-check after acquiring the queue; state may have changed
        // while this request was waiting behind another operation.
        if (s.Applying || s.PowerBusy) return;
        var authorised = s.EnabledChannels;
        var channels = s.Applied.Concat(s.Selected)
            .Where(authorised.Contains)
            .Distinct(StringComparer.Ordinal).ToArray();
        if (channels.Length == 0) channels = authorised.ToArray();
        if (channels.Length == 0)
        {
            s.Power.MarkUnavailable(UnavailableReason(s) ??
                "No controllable lighting channel is available.");
            s.Banner = new BannerMessage("Lighting unavailable",
                UnavailableReason(s), Retry: true);
            Notify();
            return;
        }

        if (!s.Power.Begin(PowerDirection.Off)) return;
        var generation = s.Power.Generation;
        s.Banner = null;
        Notify();

        ApplyResult result;
        try
        {
            result = await App.Engine.PowerOffAsync(channels, s, ownerContext);
        }
        catch (Exception ex)
        {
            // The command may have reached the engine before the
            // transport failed. Do not claim OFF and do not repeat it.
            // Mark truth unknown so the user must re-detect/reconcile.
            if (s.Power.Generation == generation &&
                s.Power.State == LightingPowerState.TurningOff)
            {
                s.Power.MarkUnknown(
                    "Power-off result is uncertain: " + ex.Message);
                s.LastApplyOk = false;
                s.LastApplyMessage = "Lighting state unknown";
                s.Banner = new BannerMessage(
                    "Lighting state unknown",
                    "The power-off command did not return a reliable result. It was not repeated; check the connection, then detect again.",
                    Retry: true);
            }
            DiagnosticsLog.Write(LogSeverity.Error, "power",
                $"power-off failed with uncertain result: {ex.Message}");
            Notify();
            return;
        }
        if (s.Power.Generation != generation ||
            s.Power.State != LightingPowerState.TurningOff)
        {
            Notify();
            return;
        }

        var confirmed = result.AppliedChannels
            .Where(channels.Contains)
            .Distinct(StringComparer.Ordinal).ToList();
        if (result.Ok && confirmed.Count == channels.Length)
        {
            s.Truth.ConfirmOff();
            s.Power.ConfirmOff();
            s.Applied.Clear();
            s.Snapshot = null;
            s.ConfirmedDraftSignature = null;
            s.ConfirmedApplyComplete = false;
            s.LastApplyOk = true;
            s.LastApplyMessage = "Lighting off";
            s.Banner = null;
        }
        else if (result.Ok && confirmed.Count > 0)
        {
            // Partial off: the unconfirmed channels may still be
            // lit. Keep exactly those as applied, restore the
            // last confirmed (on) display, offer safe retry.
            var remaining = channels.Except(confirmed).ToList();
            s.Applied = s.Applied.Where(c => !confirmed.Contains(c))
                .Concat(remaining.Where(c => !s.Applied.Contains(c)))
                .Distinct(StringComparer.Ordinal).ToList();
            var reason =
                $"Only {confirmed.Count} of {channels.Length} " +
                "channels were confirmed off; the rest may " +
                "still be lit.";
            s.Power.Fail(PowerDirection.Off, reason);
            s.LastApplyOk = false;
            s.LastApplyMessage = "Lighting partly off";
            s.Banner = new BannerMessage(
                "Could not turn all lighting off", reason,
                Retry: false);
        }
        else if (IsTransportFailure(result))
        {
            s.Power.MarkUnknown(result.Error);
            s.LastApplyOk = false;
            s.Banner = new BannerMessage(
                "Lighting state unknown",
                (result.Error ?? "The Neuro Engine did not answer.") +
                " The command was not repeated; check the " +
                "connection, then detect again.",
                Retry: true);
        }
        else if (result.SafeMode)
        {
            s.Truth.MarkConflict();
            s.Power.MarkUnavailable(
                "Safe mode is on: lighting commands are paused " +
                "until the conflict resolves.");
            s.Banner = new BannerMessage("Safe mode is on",
                "Commands are paused until the conflict resolves.",
                Retry: true);
        }
        else
        {
            var reason = result.Error ??
                "The Neuro Engine did not confirm turning lighting off.";
            s.Power.Fail(PowerDirection.Off, reason);
            s.LastApplyOk = false;
            s.Banner = new BannerMessage(
                "Could not turn the lighting off", reason,
                Retry: result.BackendUnavailable);
        }
        Notify();
    }
}
