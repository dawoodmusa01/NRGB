namespace NrgbWinUI.Models;

/// <summary>Animation direction for directional multi-zone effects.</summary>
public enum EffectDirection
{
    Forward,
    Reverse
}

/// <summary>
/// Independent per-zone lighting configuration (Phase 2B / V1.3).
/// Allows independent zone colours, brightness, speed, direction,
/// and FollowMaster synchronization without breaking global draft state.
/// </summary>
public sealed class ZoneLightingConfig
{
    public string ZoneId { get; init; } = "";
    public bool FollowsMaster { get; set; } = true;
    public EffectId Effect { get; set; } = EffectId.RainbowWave;
    public string Color { get; set; } = "#a020f0";
    public int Brightness { get; set; } = 100;
    public int Speed { get; set; } = 50;
    public EffectDirection Direction { get; set; } = EffectDirection.Forward;

    public string? Validate()
    {
        if (string.IsNullOrWhiteSpace(ZoneId))
            return "Zone identifier cannot be empty.";
        if (!EffectRegistry.IsValidColour(Color))
            return $"Zone \"{ZoneId}\" has an invalid #RRGGBB colour.";
        if (Brightness is < 0 or > 100)
            return $"Zone \"{ZoneId}\" brightness must be 0-100.";
        if (Speed is < 0 or > 100)
            return $"Zone \"{ZoneId}\" speed must be 0-100.";
        return null;
    }
}

/// <summary>
/// Extended V1.3 effect descriptor wrapping both the 9 core effects
/// and Phase 2 advanced effects (Colour Wave, Colour Chase,
/// Pulse, Strobe, Reactive).
/// </summary>
public sealed record ExtendedEffectDescriptor(
    string Id,
    string Label,
    string BackendName,
    EffectColourSource ColourSource,
    bool UsesSpeed,
    bool UsesDirection,
    EffectId? CoreEffectId,
    bool SupportedByEngine,
    string StatusLabel);

/// <summary>
/// Phase 2 / V1.3 Advanced Lighting Engine catalog.
/// Extends EffectRegistry without modifying its 9-effect contract;
/// gates every effect strictly on engine-reported capability (never
/// exposes unsupported effects as hardware-applicable).
/// </summary>
public static class ExtendedEffectCatalog
{
    public static readonly (string Id, string Label, string BackendName, EffectColourSource Source, bool UsesSpeed, bool UsesDirection)[] Phase2Extended =
    {
        ("colour-wave", "Colour Wave", "colour-wave", EffectColourSource.Generated, true, true),
        ("colour-chase", "Colour Chase", "colour-chase", EffectColourSource.PickedColour, true, true),
        ("pulse", "Pulse", "pulse", EffectColourSource.PickedColour, true, false),
        ("strobe", "Strobe", "strobe", EffectColourSource.PickedColour, true, false),
        ("reactive", "Reactive", "reactive", EffectColourSource.PickedColour, true, false),
    };

    public static IReadOnlyList<ExtendedEffectDescriptor> BuildCatalog(DetectResult? detect)
    {
        var reported = detect is { BackendUnavailable: false }
            ? detect.Effects
            : null;
        var list = new List<ExtendedEffectDescriptor>();

        foreach (var cap in EffectRegistry.Capabilities(reported))
        {
            list.Add(new ExtendedEffectDescriptor(
                Id: cap.Definition.BackendName,
                Label: cap.Definition.Label,
                BackendName: cap.BackendName ?? cap.Definition.BackendName,
                ColourSource: cap.Definition.ColourSource,
                UsesSpeed: cap.Definition.UsesSpeed,
                UsesDirection: cap.Definition.Id is EffectId.RainbowWave or EffectId.Comet,
                CoreEffectId: cap.Definition.Id,
                SupportedByEngine: cap.Enabled,
                StatusLabel: cap.StatusLabel));
        }

        foreach (var ext in Phase2Extended)
        {
            var matched = reported?.FirstOrDefault(r =>
                string.Equals(EffectRegistry.Normalize(r), ext.BackendName,
                    StringComparison.OrdinalIgnoreCase));
            var supported = matched is not null;
            list.Add(new ExtendedEffectDescriptor(
                Id: ext.Id,
                Label: ext.Label,
                BackendName: matched ?? ext.BackendName,
                ColourSource: ext.Source,
                UsesSpeed: ext.UsesSpeed,
                UsesDirection: ext.UsesDirection,
                CoreEffectId: null,
                SupportedByEngine: supported,
                StatusLabel: supported
                    ? "Supported"
                    : "Not offered by this controller (preview / unavailable)"));
        }

        return list;
    }
}
