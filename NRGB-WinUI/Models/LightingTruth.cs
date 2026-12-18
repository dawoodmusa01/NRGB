namespace NrgbWinUI.Models;

/// <summary>
/// The four lighting states that must never be confused:
///
/// - Preview (draft): what the user is looking at in the UI.
///   Changing it changes nothing on the hardware.
/// - Saved: a look/profile stored on disk. Saving is not applying.
/// - Requested: a command sent to the engine, awaiting its answer.
///   A request is never success, however long it has been pending.
/// - Confirmed: what the engine itself confirmed in
///   appliedChannels. Only this may be shown as the hardware state.
///
/// A fifth condition, conflict/stale, freezes the confirmed state:
/// a late answer from an older request, or an answer arriving
/// after a conflict was reported, must never overwrite newer truth.
/// </summary>
public enum LightingPhase
{
    Preview,
    Saved,
    Requested,
    Confirmed,
    Failed,
    Conflict
}

/// <summary>One in-flight hardware request, identified by generation.</summary>
public sealed record LightingRequest(
    long Generation,
    EffectId Effect,
    string Color,
    int Brightness,
    int Speed,
    bool Enabled,
    IReadOnlyList<string> Channels,
    DateTimeOffset RequestedAt);

/// <summary>
/// Single source of truth for lighting state. AppState's draft
/// fields are the preview; this object owns saved/requested/
/// confirmed and the generation counter that makes stale answers
/// harmless. Every transition is explicit:
///
///   BeginRequest  preview -> requested (new generation)
///   Confirm       requested -> confirmed (same generation only)
///   Fail          requested -> failed (confirmed untouched)
///   MarkConflict  any -> conflict (pending invalidated,
///                 confirmed kept but no longer writable truth)
///   ClearConflict conflict -> preview (only after a fresh detect
///                 with no conflict; confirmed stays as last known)
///   MarkSaved     records the saved look (never touches confirmed)
///
/// Requested is never presented as success: <see cref="IsConfirmed"/>
/// is true only after Confirm for the current generation.
/// </summary>
public sealed class LightingTruth
{
    private long _generation;

    public LightingPhase Phase { get; private set; } = LightingPhase.Preview;

    /// <summary>Last engine-confirmed hardware state, if any.</summary>
    public AppliedSnapshot? Confirmed { get; private set; }

    /// <summary>The request currently awaiting an engine answer.</summary>
    public LightingRequest? Requested { get; private set; }

    /// <summary>Last saved look name/state, distinct from confirmed.</summary>
    public AppliedSnapshot? Saved { get; private set; }

    public bool ConflictActive { get; private set; }

    /// <summary>Confirmed state is last-known only: the device
    /// disappeared, the backend/conflict intervened, or a fresh
    /// detect has not re-authorised its channels. The record is
    /// preserved (Retry Detection must not delete it) but it is
    /// never presented as current hardware truth and never
    /// counts as synced.</summary>
    public bool ConfirmedStale { get; private set; }

    public string? LastFailure { get; private set; }

    /// <summary>True only for engine-confirmed state, never for a request.</summary>
    public bool IsConfirmed =>
        Phase == LightingPhase.Confirmed && Confirmed is not null &&
        !ConfirmedStale;

    public bool IsRequested => Requested is not null;

    /// <summary>
    /// Start a hardware request. Returns its generation token; the
    /// caller must present the same token to Confirm/Fail. Starting
    /// a new request invalidates any older pending one.
    /// </summary>
    public LightingRequest BeginRequest(
        EffectId effect, string color, int brightness, int speed,
        bool enabled, IReadOnlyList<string> channels)
    {
        var request = new LightingRequest(
            ++_generation, effect, color, brightness, speed, enabled,
            channels.ToList(), DateTimeOffset.UtcNow);
        Requested = request;
        Phase = LightingPhase.Requested;
        LastFailure = null;
        return request;
    }

    /// <summary>
    /// Confirm a request with the channels the engine actually
    /// confirmed. A stale token (older generation, already
    /// resolved, or invalidated by a conflict) is ignored and
    /// returns false: it never overwrites newer truth. Partial
    /// confirmation records exactly the confirmed channels.
    /// </summary>
    public bool Confirm(LightingRequest request,
        IReadOnlyList<string> confirmedChannels)
    {
        if (ConflictActive || Requested is null ||
            request.Generation != Requested.Generation ||
            request.Generation != _generation)
            return false;
        Requested = null;
        if (confirmedChannels.Count == 0)
        {
            Phase = LightingPhase.Failed;
            LastFailure = "The Neuro Engine confirmed no channels.";
            return false;
        }
        Confirmed = new AppliedSnapshot(
            request.Effect, request.Color, request.Brightness,
            request.Speed, request.Enabled, confirmedChannels.ToList());
        Phase = LightingPhase.Confirmed;
        ConfirmedStale = false;
        LastFailure = null;
        return true;
    }

    /// <summary>
    /// Fail the current request. Confirmed hardware state is left
    /// exactly as it was; a failed request changes nothing.
    /// </summary>
    public bool Fail(LightingRequest request, string? reason)
    {
        if (Requested is null ||
            request.Generation != Requested.Generation)
            return false;
        Requested = null;
        Phase = ConflictActive
            ? LightingPhase.Conflict
            : LightingPhase.Failed;
        LastFailure = reason;
        return true;
    }

    /// <summary>Fail whatever request is pending (exception
    /// path). Confirmed state is untouched.</summary>
    public void FailCurrent(string? reason)
    {
        if (Requested is null) return;
        Requested = null;
        Phase = ConflictActive
            ? LightingPhase.Conflict
            : LightingPhase.Failed;
        LastFailure = reason;
    }

    /// <summary>
    /// A conflict (safe mode / another controller) freezes truth:
    /// any pending request is invalidated so its late answer cannot
    /// overwrite, and confirmed state is kept only as last-known.
    /// </summary>
    public void MarkConflict()
    {
        ConflictActive = true;
        if (Confirmed is not null) ConfirmedStale = true;
        Requested = null;
        _generation++;
        Phase = LightingPhase.Conflict;
    }

    /// <summary>
    /// Clear a conflict only after a fresh detect reported none.
    /// Phase returns to preview/confirmed as last known; nothing is
    /// re-applied automatically.
    /// </summary>
    public void ClearConflict()
    {
        if (!ConflictActive) return;
        ConflictActive = false;
        Phase = Confirmed is not null
            ? LightingPhase.Confirmed
            : LightingPhase.Preview;
    }

    /// <summary>A fresh detect re-authorised every confirmed
    /// channel with no conflict: last-known becomes current
    /// again without any write or re-apply.</summary>
    public void MarkConfirmedCurrent()
    {
        if (Confirmed is null || ConflictActive) return;
        ConfirmedStale = false;
        if (Requested is null) Phase = LightingPhase.Confirmed;
    }

    /// <summary>Mark confirmed last-known (device disappeared /
    /// backend down). Preserved, never deleted, never current.</summary>
    public void MarkConfirmedStale()
    {
        if (Confirmed is not null) ConfirmedStale = true;
    }

    /// <summary>Record a saved look. Saving never claims hardware state.</summary>
    public void MarkSaved(AppliedSnapshot saved) => Saved = saved;

    /// <summary>
    /// Hardware confirmed off (engine-confirmed), distinct from a
    /// draft toggle. Only call with an engine-confirmed result.
    /// </summary>
    public void ConfirmOff()
    {
        Requested = null;
        Confirmed = null;
        ConfirmedStale = false;
        Phase = ConflictActive
            ? LightingPhase.Conflict
            : LightingPhase.Confirmed;
    }

    /// <summary>
    /// Engine-confirmed restore of some channels: they leave the
    /// confirmed set; the rest stays confirmed exactly as before.
    /// </summary>
    public void ConfirmRestored(IReadOnlyList<string> restoredChannels)
    {
        if (Confirmed is null) return;
        var remaining = Confirmed.Channels
            .Where(c => !restoredChannels.Contains(c)).ToList();
        Confirmed = remaining.Count == 0
            ? null
            : Confirmed with { Channels = remaining };
        if (Confirmed is null && Phase == LightingPhase.Confirmed)
            Phase = LightingPhase.Preview;
    }

    /// <summary>
    /// Forget requested truth (fresh detect, disconnect) and
    /// demote confirmed to last-known. Confirmed and saved state
    /// survive; preview draft is the caller's fields. Nothing is
    /// re-applied automatically after a reconnect, and a stale
    /// confirmed record is never presented as current.
    /// </summary>
    public void ResetForRedetect()
    {
        Requested = null;
        if (Confirmed is not null) ConfirmedStale = true;
        _generation++;
        Phase = ConflictActive
            ? LightingPhase.Conflict
            : LightingPhase.Preview;
    }
}
