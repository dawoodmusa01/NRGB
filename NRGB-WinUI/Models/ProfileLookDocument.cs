using System.Text.Json;

namespace NrgbWinUI.Models;

/// <summary>
/// The one authoritative local representation of a saved lighting
/// profile look, shared by Sync Center and Settings so the two
/// surfaces can never restore different screens for the same
/// profile. It preserves every draft parameter: the effect, the
/// picked base colour, brightness, speed, every Advanced Colour
/// Engine value, the selected channels and the enabled flag.
///
/// The engine profile payload itself carries only color (see
/// NeuroEngineService.ProfileSaveAsync); this document is the
/// local completion of that payload, never a substitute for the
/// engine confirmation.
///
/// Validation is whole-document and refuse-only: an out-of-range
/// value, a missing field or a future schema refuses the
/// document; nothing is clamped, padded, truncated or filled
/// from defaults (never default-overwrite). One exception: a
/// legacy schema-1 document from before the gradient feature
/// was removed (v1.9) still parses -- its CustomMode/GradientStops
/// fields are ignored and a gradient/custom effect falls back
/// to Static.
/// </summary>
public sealed class LightingProfileDocument
{
    /// <summary>Internal storage schema (never displayed).</summary>
    public const int CurrentSchema = 2;

    /// <summary>Hard channel ceiling; more is refused whole.</summary>
    public const int MaxChannels = 64;

    public int SchemaVersion { get; set; } = CurrentSchema;
    public string Name { get; set; } = "";
    /// <summary>Engine-reported effect name verbatim. Never a
    /// guessed name. A legacy gradient name is normalised to
    /// "static" on parse/merge (gradient removed in v1.9).</summary>
    public string Effect { get; set; } = "";
    public string Color { get; set; } = "";
    public int Brightness { get; set; }
    public int Speed { get; set; }
    public int HueShift { get; set; }
    public int ColourSaturation { get; set; }
    public int ColourLightness { get; set; }
    public int Gamma { get; set; }
    public int RedGain { get; set; }
    public int GreenGain { get; set; }
    public int BlueGain { get; set; }
    public List<string> Channels { get; set; } = new();
    public bool Enabled { get; set; }
    /// <summary>Local favourite marker. Optional on disk:
    /// documents written before it existed parse as false;
    /// it is never sent to the engine.</summary>
    public bool Favourite { get; set; }

    /// <summary>
    /// Profile-name rule shared by every surface, matching the
    /// service SafetyGate: trimmed, 1..64 characters, no path
    /// separators, traversal, reserved or control characters. The
    /// automatic "last" profile is owned by restore-on-open and is
    /// never a user save/delete target.
    /// </summary>
    public static string? ValidateName(string? raw, out string name)
    {
        name = (raw ?? "").Trim();
        if (name.Length == 0) return "Give the profile a name first.";
        if (name.Length > 64)
            return "Profile name must be 64 characters or fewer.";
        if (string.Equals(name, "last", StringComparison.OrdinalIgnoreCase))
            return "\"last\" is the automatic restore profile and " +
                   "cannot be saved or deleted by hand.";
        if (name is "." or ".." ||
            name.Any(c => char.IsControl(c) || "<>:\"/\\|?*".Contains(c)) ||
            name.EndsWith('.') || name.EndsWith(' '))
            return "Profile name cannot contain < > : \" / \\ | ? * " +
                   "or control characters.";
        var stem = name.Split('.')[0].ToUpperInvariant();
        if (stem is "CON" or "PRN" or "AUX" or "NUL" ||
            (stem.Length == 4 && (stem.StartsWith("COM") ||
                                  stem.StartsWith("LPT")) &&
             char.IsDigit(stem[3])))
            return "That profile name is reserved and cannot be used.";
        return null;
    }

    /// <summary>Whole-document validation. Null means valid; any
    /// other result is the refusal reason and nothing may be
    /// repaired into validity.</summary>
    public string? Validate()
    {
        if (SchemaVersion != CurrentSchema)
            return SchemaVersion > CurrentSchema
                ? "This profile was saved by a newer version and " +
                  "was left untouched."
                : "This profile uses an unsupported old format.";
        if (ValidateName(Name, out _) is { } nameError &&
            !string.Equals(Name.Trim(), "last",
                StringComparison.OrdinalIgnoreCase))
            return nameError;
        if (string.IsNullOrWhiteSpace(Effect) ||
            Effect.Trim() != Effect || Effect.Length > 64 ||
            Effect.Any(char.IsControl))
            return "The profile effect name is not valid.";
        if (!EffectRegistry.IsValidColour(Color))
            return "The profile colour is not a valid #RRGGBB value.";
        if (Brightness is < 0 or > 100)
            return "The profile brightness is outside 0-100.";
        if (Speed is < 0 or > 100)
            return "The profile speed is outside 0-100.";
        if (HueShift is < 0 or > 360)
            return "The profile hue is outside 0-360.";
        if (ColourSaturation is < 0 or > 100)
            return "The profile saturation is outside 0-100.";
        if (ColourLightness is < 0 or > 100)
            return "The profile lightness is outside 0-100.";
        if (Gamma is < 50 or > 150)
            return "The profile gamma is outside 50-150.";
        if (RedGain is < 50 or > 150 || GreenGain is < 50 or > 150 ||
            BlueGain is < 50 or > 150)
            return "A profile colour gain is outside 50-150.";
        if (Channels.Count is < 1 or > MaxChannels ||
            Channels.Any(c => string.IsNullOrWhiteSpace(c) ||
                              c.Trim() != c || c.Length > 128) ||
            Channels.Distinct(StringComparer.Ordinal).Count() !=
                Channels.Count)
            return "The profile channel list is not valid.";
        return null;
    }

    public bool IsValid() => Validate() is null;

    /// <summary>
    /// Capture the complete current draft. <paramref name="backendEffect"/>
    /// must be the engine-reported name for the draft; a null/empty
    /// name refuses the capture instead of inventing one.
    /// </summary>
    public static LightingProfileDocument? FromState(
        string name, AppState s, string? backendEffect,
        out string? error)
    {
        error = null;
        if (string.IsNullOrWhiteSpace(backendEffect))
        {
            error = "The Neuro Engine does not offer this effect, " +
                    "so no profile document was captured.";
            return null;
        }
        var doc = new LightingProfileDocument
        {
            Name = name.Trim(),
            Effect = backendEffect.Trim(),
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
            Channels = s.Selected.Distinct(StringComparer.Ordinal)
                .ToList(),
            Enabled = s.LightingEnabled
        };
        error = doc.Validate();
        return error is null ? doc : null;
    }

    /// <summary>
    /// Complete an engine-returned profile with this document:
    /// fields the engine reported win (they are what was sent),
    /// fields it did not report come from the document. A reported
    /// field that is present but invalid refuses the merge whole;
    /// it is never clamped into range and never mixed with the
    /// current draft. A legacy gradient engine profile (gradient
    /// feature removed in v1.9) merges as Static and its colors[]
    /// are ignored. Returns null when the result would be
    /// incomplete/invalid.
    /// </summary>
    public LightingProfileDocument? MergeEngineProfile(
        SavedProfileInfo engine, out string? error)
    {
        error = null;
        if (engine.Color is not null &&
            !EffectRegistry.IsValidColour(engine.Color))
        {
            error = "The engine returned an invalid colour, so " +
                    "the saved look was not restored.";
            return null;
        }
        var merged = new LightingProfileDocument
        {
            SchemaVersion = SchemaVersion,
            Name = Name,
            Effect = string.IsNullOrWhiteSpace(engine.Effect)
                ? Effect : engine.Effect.Trim(),
            Color = engine.Color ?? Color,
            Brightness = engine.Brightness ?? Brightness,
            Speed = engine.Speed ?? Speed,
            HueShift = engine.HueShift ?? HueShift,
            ColourSaturation =
                engine.ColourSaturation ?? ColourSaturation,
            ColourLightness =
                engine.ColourLightness ?? ColourLightness,
            Gamma = engine.Gamma ?? Gamma,
            RedGain = engine.RedGain ?? RedGain,
            GreenGain = engine.GreenGain ?? GreenGain,
            BlueGain = engine.BlueGain ?? BlueGain,
            Channels = engine.Channels.Count > 0
                ? engine.Channels.Distinct(StringComparer.Ordinal)
                    .ToList()
                : Channels.ToList(),
            Enabled = Enabled
        };
        // Legacy gradient profile: fall back to Static, stops
        // ignored (gradient feature removed in v1.9).
        if (EffectRegistry.IsLegacyGradientName(merged.Effect) ||
            engine.Colors.Count > 0)
            merged.Effect = "static";
        error = merged.Validate();
        return error is null ? merged : null;
    }

    /// <summary>
    /// Restore this document onto the draft, all-or-nothing: the
    /// document is validated and its effect resolved first, and
    /// only then is any state field touched. Channels are limited
    /// to those the engine currently authorises; if none of the
    /// profile channels is authorised now, nothing changes.
    /// An effect the engine no longer reports still restores for
    /// preview (Apply stays preview-only); it is never substituted.
    /// </summary>
    public bool TryApplyToState(AppState s,
        IReadOnlyCollection<string> authorisedChannels,
        IEnumerable<string>? reportedEffects, out string? error)
    {
        error = Validate();
        if (error is not null) return false;
        var effect = EffectRegistry.EffectIdFromProfile(
            Effect, reportedEffects);
        if (effect is null)
        {
            error = "The profile effect is not recognised, so " +
                    "the saved look was not restored.";
            return false;
        }
        var channels = Channels
            .Where(authorisedChannels.Contains).ToList();
        if (channels.Count == 0)
        {
            error = "None of this profile's zones is authorised " +
                    "on this hardware right now, so nothing changed.";
            return false;
        }
        s.Effect = effect.Value;
        s.Color = Color;
        s.Brightness = Brightness;
        s.Speed = Speed;
        s.HueShift = 0; // saved hue ignored (feature removed)
        s.ExactColourMode = true;
        s.ColourSaturation = ColourSaturation;
        s.ColourLightness = ColourLightness;
        s.Gamma = Gamma;
        s.RedGain = RedGain;
        s.GreenGain = GreenGain;
        s.BlueGain = BlueGain;
        s.Selected = channels;
        // Enabled is the saved preference in this document, not
        // a confirmed hardware state: restoring a document onto
        // the draft never moves the power machine. Only an
        // engine-confirmed command does (AppController).
        return true;
    }

    /// <summary>True when the draft already equals this document
    /// (case-insensitive hex).</summary>
    public bool MatchesState(AppState s) =>
        EffectRegistry.EffectIdFromProfile(Effect, null) == s.Effect &&
        string.Equals(s.Color, Color, StringComparison.OrdinalIgnoreCase) &&
        s.Brightness == Brightness && s.Speed == Speed &&
        s.ColourSaturation == ColourSaturation &&
        s.ColourLightness == ColourLightness &&
        s.Gamma == Gamma && s.RedGain == RedGain &&
        s.GreenGain == GreenGain && s.BlueGain == BlueGain &&
        s.LightingEnabled == Enabled;

    // ---------- strict JSON (presence + type, no defaults) ----------

    private static readonly string[] RequiredFields =
    {
        "SchemaVersion", "Name", "Effect", "Color",
        "Brightness", "Speed", "HueShift",
        "ColourSaturation", "ColourLightness", "Gamma", "RedGain",
        "GreenGain", "BlueGain", "Channels", "Enabled"
    };

    // Legacy schema-1 fields (gradient feature removed in v1.9):
    // accepted on parse, ignored, never written back.
    private static readonly string[] LegacyFields =
        { "CustomMode", "GradientStops" };

    /// <summary>
    /// Parse one document object strictly: every field must be
    /// present with the right type. A missing field is corruption,
    /// not a default. Unknown fields are refused so a newer
    /// document is never silently read as an older one.
    /// </summary>
    public static LightingProfileDocument? TryParse(
        JsonElement element, out string? error)
    {
        error = null;
        if (element.ValueKind != JsonValueKind.Object)
        {
            error = "Profile document is not an object.";
            return null;
        }
        foreach (var property in element.EnumerateObject())
            if (!RequiredFields.Contains(property.Name) &&
                !LegacyFields.Contains(property.Name) &&
                property.Name != "Favourite")
            {
                error = $"Profile document has an unknown field " +
                        $"\"{property.Name}\"; it was left untouched.";
                return null;
            }
        foreach (var field in RequiredFields)
            if (!element.TryGetProperty(field, out _))
            {
                error = $"Profile document is missing \"{field}\"; " +
                        "no default was substituted.";
                return null;
            }
        try
        {
            var doc = new LightingProfileDocument
            {
                SchemaVersion = RequiredInt(element, "SchemaVersion"),
                Name = RequiredString(element, "Name"),
                Effect = RequiredString(element, "Effect"),
                Color = RequiredString(element, "Color"),
                Brightness = RequiredInt(element, "Brightness"),
                Speed = RequiredInt(element, "Speed"),
                HueShift = RequiredInt(element, "HueShift"),
                ColourSaturation =
                    RequiredInt(element, "ColourSaturation"),
                ColourLightness =
                    RequiredInt(element, "ColourLightness"),
                Gamma = RequiredInt(element, "Gamma"),
                RedGain = RequiredInt(element, "RedGain"),
                GreenGain = RequiredInt(element, "GreenGain"),
                BlueGain = RequiredInt(element, "BlueGain"),
                Channels = RequiredStrings(element, "Channels"),
                Enabled = RequiredBool(element, "Enabled"),
            Favourite = !element.TryGetProperty("Favourite", out var fav)
                ? false
                : fav.ValueKind is JsonValueKind.True or JsonValueKind.False
                    ? fav.GetBoolean()
                    : throw new FormatException(
                        "Profile field \"Favourite\" is not true/false.")
            };
            // Legacy schema-1 gradient document: ignore the old
            // CustomMode/GradientStops fields and fall back to
            // Static; the document is rewritten at the current
            // schema on the next save.
            var legacyCustom = element.TryGetProperty(
                    "CustomMode", out var customEl) &&
                customEl.ValueKind == JsonValueKind.True;
            if (doc.SchemaVersion < CurrentSchema)
            {
                if (legacyCustom ||
                    EffectRegistry.IsLegacyGradientName(doc.Effect))
                    doc.Effect = "static";
                doc.SchemaVersion = CurrentSchema;
            }
            error = doc.Validate();
            return error is null ? doc : null;
        }
        catch (FormatException ex)
        {
            error = ex.Message;
            return null;
        }
    }

    private static int RequiredInt(JsonElement e, string field) =>
        e.GetProperty(field) is { ValueKind: JsonValueKind.Number } v &&
        v.TryGetInt32(out var n)
            ? n
            : throw new FormatException(
                $"Profile field \"{field}\" is not an integer.");

    private static string RequiredString(JsonElement e, string field) =>
        e.GetProperty(field) is { ValueKind: JsonValueKind.String } v
            ? v.GetString()!
            : throw new FormatException(
                $"Profile field \"{field}\" is not text.");

    private static bool RequiredBool(JsonElement e, string field) =>
        e.GetProperty(field).ValueKind is JsonValueKind.True or
            JsonValueKind.False
            ? e.GetProperty(field).GetBoolean()
            : throw new FormatException(
                $"Profile field \"{field}\" is not true/false.");

    private static List<string> RequiredStrings(
        JsonElement e, string field)
    {
        var value = e.GetProperty(field);
        if (value.ValueKind != JsonValueKind.Array ||
            value.GetArrayLength() > 64)
            throw new FormatException(
                $"Profile field \"{field}\" is not a bounded list.");
        var list = new List<string>();
        foreach (var item in value.EnumerateArray())
        {
            if (item.ValueKind != JsonValueKind.String)
                throw new FormatException(
                    $"Profile field \"{field}\" contains non-text.");
            list.Add(item.GetString()!);
        }
        return list;
    }
}
