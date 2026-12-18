using System.Text.Json;

namespace NrgbWinUI.Models;

/// <summary>
/// Internal schema versions for on-disk data. These are storage
/// contracts only: they are never displayed, never branded, and
/// carry no product version meaning (ZERO rule). A file written by
/// a newer schema is preserved untouched rather than overwritten
/// by older code that cannot understand it.
/// </summary>
public static class PersistenceSchema
{
    public const int SettingsSchema = 1;
    public const int SavedLookSchema = 2;
    public const int ProfileDocumentSchema = 1;

    /// <summary>Settings/look files are small; larger means corrupt/hostile.</summary>
    public const int MaxDocumentBytes = 1024 * 1024;

    public enum SchemaDecision
    {
        Current,
        LegacyMigrate,
        FuturePreserve,
        Corrupt
    }

    /// <summary>
    /// Deterministic schema inspection: missing field = legacy
    /// (pre-schema files migrate by filling defaults), equal =
    /// current, greater = future (preserve, never overwrite),
    /// unparseable or wrongly typed = corrupt (quarantine path).
    /// </summary>
    public static SchemaDecision Inspect(string json, int currentSchema)
    {
        try
        {
            if (System.Text.Encoding.UTF8.GetByteCount(json) > MaxDocumentBytes)
                return SchemaDecision.Corrupt;
            using var doc = JsonDocument.Parse(json);
            if (doc.RootElement.ValueKind != JsonValueKind.Object)
                return SchemaDecision.Corrupt;
            if (!doc.RootElement.TryGetProperty("SchemaVersion", out var v) &&
                !doc.RootElement.TryGetProperty("schemaVersion", out v))
                return SchemaDecision.LegacyMigrate;
            if (v.ValueKind != JsonValueKind.Number ||
                !v.TryGetInt32(out var schema) || schema < 0)
                return SchemaDecision.Corrupt;
            if (schema > currentSchema) return SchemaDecision.FuturePreserve;
            return schema == currentSchema
                ? SchemaDecision.Current
                : SchemaDecision.LegacyMigrate;
        }
        catch
        {
            return SchemaDecision.Corrupt;
        }
    }
}

/// <summary>
/// Local profile document format (internal). Engine-owned profiles
/// stay engine-owned; this is the validated shape for any local
/// profile file, with the same safety ranges as a live write.
/// </summary>
public sealed class ProfileDocument
{
    public int SchemaVersion { get; set; } =
        PersistenceSchema.ProfileDocumentSchema;
    public string Name { get; set; } = "";
    public List<string> Channels { get; set; } = new();
    public string Effect { get; set; } = "";
    public string Color { get; set; } = "#A020F0";
    public int Brightness { get; set; } = 100;
    public int Speed { get; set; } = 50;

    /// <summary>Whole-document validation; invalid is refused, not repaired.</summary>
    public bool IsValid() =>
        SchemaVersion == PersistenceSchema.ProfileDocumentSchema &&
        !string.IsNullOrWhiteSpace(Name) && Name.Trim().Length <= 64 &&
        Channels.Count is > 0 and <= 64 &&
        Channels.All(c => !string.IsNullOrWhiteSpace(c)) &&
        Channels.Distinct(StringComparer.Ordinal).Count() == Channels.Count &&
        !string.IsNullOrWhiteSpace(Effect) &&
        EffectRegistry.IsValidColour(Color) &&
        Brightness is >= 0 and <= 100 &&
        Speed is >= 0 and <= 100;
}
