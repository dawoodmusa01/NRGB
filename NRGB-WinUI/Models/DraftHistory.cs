namespace NrgbWinUI.Models;

/// <summary>One complete draft look (preview state only).</summary>
public sealed record DraftSnapshot(
    EffectId Effect, string Color,
    int Brightness, int Speed,
    int HueShift, int ColourSaturation, int ColourLightness,
    int Gamma, int RedGain, int GreenGain, int BlueGain,
    bool ExactColourMode = true)
{
    public static DraftSnapshot FromState(AppState s) => new(
        s.Effect, s.Color,
        s.Brightness, s.Speed, 0, s.ColourSaturation,
        s.ColourLightness, s.Gamma, s.RedGain, s.GreenGain,
        s.BlueGain, s.ExactColourMode);

    public bool SameAs(DraftSnapshot other) =>
        Effect == other.Effect &&
        string.Equals(Color, other.Color,
            StringComparison.OrdinalIgnoreCase) &&
        Brightness == other.Brightness && Speed == other.Speed &&
        ExactColourMode == other.ExactColourMode &&
        ColourSaturation == other.ColourSaturation &&
        ColourLightness == other.ColourLightness &&
        Gamma == other.Gamma && RedGain == other.RedGain &&
        GreenGain == other.GreenGain && BlueGain == other.BlueGain;

    /// <summary>Whole-draft validation, same ranges as Apply.</summary>
    public string? ValidationError()
    {
        if (!Enum.IsDefined(Effect))
            return "The selected effect is not recognised.";
        if (!EffectRegistry.IsValidColour(Color))
            return "The picked colour is not a valid #RRGGBB value.";
        if (Brightness is < 0 or > 100 || Speed is < 0 or > 100 ||
            HueShift is < 0 or > 360 ||
            ColourSaturation is < 0 or > 100 ||
            ColourLightness is < 0 or > 100 ||
            Gamma is < 50 or > 150 ||
            RedGain is < 50 or > 150 ||
            GreenGain is < 50 or > 150 ||
            BlueGain is < 50 or > 150)
            return "A draft value is out of range, so nothing changed.";
        return null;
    }

    /// <summary>Restore onto the draft, all-or-nothing. This is
    /// preview only: it sends nothing and never moves power or
    /// confirmed truth. Selection is deliberately not part of
    /// draft history (zones are device state, not look state).</summary>
    public bool TryRestoreTo(AppState s, out string? error)
    {
        error = ValidationError();
        if (error is not null) return false;
        s.Effect = Effect;
        s.Color = Color;
        s.Brightness = Brightness;
        s.Speed = Speed;
        s.HueShift = 0; // hue feature removed, never restored
        s.ExactColourMode = ExactColourMode;
        s.ColourSaturation = ColourSaturation;
        s.ColourLightness = ColourLightness;
        s.Gamma = Gamma;
        s.RedGain = RedGain;
        s.GreenGain = GreenGain;
        s.BlueGain = BlueGain;
        return true;
    }
}

/// <summary>
/// Bounded undo/redo/reset for the Studio draft (P3, model
/// level; UI wiring is flagged in the P1-P5 report). History is
/// preview-only: undoing never sends a command, never changes
/// confirmed hardware state and never touches selection/power.
/// Pushing the same look twice is a no-op; a new edit clears
/// the redo stack, as users expect.
/// </summary>
public sealed class DraftHistory
{
    public const int MaxEntries = 50;

    private readonly List<DraftSnapshot> _undo = new();
    private readonly List<DraftSnapshot> _redo = new();
    private DraftSnapshot? _initial;

    public bool CanUndo => _undo.Count > 0;
    public bool CanRedo => _redo.Count > 0;
    public int UndoCount => _undo.Count;
    public int RedoCount => _redo.Count;

    /// <summary>Record the draft before/after an edit. The first
    /// push also becomes the reset point.</summary>
    public void Push(DraftSnapshot snapshot)
    {
        _initial ??= snapshot;
        if (_undo.Count > 0 && _undo[^1].SameAs(snapshot)) return;
        _undo.Add(snapshot);
        if (_undo.Count > MaxEntries)
            _undo.RemoveAt(0);
        _redo.Clear();
    }

    public DraftSnapshot? Undo(DraftSnapshot current)
    {
        if (_undo.Count == 0) return null;
        var target = _undo[^1];
        _undo.RemoveAt(_undo.Count - 1);
        if (!current.SameAs(target)) _redo.Add(current);
        return target;
    }

    public DraftSnapshot? Redo(DraftSnapshot current)
    {
        if (_redo.Count == 0) return null;
        var target = _redo[^1];
        _redo.RemoveAt(_redo.Count - 1);
        _undo.Add(current);
        return target;
    }

    /// <summary>Reset point: the first recorded draft, or null.</summary>
    public DraftSnapshot? ResetPoint => _initial;

    public void Clear()
    {
        _undo.Clear();
        _redo.Clear();
        _initial = null;
    }
}

/// <summary>
/// Startup restore stages (P1): load settings/look, detect,
/// validate, present UI, and only then — if authorised — one
/// hardware write. Each stage runs at most once per process;
/// a duplicate call is a no-op, so the shell boot path and the
/// settings state-watcher can never restore twice. A stage
/// whose prerequisites are not met yet (backend down, conflict,
/// no authorised channels) is deferred, not consumed, so a
/// later successful detect can still restore; a stage that
/// reached the hardware write is consumed whatever the result,
/// because an uncertain write is never repeated.
/// </summary>
public enum StartupStage
{
    LoadSettings,
    Detect,
    Validate,
    PresentUi,
    AuthorisedHardwareWrite
}

public sealed class StartupRestoreGate
{
    private readonly HashSet<StartupStage> _completed = new();
    private readonly object _gate = new();

    public bool IsCompleted(StartupStage stage)
    {
        lock (_gate) return _completed.Contains(stage);
    }

    /// <summary>Claim a stage. False means it already ran.</summary>
    public bool TryClaim(StartupStage stage)
    {
        lock (_gate) return _completed.Add(stage);
    }

    /// <summary>Release a claim whose prerequisites were not met,
    /// so it may run after a later successful detect. Never use
    /// after a hardware write was attempted.</summary>
    public void Release(StartupStage stage)
    {
        lock (_gate) _completed.Remove(stage);
    }
}
