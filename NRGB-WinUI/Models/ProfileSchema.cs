using System.Text.Json;
using System.Text.Json.Serialization;

namespace NrgbWinUI.Models;

// Settings/profile schema (Stage 1 expanded, clean-room, our own
// design). Static analysis showed profiles/layouts exist as a
// concept but no persistence format was recovered, so this schema
// is ours: versioned, validated whole, and honest about what it
// can restore. A profile records intent (effect, parameters,
// canvas placements, device settings, macros); restoring it still
// goes through the gated Apply path, and a placement for a device
// that is not connected or not VERIFIED is reported, not faked.

public sealed record ProfileCanvasPlacement(
    string PluginId,
    int OffsetX,
    int OffsetY,
    int QuarterTurns = 0);

public sealed record ProfileDeviceSettings(
    string PluginId,
    Dictionary<string, string> Values);

public sealed record NrgbProfileDocument(
    int SchemaVersion,
    string Name,
    string EffectId,
    Dictionary<string, string> EffectParameters,
    int Brightness,
    int Speed,
    List<ProfileCanvasPlacement> Placements,
    List<ProfileDeviceSettings> DeviceSettings,
    List<string> MacroIds)
{
    public const int CurrentSchemaVersion = 1;

    public string? ValidationError()
    {
        if (SchemaVersion != CurrentSchemaVersion)
            return $"Unsupported profile schema version " +
                   $"{SchemaVersion}; this build reads version " +
                   $"{CurrentSchemaVersion}.";
        if (string.IsNullOrWhiteSpace(Name))
            return "Profile needs a name.";
        if (Name.Length > 80)
            return "Profile name is too long (maximum 80).";
        if (Brightness is < 0 or > 100)
            return "Profile brightness must be 0-100.";
        if (Speed is < 0 or > 100)
            return "Profile speed must be 0-100.";
        if (Placements.GroupBy(p => p.PluginId)
                .Any(g => g.Count() > 1))
            return "Profile places the same device more than once.";
        if (Placements.Any(p => p.OffsetX < 0 || p.OffsetY < 0))
            return "Profile placement offsets cannot be negative.";
        return null;
    }

    /// <summary>Which placements cannot be restored right now:
    /// device absent, or present but not VERIFIED. Empty means
    /// every placed device is connected and controllable.</summary>
    public IReadOnlyList<string> UnrestorablePlacements(
        IReadOnlyList<IDevicePlugin> plugins) =>
        Placements
            .Where(placement =>
            {
                var plugin = plugins.FirstOrDefault(p =>
                    p.Identity.PluginId == placement.PluginId);
                return plugin is null || !plugin.Identity.MayRender;
            })
            .Select(p => p.PluginId)
            .ToList();
}

public static class NrgbProfileStore
{
    private static readonly JsonSerializerOptions Options = new()
    {
        WriteIndented = true,
        PropertyNamingPolicy = JsonNamingPolicy.CamelCase,
        Converters = { new JsonStringEnumConverter() }
    };

    public static string Serialize(NrgbProfileDocument profile)
    {
        if (profile.ValidationError() is { } error)
            throw new InvalidOperationException(error);
        return JsonSerializer.Serialize(profile, Options);
    }

    /// <summary>Parse and validate whole: a corrupt or unsupported
    /// profile is refused with its reason, never partially
    /// restored or silently repaired.</summary>
    public static bool TryParse(
        string json, out NrgbProfileDocument? profile,
        out string? error)
    {
        profile = null;
        error = null;
        try
        {
            profile = JsonSerializer.Deserialize<NrgbProfileDocument>(
                json, Options);
        }
        catch (JsonException ex)
        {
            error = $"Profile file is not valid: {ex.Message}";
            return false;
        }
        if (profile is null)
        {
            error = "Profile file is empty.";
            return false;
        }
        error = profile.ValidationError();
        return error is null;
    }
}
