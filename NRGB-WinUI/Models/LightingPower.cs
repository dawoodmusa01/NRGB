namespace NrgbWinUI.Models;

/// <summary>
/// The one authoritative lighting-power state for the whole app
/// (Dawood, 2026-12-15: this control overrides the ditto/Electron
/// pill). Every page reads <see cref="AppState.Power"/>; no page
/// keeps its own on/off flag, and navigation never resets it.
///
/// Honesty rules baked into the transitions:
/// - ConfirmedOn / ConfirmedOff are entered only with an
///   engine-confirmed result (appliedChannels), never on click.
/// - TurningOn / TurningOff preserve the last confirmed state;
///   the label says what is happening, not what is hoped.
/// - Error restores the last confirmed state for display and
///   remembers the failed direction, so the only action offered
///   is a safe retry of that same direction.
/// - Unknown means no reliable confirmation exists (boot before
///   any confirmed command, disconnect, transport failure). It is
///   never dressed up as On or Off.
/// - Unavailable means there is nothing controllable to command
///   (backend down, no controller, safe mode, or zero authorised
///   channels). Detection-only devices never make it available.
/// </summary>
public enum LightingPowerState
{
    Unknown,
    ConfirmedOff,
    ConfirmedOn,
    TurningOn,
    TurningOff,
    Error,
    Unavailable
}

public enum PowerDirection { On, Off }

/// <summary>
/// One complete lighting look: everything an apply payload
/// carries. The power machine keeps the last engine-confirmed
/// look so turning back on restores exactly that look instead of
/// committing whatever unconfirmed draft happens to be on screen
/// (power is not Apply). A saved/restore look can be seeded as
/// the intended look before it is confirmed; seeded is not
/// confirmed and is labelled as such wherever it matters.
/// </summary>
public sealed record PowerLook(
    EffectId Effect,
    string Color,
    int Brightness,
    int Speed,
    int HueShift,
    int ColourSaturation,
    int ColourLightness,
    int Gamma,
    int RedGain,
    int GreenGain,
    int BlueGain,
    IReadOnlyList<string> Channels,
    bool ExactColourMode = true)
{
    public static PowerLook FromDraft(AppState s,
        IReadOnlyList<string> channels) => new(
        s.Effect, s.Color,
        s.Brightness, s.Speed, 0, s.ColourSaturation,
        s.ColourLightness, s.Gamma, s.RedGain, s.GreenGain,
        s.BlueGain, channels.ToList(), s.ExactColourMode);

    /// <summary>Range/format validation for a look that did not
    /// come from the live draft. Null means it may be sent
    /// exactly as stored; nothing is clamped or repaired.</summary>
    public string? ValidationError()
    {
        if (!Enum.IsDefined(Effect))
            return "The saved effect is not recognised, so nothing was sent.";
        if (!EffectRegistry.IsValidColour(Color))
            return "The saved colour is not a valid #RRGGBB value, so nothing was sent.";
        if (Brightness is < EffectRegistry.MinBrightness
            or > EffectRegistry.MaxBrightness)
            return "The saved brightness is outside 0-100, so nothing was sent.";
        if (Speed is < EffectRegistry.MinSpeed
            or > EffectRegistry.MaxSpeed)
            return "The saved speed is outside 0-100, so nothing was sent.";
        if (HueShift is < EffectRegistry.MinHueShift
            or > EffectRegistry.MaxHueShift)
            return "The saved hue is outside 0-360, so nothing was sent.";
        if (ColourSaturation is < EffectRegistry.MinSaturation
            or > EffectRegistry.MaxSaturation)
            return "The saved saturation is outside 0-100, so nothing was sent.";
        if (ColourLightness is < EffectRegistry.MinLightness
            or > EffectRegistry.MaxLightness)
            return "The saved lightness is outside 0-100, so nothing was sent.";
        if (Gamma is < EffectRegistry.MinGamma
            or > EffectRegistry.MaxGamma ||
            RedGain is < EffectRegistry.MinGain
                or > EffectRegistry.MaxGain ||
            GreenGain is < EffectRegistry.MinGain
                or > EffectRegistry.MaxGain ||
            BlueGain is < EffectRegistry.MinGain
                or > EffectRegistry.MaxGain)
            return "A saved colour-engine value is out of range, so nothing was sent.";
        return null;
    }
}

/// <summary>
/// The power state machine. Transitions are explicit and guarded;
/// an illegal transition is refused (returns false) rather than
/// forced, so a stale async answer or a repeated click can never
/// invent a state. AppController is the only writer in practice;
/// pages only read.
/// </summary>
public sealed class LightingPowerMachine
{
    public LightingPowerState State { get; private set; } =
        LightingPowerState.Unknown;

    /// <summary>Last engine-confirmed on/off, or null when no
    /// command has ever been confirmed this session. Preserved
    /// through pending, error, unknown and unavailable so the UI
    /// can say what was last known without claiming it is current
    /// when the state itself says otherwise.</summary>
    public bool? LastConfirmedOn { get; private set; }

    /// <summary>Look of the last confirmed-on state. Turning off
    /// never clears it; turning on restores it.</summary>
    public PowerLook? LastConfirmedLook { get; private set; }

    /// <summary>Seeded intended look (saved restore look) that
    /// has not been confirmed yet. Distinct from confirmed.</summary>
    public PowerLook? IntendedLook { get; private set; }

    public PowerDirection? PendingDirection { get; private set; }
    public PowerDirection? FailedDirection { get; private set; }
    public string? ErrorReason { get; private set; }
    public string? UnavailableReason { get; private set; }

    /// <summary>Monotonic generation; each begin/confirm/fail/
    /// reset advances it so stale answers are recognisable.</summary>
    public long Generation { get; private set; }

    public bool IsPending =>
        State is LightingPowerState.TurningOn
            or LightingPowerState.TurningOff;

    /// <summary>Apply (and profile apply, master auto-apply,
    /// driver apply) may write only from ConfirmedOn. Apply never
    /// turns lighting on silently, and a pending/error/unknown
    /// state is resolved through the power control or a fresh
    /// detect first.</summary>
    public bool CanApply => State == LightingPowerState.ConfirmedOn;

    /// <summary>Display mirror for legacy readers: true only
    /// while confirmed on, or while turning off / in error with
    /// last-confirmed on (the lights are still in that confirmed
    /// state until the engine says otherwise). Unknown and
    /// unavailable never read as on.</summary>
    public bool DisplayOn =>
        State == LightingPowerState.ConfirmedOn ||
        (State is LightingPowerState.TurningOff
            or LightingPowerState.Error &&
         LastConfirmedOn == true);

    /// <summary>The direction a click would attempt, or null
    /// when the control must not start a command (pending, or
    /// unavailable with nothing controllable). Error offers only
    /// the failed direction again (safe retry); Unknown offers
    /// On, which establishes a confirmed state by applying the
    /// intended look after validation.</summary>
    public PowerDirection? ClickDirection => State switch
    {
        LightingPowerState.ConfirmedOn => PowerDirection.Off,
        LightingPowerState.ConfirmedOff => PowerDirection.On,
        LightingPowerState.Unknown => PowerDirection.On,
        LightingPowerState.Error => FailedDirection,
        _ => null
    };

    public string Label => State switch
    {
        LightingPowerState.ConfirmedOn => "Lighting On",
        LightingPowerState.ConfirmedOff => "Lighting Off",
        LightingPowerState.TurningOn => "Turning On\u2026",
        LightingPowerState.TurningOff => "Turning Off\u2026",
        // Error restores the last confirmed label; the reason and
        // the retry action ride in the banner/tooltip/name.
        LightingPowerState.Error => LastConfirmedOn == true
            ? "Lighting On" : "Lighting Off",
        LightingPowerState.Unavailable => "Lighting unavailable",
        _ => "Lighting Off"
    };

    /// <summary>Screen-reader name per state: state first, then
    /// the action the control performs, then the reason.</summary>
    public string AutomationName => State switch
    {
        LightingPowerState.ConfirmedOn =>
            "Lighting on. Activate to turn lighting off.",
        LightingPowerState.ConfirmedOff =>
            "Lighting off. Activate to turn lighting on.",
        LightingPowerState.TurningOn =>
            "Turning lighting on, please wait.",
        LightingPowerState.TurningOff =>
            "Turning lighting off, please wait.",
        LightingPowerState.Error =>
            $"Lighting {(LastConfirmedOn == true ? "on" : "off")}. " +
            $"The last attempt failed: {ErrorReason} " +
            $"Activate to retry turning lighting " +
            $"{(FailedDirection == PowerDirection.On ? "on" : "off")}.",
        LightingPowerState.Unavailable =>
            $"Lighting unavailable. {UnavailableReason}",
        _ => "Lighting state unknown. " +
             "Activate to turn lighting on."
    };

    /// <summary>Seed the intended (saved) look. Never changes
    /// the confirmed state.</summary>
    public void SeedIntendedLook(PowerLook look) =>
        IntendedLook = look;

    /// <summary>Begin a command. Refused while pending or
    /// unavailable, and from Error for any direction except the
    /// failed one. Repeated clicks therefore cannot queue a
    /// second hardware command.</summary>
    public bool Begin(PowerDirection direction)
    {
        if (IsPending ||
            State == LightingPowerState.Unavailable)
            return false;
        if (State == LightingPowerState.Error &&
            FailedDirection != direction)
            return false;
        if (State == LightingPowerState.ConfirmedOn &&
            direction == PowerDirection.On)
            return false;
        if (State == LightingPowerState.ConfirmedOff &&
            direction == PowerDirection.Off)
            return false;
        Generation++;
        PendingDirection = direction;
        FailedDirection = null;
        ErrorReason = null;
        State = direction == PowerDirection.On
            ? LightingPowerState.TurningOn
            : LightingPowerState.TurningOff;
        return true;
    }

    /// <summary>Engine confirmed the lights on with this exact
    /// look on these channels (appliedChannels).</summary>
    public void ConfirmOn(PowerLook look,
        IReadOnlyList<string> confirmedChannels)
    {
        Generation++;
        State = LightingPowerState.ConfirmedOn;
        LastConfirmedOn = true;
        LastConfirmedLook = look with
        {
            Channels = confirmedChannels.ToList()
        };
        IntendedLook = null;
        PendingDirection = null;
        FailedDirection = null;
        ErrorReason = null;
        UnavailableReason = null;
    }

    /// <summary>Engine confirmed the lights off. The last
    /// confirmed look, the selection and profiles are preserved
    /// by the caller; only the on/off truth changes here.</summary>
    public void ConfirmOff()
    {
        Generation++;
        State = LightingPowerState.ConfirmedOff;
        LastConfirmedOn = false;
        PendingDirection = null;
        FailedDirection = null;
        ErrorReason = null;
        UnavailableReason = null;
    }

    /// <summary>A confirmed apply/profile change while already
    /// on: the confirmed look moves, the power state does not
    /// flicker through pending.</summary>
    public void NoteConfirmedOn(PowerLook look,
        IReadOnlyList<string> confirmedChannels)
    {
        State = LightingPowerState.ConfirmedOn;
        LastConfirmedOn = true;
        LastConfirmedLook = look with
        {
            Channels = confirmedChannels.ToList()
        };
    }

    /// <summary>Explicit failure (engine refusal, gate refusal,
    /// partial confirmation, zero confirmed channels): restore
    /// the last confirmed state for display and remember the
    /// failed direction for a safe retry. Nothing is claimed
    /// changed on the hardware beyond what was confirmed.</summary>
    public void Fail(PowerDirection direction, string reason)
    {
        Generation++;
        State = LightingPowerState.Error;
        FailedDirection = direction;
        ErrorReason = reason;
        PendingDirection = null;
    }

    /// <summary>No reliable confirmation (disconnect, transport
    /// failure, fresh detect with no confirmed command yet):
    /// the honest state is Unknown. Last confirmed values stay
    /// as last-known history, not as a current claim.</summary>
    public void MarkUnknown(string? reason = null)
    {
        Generation++;
        State = LightingPowerState.Unknown;
        PendingDirection = null;
        FailedDirection = null;
        ErrorReason = reason;
    }

    /// <summary>Nothing controllable to command right now. The
    /// reason is shown; recovery is a fresh detect (banner
    /// retry), never a blind write.</summary>
    public void MarkUnavailable(string reason)
    {
        Generation++;
        State = LightingPowerState.Unavailable;
        UnavailableReason = reason;
        PendingDirection = null;
        FailedDirection = null;
    }

    /// <summary>Fresh detect: confirmed truth is dropped (the
    /// engine does not report power state), so the state is
    /// Unknown when channels are controllable and Unavailable
    /// when they are not. The last confirmed look survives as
    /// the intended look for the next turn-on; nothing is
    /// re-applied automatically.</summary>
    public void ResetForRedetect(bool controllable,
        string? unavailableReason)
    {
        if (controllable)
        {
            MarkUnknown();
            UnavailableReason = null;
        }
        else
        {
            MarkUnavailable(unavailableReason ??
                "No controllable lighting channel is available.");
        }
    }
}
