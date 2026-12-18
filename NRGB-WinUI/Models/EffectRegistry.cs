namespace NrgbWinUI.Models;

/// <summary>Where an effect's colours come from.</summary>
public enum EffectColourSource
{
    /// <summary>The single colour the user picked.</summary>
    PickedColour,
    /// <summary>The effect generates its own colours.</summary>
    Generated
}

/// <summary>
/// One effect in the single authoritative registry. BackendName is
/// the canonical design id; the engine may report it under one of
/// the Electron alias spellings (see EffectRegistry.Aliases), and
/// the engine's own reported string is what gets sent.
/// </summary>
public sealed record EffectDefinition(
    EffectId Id,
    string Label,
    string BackendName,
    EffectColourSource ColourSource,
    bool UsesSpeed);

/// <summary>
/// UI-facing capability for one effect, derived only from what the
/// backend reported. An effect the backend did not report is
/// preview-only: it may be shown in the preview, labelled as such,
/// and is never sent to the engine under any name.
/// </summary>
public sealed record EffectCapability(
    EffectDefinition Definition,
    string? BackendName,
    bool Enabled,
    bool PreviewOnly,
    string StatusLabel);

/// <summary>
/// The single authoritative effect registry for the whole app.
/// Every effect list, label, colour-source decision and backend name
/// comes from here; pages and services must not keep their own
/// effect lists, because contradictory lists are how a guessed or
/// substituted effect name reaches the hardware.
///
/// The backend is authoritative: a definition only becomes an
/// enabled capability when the engine itself reported that effect.
/// Matching resolves exactly like Electron
/// (lib/nrgb-data.ts EFFECT_BACKEND_CANDIDATES): each design effect
/// has a fixed candidate list of backend spellings, compared after
/// trivial normalisation (case, spaces and underscores); the name
/// returned for sending is the engine's own reported string,
/// verbatim. A name outside the candidate list is never treated as
/// the same effect, and no effect is substituted for another.
/// </summary>
public static class EffectRegistry
{
    public static IReadOnlyList<EffectDefinition> All { get; } = new[]
    {
        new EffectDefinition(EffectId.RainbowWave, "Rainbow Wave", "rainbow",
            EffectColourSource.Generated, UsesSpeed: true),
        new EffectDefinition(EffectId.Static, "Static", "static",
            EffectColourSource.PickedColour, UsesSpeed: false),
        new EffectDefinition(EffectId.Breathing, "Breathing", "breathing",
            EffectColourSource.PickedColour, UsesSpeed: true),
        new EffectDefinition(EffectId.SpectrumCycle, "Spectrum Cycle", "spectrum-cycle",
            EffectColourSource.Generated, UsesSpeed: true),
        new EffectDefinition(EffectId.Comet, "Comet", "comet",
            EffectColourSource.PickedColour, UsesSpeed: true),
        // v2.0: own names/design on engine-reported backend names
        // (detect 2026-12-17 reported wave, chase,
        // spectrum-breathing, spectrum-chase). Capability still
        // gates on the engine report; nothing is guessed.
        new EffectDefinition(EffectId.SilkWave, "Silk Wave", "wave",
            EffectColourSource.Generated, UsesSpeed: true),
        new EffectDefinition(EffectId.StarChase, "Star Chase", "chase",
            EffectColourSource.PickedColour, UsesSpeed: true),
        new EffectDefinition(EffectId.RainbowBreath, "Rainbow Breath", "spectrum-breathing",
            EffectColourSource.Generated, UsesSpeed: true),
        new EffectDefinition(EffectId.PrismChase, "Prism Chase", "spectrum-chase",
            EffectColourSource.Generated, UsesSpeed: true),
        // Preview-only unless the engine reports the exact name:
        // selectable for preview, never sent under a guessed name
        // and never silently substituted with another effect.
        new EffectDefinition(EffectId.Aurora, "Aurora", "aurora",
            EffectColourSource.Generated, UsesSpeed: true),
        new EffectDefinition(EffectId.Plasma, "Plasma", "plasma",
            EffectColourSource.Generated, UsesSpeed: true),
        new EffectDefinition(EffectId.Fire, "Fire", "fire",
            EffectColourSource.Generated, UsesSpeed: true),
        new EffectDefinition(EffectId.Ocean, "Ocean", "ocean",
            EffectColourSource.Generated, UsesSpeed: true),
        new EffectDefinition(EffectId.AuroraDrift, "Aurora Drift", "aurora-drift",
            EffectColourSource.Generated, UsesSpeed: true),
        new EffectDefinition(EffectId.MeteorRain, "Meteor Rain", "meteor-rain",
            EffectColourSource.Generated, UsesSpeed: true),
        new EffectDefinition(EffectId.OceanPulse, "Ocean Pulse", "ocean-pulse",
            EffectColourSource.Generated, UsesSpeed: true),
        new EffectDefinition(EffectId.Nebula, "Nebula", "nebula",
            EffectColourSource.Generated, UsesSpeed: true),
        new EffectDefinition(EffectId.CometTail, "Comet Tail", "comet-tail",
            EffectColourSource.Generated, UsesSpeed: true),
        new EffectDefinition(EffectId.EmberGlow, "Ember Glow", "ember-glow",
            EffectColourSource.Generated, UsesSpeed: true),
        new EffectDefinition(EffectId.CrystalRain, "Crystal Rain", "crystal-rain",
            EffectColourSource.Generated, UsesSpeed: true),
        new EffectDefinition(EffectId.SolarFlare, "Solar Flare", "solar-flare",
            EffectColourSource.Generated, UsesSpeed: true),
        new EffectDefinition(EffectId.ForestMist, "Forest Mist", "forest-mist",
            EffectColourSource.Generated, UsesSpeed: true),
        new EffectDefinition(EffectId.VelvetNight, "Velvet Night", "velvet-night",
            EffectColourSource.Generated, UsesSpeed: true)
    };

    /// <summary>
    /// Backend spellings per design effect, exactly the Electron
    /// EFFECT_BACKEND_CANDIDATES table. First entry is canonical.
    /// </summary>
    public static IReadOnlyDictionary<EffectId, string[]> Aliases { get; } =
        new Dictionary<EffectId, string[]>
        {
            [EffectId.RainbowWave] = new[] { "rainbow", "rainbow-wave" },
            [EffectId.Static] = new[] { "static", "solid", "fixed" },
            [EffectId.Breathing] =
                new[] { "breathing", "breath", "pulse", "fade" },
            [EffectId.SpectrumCycle] = new[]
            {
                "spectrum-cycle", "cycle", "spectrum",
                "color-cycle", "colour-cycle"
            },
            [EffectId.Comet] = new[] { "comet" },
            [EffectId.SilkWave] = new[] { "wave" },
            [EffectId.StarChase] = new[] { "chase" },
            [EffectId.RainbowBreath] = new[] { "spectrum-breathing" },
            [EffectId.PrismChase] = new[] { "spectrum-chase" },
            [EffectId.Aurora] = new[] { "aurora" },
            [EffectId.Plasma] = new[] { "plasma" },
            [EffectId.Fire] = new[] { "fire" },
            [EffectId.Ocean] = new[] { "ocean" },
            [EffectId.AuroraDrift] = new[] { "aurora-drift" },
            [EffectId.MeteorRain] = new[] { "meteor-rain" },
            [EffectId.OceanPulse] = new[] { "ocean-pulse" },
            [EffectId.Nebula] = new[] { "nebula" },
            [EffectId.CometTail] = new[] { "comet-tail" },
            [EffectId.EmberGlow] = new[] { "ember-glow" },
            [EffectId.CrystalRain] = new[] { "crystal-rain" },
            [EffectId.SolarFlare] = new[] { "solar-flare" },
            [EffectId.ForestMist] = new[] { "forest-mist" },
            [EffectId.VelvetNight] = new[] { "velvet-night" }
        };

    /// <summary>
    /// Legacy gradient effect names (gradient feature removed in
    /// v1.9). A saved profile / look carrying one of these, or the
    /// old Custom tab's "custom", falls back to Static; the old
    /// stops are ignored and nothing gradient is ever sent.
    /// </summary>
    public static bool IsLegacyGradientName(string? name) =>
        Normalize(name) is "gradient" or "custom" or
            "custom-rainbow" or "multi-colour" or "multi-color" or
            "gradient-flow" or "colour-transition" or
            "color-transition";

    /// <summary>
    /// Saved-profile effect name -> design effect, like Electron
    /// effectIdFromProfile: the removed "wave" falls back to Rainbow
    /// Wave; a legacy gradient name falls back to Static (gradient
    /// feature removed in v1.9); otherwise a design id or a reported
    /// alias spelling maps to its effect.
    /// </summary>
    public static EffectId? EffectIdFromProfile(
        string? profileEffect, IEnumerable<string>? reportedEffects)
    {
        if (string.IsNullOrWhiteSpace(profileEffect)) return null;
        var normalized = Normalize(profileEffect);
        // v2.0 backend names map to their own effects (identity
        // only; Apply still gates on the engine report).
        if (normalized == "wave") return EffectId.SilkWave;
        if (normalized == "chase") return EffectId.StarChase;
        if (normalized == "spectrum-breathing")
            return EffectId.RainbowBreath;
        if (normalized == "spectrum-chase")
            return EffectId.PrismChase;
        if (IsLegacyGradientName(normalized)) return EffectId.Static;
        foreach (var definition in All)
        {
            if (definition.BackendName == normalized) return definition.Id;
            if (Aliases[definition.Id].Contains(normalized) &&
                ResolveBackendName(definition.Id, reportedEffects) is { } sent &&
                Normalize(sent) == normalized)
                return definition.Id;
        }
        return null;
    }

    public static EffectDefinition Definition(EffectId id) =>
        All.FirstOrDefault(d => d.Id == id)
        ?? throw new ArgumentOutOfRangeException(nameof(id), id, "Unknown effect.");

    private static readonly System.Text.RegularExpressions.Regex
        NormalizePattern = new("[\\s_]+",
            System.Text.RegularExpressions.RegexOptions.Compiled);

    /// <summary>Trivial normalisation for comparison only, never for sending.</summary>
    public static string Normalize(string? name) =>
        string.IsNullOrWhiteSpace(name)
            ? ""
            : NormalizePattern.Replace(
                name.Trim().ToLowerInvariant(), "-");

    /// <summary>
    /// The engine-reported name for this effect, verbatim, or null
    /// when the engine did not report it. No reported list, no name:
    /// callers must refuse rather than guess.
    /// </summary>
    public static string? ResolveBackendName(
        EffectId id, IEnumerable<string>? reportedEffects)
    {
        if (reportedEffects is null) return null;
        var reportedList = reportedEffects
            .Where(r => !string.IsNullOrWhiteSpace(r))
            .Select(r => r.Trim()).ToList();
        // Deterministic: canonical spelling first, then the
        // evidenced alias order, whatever order the engine listed
        // them in. The returned string is still the engine's own
        // reported spelling, verbatim.
        foreach (var candidate in Aliases[id])
            foreach (var reported in reportedList)
                if (Normalize(reported) == candidate)
                    return reported;
        return null;
    }

    /// <summary>
    /// True only when <paramref name="backendName"/> is exactly a
    /// name the engine reported for a registry effect (or the
    /// engine-reported "off"). Used by the service layer so no
    /// caller can send a guessed or substituted effect name.
    /// </summary>
    public static bool IsReportedEffectName(
        string? backendName, IEnumerable<string>? reportedEffects)
    {
        if (string.IsNullOrWhiteSpace(backendName) || reportedEffects is null)
            return false;
        var normalized = Normalize(backendName);
        var known = normalized == "off" ||
                    Aliases.Values.Any(list => list.Contains(normalized));
        if (!known) return false;
        return reportedEffects.Any(r =>
            !string.IsNullOrWhiteSpace(r) && Normalize(r) == normalized);
    }

    /// <summary>Capability of one effect against the backend report.</summary>
    public static EffectCapability Capability(
        EffectId id, IEnumerable<string>? reportedEffects)
    {
        var definition = Definition(id);
        var backendName = ResolveBackendName(id, reportedEffects);
        return backendName is not null
            ? new EffectCapability(definition, backendName,
                Enabled: true, PreviewOnly: false,
                StatusLabel: "Supported by the Neuro Engine on this hardware")
            : new EffectCapability(definition, null,
                Enabled: false, PreviewOnly: true,
                StatusLabel: "Preview only — not offered by the Neuro Engine on this hardware");
    }

    /// <summary>Capabilities for every registry effect, in registry order.</summary>
    public static IReadOnlyList<EffectCapability> Capabilities(
        IEnumerable<string>? reportedEffects) =>
        All.Select(d => Capability(d.Id, reportedEffects)).ToList();

    // ---------- colour validation (refuse, never fix up) ----------

    /// <summary>Strict #RRGGBB. Anything else is refused, not repaired.</summary>
    public static bool IsValidColour(string? colour)
    {
        if (colour is null || colour.Length != 7 || colour[0] != '#')
            return false;
        for (var i = 1; i < colour.Length; i++)
            if (!Uri.IsHexDigit(colour[i])) return false;
        return true;
    }

    // ---------- validated parameter ranges ----------
    // The single range contract for every control, preview and
    // payload: a value outside these ranges is refused before
    // Apply, never clamped silently, so preview always equals
    // the payload that would be sent.

    public const int MinBrightness = 0, MaxBrightness = 100;
    public const int MinSpeed = 0, MaxSpeed = 100;
    public const int MinHueShift = 0, MaxHueShift = 360;
    public const int MinSaturation = 0, MaxSaturation = 100;
    public const int MinLightness = 0, MaxLightness = 100;
    public const int MinGamma = 50, MaxGamma = 150;
    public const int MinGain = 50, MaxGain = 150;

    /// <summary>
    /// Validate a whole draft against the range contract and the
    /// effect's colour source. Null means the draft may be
    /// applied exactly as previewed; otherwise the refusal reason.
    /// Speed is validated even when the effect hides the control,
    /// because it is still part of the payload/profile.
    /// </summary>
    public static string? DraftError(AppState s)
    {
        if (!Enum.IsDefined(s.Effect))
            return "The selected effect is not recognised.";
        if (!IsValidColour(s.Color))
            return "The picked colour is not a valid #RRGGBB value.";
        if (s.Brightness is < MinBrightness or > MaxBrightness)
            return "Brightness is outside 0-100, so nothing was sent.";
        if (s.Speed is < MinSpeed or > MaxSpeed)
            return "Speed is outside 0-100, so nothing was sent.";
        if (s.HueShift is < MinHueShift or > MaxHueShift)
            return "Hue is outside 0-360, so nothing was sent.";
        if (s.ColourSaturation is < MinSaturation or > MaxSaturation)
            return "Saturation is outside 0-100, so nothing was sent.";
        if (s.ColourLightness is < MinLightness or > MaxLightness)
            return "Lightness is outside 0-100, so nothing was sent.";
        if (s.Gamma is < MinGamma or > MaxGamma)
            return "Gamma is outside 50-150, so nothing was sent.";
        if (s.RedGain is < MinGain or > MaxGain ||
            s.GreenGain is < MinGain or > MaxGain ||
            s.BlueGain is < MinGain or > MaxGain)
            return "A colour gain is outside 50-150, so nothing was sent.";
        return null;
    }
}
