using System.Text.Json;
using NrgbWinUI.Models;

namespace NrgbWinUI.Services;

/// <summary>
/// Favourites / history for Lighting Studio, with the same
/// storage contract as every other local document: atomic write
/// with .bak backup, oversize/corrupt/future files quarantined
/// or preserved and never overwritten with an empty default
/// store, whole-document validation (an invalid colour refuses
/// the file, entries are never silently dropped or truncated).
/// A legacy "Palettes" list (saved gradients, feature removed
/// in v1.9) is ignored on load and not written back.
///
/// Caps (12 favourites, 12 history) are the Electron behaviour
/// and are enforced when the user adds an entry, by dropping
/// the oldest entry of that list only; a stored file that
/// already exceeds a cap is refused, not truncated.
/// </summary>
/// <summary>Persisted colour-store document shape.</summary>
public sealed class ColourStoreDocument
{
    public int SchemaVersion { get; set; }
    public List<string> Favourites { get; set; } = new();
    public List<string> History { get; set; } = new();
}

public sealed class ColourStore
{
    // Schema 2 (v2.0): schema 0/1 entries were recorded as
    // inverse-base colours before exact-colour mode, so they
    // display dark/muted and are not the colours the user
    // picked. They are validated but not loaded; the atomic
    // save keeps the old file as .bak. New picks populate an
    // exact history.
    public const int CurrentSchema = 2;
    public const int MaxFavourites = 12;
    public const int MaxHistory = 12;

    public List<string> Favourites { get; } = new();
    public List<string> History { get; } = new();

    /// <summary>Non-null when an existing file could not be
    /// trusted. While set, Save refuses so the original file is
    /// never overwritten; in-memory lists still work for the
    /// session and the reason is shown to the user.</summary>
    public string? LoadError { get; private set; }

    private static string StorePath => Path.Combine(
        Environment.GetFolderPath(
            Environment.SpecialFolder.LocalApplicationData),
        "NRGB-WinUI", "colour-favourites.json");

    private ColourStore() { }

    public static ColourStore Load()
    {
        var store = new ColourStore();
        if (!File.Exists(StorePath)) return store;
        if (TryRead(StorePath, store, out var error))
            return store;
        // Main file untrusted: fall back to the backup for this
        // session, but stay blocked from overwriting the original.
        var backup = new ColourStore();
        if (TryRead(AtomicFileStore.BackupPath(StorePath), backup, out _))
        {
            store.Favourites.AddRange(backup.Favourites);
            store.History.AddRange(backup.History);
        }
        store.LoadError = error ??
            "Saved colours could not be read and were left untouched.";
        return store;
    }

    private static bool TryRead(
        string path, ColourStore into, out string? error)
    {
        error = null;
        try
        {
            if (!File.Exists(path)) return false;
            if (new FileInfo(path).Length >
                PersistenceSchema.MaxDocumentBytes)
            {
                AtomicFileStore.Quarantine(path);
                error = "The saved colours file is oversize and " +
                        "was quarantined, not loaded or overwritten.";
                return false;
            }
            using var json = JsonDocument.Parse(File.ReadAllText(path));
            var root = json.RootElement;
            if (root.ValueKind != JsonValueKind.Object)
                throw new FormatException("not an object");
            // Legacy files have no SchemaVersion; they migrate
            // in memory and are written
            // back with a schema on the next save (the atomic
            // write keeps the legacy file as .bak first). A future
            // schema is preserved untouched.
            var schema = 0;
            if (root.TryGetProperty("SchemaVersion", out var schemaEl))
            {
                if (schemaEl.ValueKind != JsonValueKind.Number ||
                    !schemaEl.TryGetInt32(out schema) || schema < 0)
                    throw new FormatException("bad schema");
                if (schema > CurrentSchema)
                {
                    error = "Saved colours were written by a newer " +
                            "version and were left untouched.";
                    return false;
                }
            }
            foreach (var property in root.EnumerateObject())
                if (property.Name is not ("SchemaVersion" or
                        "Favourites" or "History" or "Palettes"))
                    throw new FormatException("unknown field");
            var favourites = ReadColours(root, "Favourites", MaxFavourites);
            var history = ReadColours(root, "History", MaxHistory);
            // Legacy "Palettes" (saved gradients) is ignored:
            // the gradient feature was removed in v1.9.
            if (favourites is null || history is null)
                throw new FormatException("invalid entries");
            if (schema >= CurrentSchema)
            {
                into.Favourites.AddRange(favourites);
                into.History.AddRange(history);
            }
            // Schema 0/1: legacy inverse-base colours, validated
            // above but deliberately not loaded as exact swatches.
            return true;
        }
        catch
        {
            AtomicFileStore.Quarantine(path);
            error = "The saved colours file is corrupt and was " +
                    "quarantined, not overwritten.";
            return false;
        }
    }

    /// <summary>Strict colour list: present, bounded, every entry
    /// a valid #RRGGBB, no duplicates. Null refuses the file.</summary>
    private static List<string>? ReadColours(
        JsonElement root, string field, int cap)
    {
        if (!root.TryGetProperty(field, out var value) ||
            value.ValueKind != JsonValueKind.Array ||
            value.GetArrayLength() > cap)
            return null;
        var list = new List<string>();
        foreach (var item in value.EnumerateArray())
        {
            if (item.ValueKind != JsonValueKind.String ||
                !EffectRegistry.IsValidColour(item.GetString()))
                return null;
            list.Add(item.GetString()!);
        }
        return list.Distinct(StringComparer.OrdinalIgnoreCase).Count() ==
               list.Count
            ? list
            : null;
    }

    /// <summary>
    /// Persist atomically. Returns null on success or the refusal
    /// reason; a blocked/corrupt original is never overwritten.
    /// </summary>
    public string? Save()
    {
        if (LoadError is not null) return LoadError;
        if (Favourites.Count > MaxFavourites ||
            History.Count > MaxHistory ||
            Favourites.Any(c => !EffectRegistry.IsValidColour(c)) ||
            History.Any(c => !EffectRegistry.IsValidColour(c)))
            return "Saved colours are invalid, so nothing was written.";
        try
        {
            AtomicFileStore.WriteJsonAtomic(
                StorePath,
                new ColourStoreDocument
                {
                    SchemaVersion = CurrentSchema,
                    Favourites = Favourites,
                    History = History
                },
                NrgbJsonContext.Default.ColourStoreDocument);
            return null;
        }
        catch (Exception ex)
        {
            return $"Saved colours were not written: {ex.Message}";
        }
    }

    /// <summary>Record a genuinely new picked colour at the
    /// front of history, capped at 12. A colour already in
    /// history stays exactly where it is: clicking a history
    /// swatch must only select it, never move it to the first
    /// circle (Dawood, 2026-12-17).</summary>
    public void Remember(string hex)
    {
        if (!EffectRegistry.IsValidColour(hex)) return;
        if (History.Any(h =>
                string.Equals(h, hex, StringComparison.OrdinalIgnoreCase)))
            return;
        History.Insert(0, hex);
        if (History.Count > MaxHistory)
            History.RemoveRange(MaxHistory, History.Count - MaxHistory);
    }

    /// <summary>Toggle a favourite (Electron toggleFavourite).</summary>
    public void ToggleFavourite(string hex)
    {
        if (!EffectRegistry.IsValidColour(hex)) return;
        var existing = Favourites.FirstOrDefault(h =>
            string.Equals(h, hex, StringComparison.OrdinalIgnoreCase));
        if (existing is not null)
        {
            Favourites.Remove(existing);
            return;
        }
        Favourites.Insert(0, hex);
        if (Favourites.Count > MaxFavourites)
            Favourites.RemoveRange(
                MaxFavourites, Favourites.Count - MaxFavourites);
    }

    public bool IsFavourite(string hex) => Favourites.Any(h =>
        string.Equals(h, hex, StringComparison.OrdinalIgnoreCase));

}
