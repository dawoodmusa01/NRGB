namespace NrgbWinUI.Models;

/// <summary>Availability of the lighting device, as one word.</summary>
public enum DeviceAvailability
{
    /// <summary>No detect has run yet; nothing is claimed.</summary>
    Unknown,
    /// <summary>Exact verified controller present, channels authorised.</summary>
    Available,
    /// <summary>Engine answered; no supported controller present.</summary>
    NotDetected,
    /// <summary>Previously selected channels are no longer authorised.</summary>
    Disappeared,
    /// <summary>Conflict / safe mode: writes paused.</summary>
    ConflictPaused,
    /// <summary>Neuro Engine process/channel unavailable.</summary>
    BackendUnavailable
}

/// <summary>
/// The unified authoritative state snapshot (P1 audit): one
/// immutable view joining device, availability, detection,
/// capability, power, applied-vs-draft, channels, apply/pending,
/// connection and error. It is built only from AppState (the
/// single state owner), LightingTruth (confirmed/requested/saved),
/// LightingPowerMachine (power) and the last DetectResult
/// (engine report). Pages/services must not keep private copies
/// of any of these facts; if a fact is not in here, it is not
/// authoritative. Building a snapshot never sends a command and
/// never mutates state.
/// </summary>
public sealed record AuthoritativeState(
    DeviceAvailability Availability,
    bool DetectionAnswered,
    bool ControllerPresent,
    bool SafeMode,
    bool BackendUnavailable,
    string? ControllerVid,
    string? ControllerPid,
    IReadOnlyList<string> AuthorisedChannels,
    IReadOnlyList<string> SelectedChannels,
    IReadOnlyList<string> UnavailableSelectedChannels,
    IReadOnlyList<string> AppliedChannels,
    bool ConfirmedStale,
    AppliedSnapshot? Confirmed,
    AppliedSnapshot? Saved,
    LightingPhase Phase,
    bool RequestPending,
    bool Applying,
    string? PendingOperation,
    LightingPowerState PowerState,
    bool? LastConfirmedPowerOn,
    EffectId DraftEffect,
    string DraftColor,
    int DraftBrightness,
    int DraftSpeed,
    bool? LastApplyOk,
    string? LastApplyMessage,
    EngineErrorKind ErrorKind,
    string? BannerTitle,
    NavId CurrentPage)
{
    /// <summary>True only when a write may even be attempted:
    /// available device, no conflict, nothing already pending.
    /// SafetyGate still re-checks every write in the service.</summary>
    public bool MayAttemptWrite =>
        Availability == DeviceAvailability.Available &&
        !Applying && !RequestPending;

    public string AvailabilityLabel => Availability switch
    {
        DeviceAvailability.Available => "Controller available",
        DeviceAvailability.NotDetected => "Controller not detected",
        DeviceAvailability.Disappeared =>
            "Previously selected zones are unavailable; " +
            "your selection is kept and nothing will be written " +
            "to them until they are detected again",
        DeviceAvailability.ConflictPaused =>
            "Safe mode is on; lighting writes are paused",
        DeviceAvailability.BackendUnavailable =>
            "Neuro Engine unavailable; lighting controls are disabled",
        _ => "Checking the controller"
    };
}

public static class AuthoritativeStateBuilder
{
    public static AuthoritativeState From(
        AppState s, string? pendingOperation = null)
    {
        var detect = s.Detect;
        var authorised = s.EnabledChannels;
        var unavailable = s.Selected
            .Where(c => !authorised.Contains(c, StringComparer.Ordinal))
            .Distinct(StringComparer.Ordinal).ToList();
        var availability =
            detect is null ? DeviceAvailability.Unknown
            : detect.BackendUnavailable
                ? DeviceAvailability.BackendUnavailable
            : detect.SafeMode ? DeviceAvailability.ConflictPaused
            : !detect.ControllerPresent
                ? DeviceAvailability.NotDetected
            : unavailable.Count > 0 && authorised.Count == 0
                ? DeviceAvailability.Disappeared
            : DeviceAvailability.Available;
        return new AuthoritativeState(
            availability,
            DetectionAnswered: detect is not null,
            ControllerPresent: s.ControllerPresent,
            SafeMode: s.SafeMode,
            BackendUnavailable: s.BackendUnavailable,
            ControllerVid: detect?.ControllerVid,
            ControllerPid: detect?.ControllerPid,
            AuthorisedChannels: authorised.ToList(),
            SelectedChannels: s.Selected.ToList(),
            UnavailableSelectedChannels: unavailable,
            AppliedChannels: s.Applied.ToList(),
            ConfirmedStale: s.Truth.ConfirmedStale,
            Confirmed: s.Truth.Confirmed,
            Saved: s.Truth.Saved,
            Phase: s.Truth.Phase,
            RequestPending: s.Truth.IsRequested,
            Applying: s.Applying,
            PendingOperation: pendingOperation,
            PowerState: s.Power.State,
            LastConfirmedPowerOn: s.Power.LastConfirmedOn,
            DraftEffect: s.Effect,
            DraftColor: s.Color,
            DraftBrightness: s.Brightness,
            DraftSpeed: s.Speed,
            LastApplyOk: s.LastApplyOk,
            LastApplyMessage: s.LastApplyMessage,
            ErrorKind: detect?.ErrorKind ?? EngineErrorKind.None,
            BannerTitle: s.Banner?.Title,
            CurrentPage: s.CurrentPage);
    }
}

/// <summary>Result of reconciling a fresh detect with prior state.</summary>
public sealed record DetectReconciliation(
    List<string> Selected,
    List<string> UnavailableSelected,
    bool SelectionInitialised,
    bool ConfirmedPreserved,
    bool ConfirmedStale,
    string? Explanation);

/// <summary>
/// Retry-detection reconciliation (P1). A fresh detect — boot,
/// Retry Detection, reconnect, resume — must preserve the user's
/// selection, confirmed state, draft, profiles, power and page.
/// It only refreshes what the engine now authorises:
///
/// - First detect ever (selection never initialised): select the
///   engine-authorised channels, as before.
/// - Every later detect: the selection is kept exactly, including
///   channels that disappeared. Disappeared channels are reported
///   unavailable, are never written (SafetyGate refuses any
///   unauthorised channel whole), and become usable again by
///   themselves when a later detect authorises them again —
///   no re-selection and no automatic re-apply.
/// - Confirmed state is preserved while its channels stay
///   authorised; when they disappear or the backend/conflict
///   intervenes it becomes last-known (stale), never silently
///   deleted and never presented as current.
/// - Draft fields, power state, profiles and current page are
///   not touched here at all.
/// </summary>
public static class DetectReconciler
{
    public static DetectReconciliation Reconcile(
        bool selectionInitialised,
        IReadOnlyList<string> previousSelected,
        IReadOnlyList<string>? confirmedChannels,
        DetectResult result)
    {
        var authorised = CapabilityModel.EnabledChannels(result);
        List<string> selected;
        var initialised = selectionInitialised;
        if (!selectionInitialised)
        {
            selected = authorised.ToList();
            // Only a detect that actually answered with a
            // controller initialises the selection; a failed
            // first detect must not freeze an empty selection
            // as "the user's choice".
            initialised = result.Ok && result.ControllerPresent &&
                          !result.BackendUnavailable;
        }
        else
        {
            selected = previousSelected
                .Distinct(StringComparer.Ordinal).ToList();
        }
        var unavailable = selected
            .Where(c => !authorised.Contains(c, StringComparer.Ordinal))
            .ToList();
        var confirmed = confirmedChannels ?? Array.Empty<string>();
        var confirmedPreserved = confirmed.Count > 0 &&
            result.Ok && !result.BackendUnavailable &&
            !result.SafeMode && result.ControllerPresent &&
            confirmed.All(c =>
                authorised.Contains(c, StringComparer.Ordinal));
        var explanation = unavailable.Count == 0
            ? null
            : "Some previously selected zones are not available " +
              "right now. Your selection is kept; nothing will " +
              "be written to those zones until they are " +
              "detected again.";
        return new DetectReconciliation(
            selected, unavailable, initialised,
            confirmedPreserved,
            ConfirmedStale: confirmed.Count > 0 && !confirmedPreserved,
            explanation);
    }
}
