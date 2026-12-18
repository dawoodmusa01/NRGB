using System.Text.Json;
using NrgbWinUI.Models;

namespace NrgbWinUI.Services;

/// <summary>
/// Local store for the one authoritative profile-look document
/// (Models/LightingProfileDocument), shared by Sync Center and
/// Settings. The engine owns the hardware profile; this store is
/// the validated local completion (base colour + every
/// colour-engine value) so both surfaces restore the exact
/// same screen.
///
/// Safety contract:
/// - Writes are atomic with a .bak backup (AtomicFileStore).
/// - A corrupt, oversize or future-schema file is quarantined /
///   preserved and is NEVER overwritten with defaults or an empty
///   store: saving refuses until the file is dealt with, so the
///   only copy of the data is never destroyed by this code.
/// - The whole collection validates or the whole file refuses;
///   individual profiles are never silently dropped.
/// - Legacy profile-looks.json mirrors (the old Sync/Settings
///   shape) migrate only when every entry is complete and valid,
///   after a pre-migration backup; an incomplete legacy entry
///   blocks migration instead of being filled from defaults.
/// </summary>
public static class ProfileDocumentStore
{
    /// <summary>Bounded collection; more is refused whole.</summary>
    public const int MaxProfiles = 256;

    private static string StorePath => Path.Combine(
        Environment.GetFolderPath(
            Environment.SpecialFolder.LocalApplicationData),
        "NRGB-WinUI", "profile-documents.json");

    private static string LegacyMirrorPath => Path.Combine(
        Environment.GetFolderPath(
            Environment.SpecialFolder.LocalApplicationData),
        "NRGB-WinUI", "profile-looks.json");

    public sealed record LoadResult(
        Dictionary<string, LightingProfileDocument> Documents,
        string? Error, bool Blocked);

    /// <summary>
    /// Load all documents. Blocked=true means an existing file
    /// could not be trusted (corrupt/oversize/future) and must
    /// not be overwritten; Documents is then empty for display
    /// only and Save/Remove will refuse.
    /// </summary>
    public static LoadResult Load()
    {
        var result = LoadFrom(StorePath);
        if (result is not null) return result;
        // No document store yet: one-time legacy migration.
        var migrated = TryMigrateLegacy();
        if (migrated is not null) return migrated;
        return new LoadResult(
            new Dictionary<string, LightingProfileDocument>(
                StringComparer.OrdinalIgnoreCase), null, false);
    }

    private static LoadResult? LoadFrom(string path)
    {
        if (!File.Exists(path)) return null;
        var parsed = TryRead(path, out var error);
        if (parsed is not null)
            return new LoadResult(parsed, null, false);
        // Main file untrusted: try the backup for display, but
        // stay blocked so a save cannot overwrite the evidence.
        var backup = TryRead(AtomicFileStore.BackupPath(path), out _);
        return new LoadResult(
            backup ?? new Dictionary<string, LightingProfileDocument>(
                StringComparer.OrdinalIgnoreCase),
            error ?? "The saved profile looks could not be read " +
                     "and were left untouched.",
            Blocked: true);
    }

    private static Dictionary<string, LightingProfileDocument>?
        TryRead(string path, out string? error)
    {
        error = null;
        try
        {
            if (!File.Exists(path)) return null;
            if (new FileInfo(path).Length >
                PersistenceSchema.MaxDocumentBytes)
            {
                AtomicFileStore.Quarantine(path);
                error = "The saved profile looks file is oversize " +
                        "and was quarantined, not loaded or overwritten.";
                return null;
            }
            using var json = JsonDocument.Parse(File.ReadAllText(path));
            if (json.RootElement.ValueKind != JsonValueKind.Object)
            {
                AtomicFileStore.Quarantine(path);
                error = "The saved profile looks file is corrupt " +
                        "and was quarantined, not overwritten.";
                return null;
            }
            var documents = new Dictionary<string,
                LightingProfileDocument>(StringComparer.OrdinalIgnoreCase);
            foreach (var entry in json.RootElement.EnumerateObject())
            {
                if (documents.Count >= MaxProfiles)
                {
                    error = "Too many saved profile looks; the file " +
                            "was refused whole, not truncated.";
                    return null;
                }
                var doc = LightingProfileDocument.TryParse(
                    entry.Value, out var docError);
                if (doc is null)
                {
                    error = docError ??
                        "A saved profile look is invalid; the file " +
                        "was refused whole, not repaired.";
                    return null;
                }
                if (!string.Equals(doc.Name, entry.Name,
                        StringComparison.OrdinalIgnoreCase))
                {
                    error = "A saved profile look name does not " +
                            "match its entry; the file was refused.";
                    return null;
                }
                if (!documents.TryAdd(doc.Name, doc))
                {
                    error = "Duplicate saved profile look names; " +
                            "the file was refused whole.";
                    return null;
                }
            }
            return documents;
        }
        catch
        {
            AtomicFileStore.Quarantine(path);
            error = "The saved profile looks file is corrupt and " +
                    "was quarantined, not overwritten.";
            return null;
        }
    }

    /// <summary>Save one document atomically. Refuses (with the
    /// reason) when the existing store is blocked/corrupt/future,
    /// so a good file is never replaced by a partial one.</summary>
    public static string? Save(LightingProfileDocument document)
    {
        if (document.Validate() is { } invalid) return invalid;
        var loaded = Load();
        if (loaded.Blocked)
            return loaded.Error ??
                   "The saved profile looks could not be read, so " +
                   "nothing was overwritten.";
        var documents = loaded.Documents;
        if (!documents.ContainsKey(document.Name) &&
            documents.Count >= MaxProfiles)
            return "Too many saved profiles; delete one first. " +
                   "Nothing was overwritten.";
        documents[document.Name] = document;
        return WriteAll(documents);
    }

    /// <summary>Remove one document. Same blocked-store refusal.</summary>
    public static string? Remove(string name)
    {
        var loaded = Load();
        if (loaded.Blocked)
            return loaded.Error ??
                   "The saved profile looks could not be read, so " +
                   "nothing was overwritten.";
        if (!loaded.Documents.Remove(name)) return null;
        return WriteAll(loaded.Documents);
    }

    // ---------- rename / duplicate / favourite / import / export ----------
    // Local-document operations only. The engine protocol has no
    // evidenced profile-rename/duplicate/favourite command, so
    // none is invented or sent: renaming here renames the local
    // look document, and the UI must not claim the engine
    // profile was renamed. Every operation is one atomic
    // whole-collection write; a refusal writes nothing.

    /// <summary>Rename one local document. Refuses when the
    /// source is missing, the new name is invalid, or the new
    /// name already exists (never overwrites another profile).</summary>
    public static string? Rename(string oldName, string newName)
    {
        if (LightingProfileDocument.ValidateName(newName, out var name)
                is { } invalid)
            return invalid;
        var loaded = Load();
        if (loaded.Blocked)
            return loaded.Error ??
                   "Saved profiles could not be read, so nothing changed.";
        if (!loaded.Documents.TryGetValue(oldName, out var doc))
            return "That profile was not found, so nothing changed.";
        if (loaded.Documents.ContainsKey(name) &&
            !string.Equals(name, oldName,
                StringComparison.OrdinalIgnoreCase))
            return "A profile with that name already exists, " +
                   "so nothing was overwritten.";
        loaded.Documents.Remove(oldName);
        doc.Name = name;
        loaded.Documents[name] = doc;
        return WriteAll(loaded.Documents);
    }

    /// <summary>Duplicate one local document under a new name.</summary>
    public static string? Duplicate(string sourceName, string newName)
    {
        if (LightingProfileDocument.ValidateName(newName, out var name)
                is { } invalid)
            return invalid;
        var loaded = Load();
        if (loaded.Blocked)
            return loaded.Error ??
                   "Saved profiles could not be read, so nothing changed.";
        if (!loaded.Documents.TryGetValue(sourceName, out var source))
            return "That profile was not found, so nothing changed.";
        if (loaded.Documents.ContainsKey(name))
            return "A profile with that name already exists, " +
                   "so nothing was overwritten.";
        if (loaded.Documents.Count >= MaxProfiles)
            return "Too many saved profiles; delete one first. " +
                   "Nothing was overwritten.";
        var copy = Clone(source, name);
        if (copy.Validate() is { } error) return error;
        loaded.Documents[name] = copy;
        return WriteAll(loaded.Documents);
    }

    /// <summary>Set/clear the local favourite marker.</summary>
    public static string? SetFavourite(string name, bool favourite)
    {
        var loaded = Load();
        if (loaded.Blocked)
            return loaded.Error ??
                   "Saved profiles could not be read, so nothing changed.";
        if (!loaded.Documents.TryGetValue(name, out var doc))
            return "That profile was not found, so nothing changed.";
        doc.Favourite = favourite;
        return WriteAll(loaded.Documents);
    }

    /// <summary>Export one document as JSON text, or null with
    /// the reason. Export contains the look only: no paths, no
    /// settings, no secrets.</summary>
    public static string? Export(string name, out string? error)
    {
        var doc = Get(name);
        if (doc is null)
        {
            error = "That profile was not found, so nothing was exported.";
            return null;
        }
        error = doc.Validate();
        return error is null
            ? JsonSerializer.Serialize(
                doc, NrgbJsonContext.Default.LightingProfileDocument)
            : null;
    }

    /// <summary>
    /// Import one document from JSON text. The whole document
    /// must parse strictly and validate; an invalid import
    /// writes nothing. A name collision refuses unless the
    /// caller explicitly confirmed overwrite. Import never
    /// applies lighting and never sends anything to the engine.
    /// </summary>
    public static string? Import(string json, bool overwriteConfirmed)
    {
        if (string.IsNullOrWhiteSpace(json) ||
            System.Text.Encoding.UTF8.GetByteCount(json) >
                PersistenceSchema.MaxDocumentBytes)
            return "That profile file is empty or oversize, " +
                   "so nothing was imported.";
        LightingProfileDocument? doc;
        try
        {
            using var parsed = JsonDocument.Parse(json);
            doc = LightingProfileDocument.TryParse(
                parsed.RootElement, out var parseError);
            if (doc is null)
                return parseError ??
                       "That profile is invalid, so nothing was imported.";
        }
        catch
        {
            return "That profile file is not valid JSON, " +
                   "so nothing was imported.";
        }
        // Removed gradient feature (v1.9): a gradient/custom
        // profile is refused whole on import, never silently
        // converted or applied.
        if (EffectRegistry.IsLegacyGradientName(doc.Effect))
            return "This profile uses the removed gradient " +
                   "feature, so nothing was imported or applied.";
        var loaded = Load();
        if (loaded.Blocked)
            return loaded.Error ??
                   "Saved profiles could not be read, so nothing was imported.";
        if (loaded.Documents.ContainsKey(doc.Name) &&
            !overwriteConfirmed)
            return "A profile with that name already exists. " +
                   "Confirm overwrite to replace it; nothing " +
                   "was imported yet.";
        if (!loaded.Documents.ContainsKey(doc.Name) &&
            loaded.Documents.Count >= MaxProfiles)
            return "Too many saved profiles; delete one first. " +
                   "Nothing was imported.";
        loaded.Documents[doc.Name] = doc;
        return WriteAll(loaded.Documents);
    }

    private static LightingProfileDocument Clone(
        LightingProfileDocument source, string name) => new()
    {
        SchemaVersion = source.SchemaVersion,
        Name = name,
        Effect = source.Effect,
        Color = source.Color,
        Brightness = source.Brightness,
        Speed = source.Speed,
        HueShift = 0,
        ColourSaturation = source.ColourSaturation,
        ColourLightness = source.ColourLightness,
        Gamma = source.Gamma,
        RedGain = source.RedGain,
        GreenGain = source.GreenGain,
        BlueGain = source.BlueGain,
        Channels = source.Channels.ToList(),
        Enabled = source.Enabled,
        Favourite = source.Favourite
    };

    /// <summary>One document by name, or null. A blocked store
    /// still returns a backup document for restore display; the
    /// caller must surface Load().Error when it matters.</summary>
    public static LightingProfileDocument? Get(string name) =>
        Load().Documents.TryGetValue(name, out var doc) ? doc : null;

    private static string? WriteAll(
        Dictionary<string, LightingProfileDocument> documents)
    {
        try
        {
            // Re-validate the whole collection before writing: a
            // single invalid document refuses the write whole.
            foreach (var doc in documents.Values)
                if (doc.Validate() is { } invalid) return invalid;
            AtomicFileStore.WriteJsonAtomic(
                StorePath, documents,
                NrgbJsonContext.Default
                    .DictionaryStringLightingProfileDocument);
            return null;
        }
        catch (Exception ex)
        {
            return $"The profile look was not saved locally: {ex.Message}";
        }
    }

    // ---------- legacy mirror migration (all-or-nothing) ----------

    /// <summary>
    /// Migrate the legacy profile-looks.json mirror shape
    /// (Effect enum name, Hue/Sat/Light, Gains[3], Selected,
    /// Enabled; old Stops/CustomMode gradient fields are ignored
    /// and a gradient/custom look migrates as Static) into
    /// documents. Every entry must be complete and valid and its
    /// effect must resolve to a registry backend name; otherwise
    /// migration
    /// refuses and the legacy file is left exactly as it is.
    /// The legacy file is backed up before the new store is
    /// written and is never deleted by migration.
    /// </summary>
    private static LoadResult? TryMigrateLegacy()
    {
        if (!File.Exists(LegacyMirrorPath)) return null;
        try
        {
            if (new FileInfo(LegacyMirrorPath).Length >
                PersistenceSchema.MaxDocumentBytes)
                return BlockedLegacy(
                    "The old saved profile looks file is oversize " +
                    "and was left untouched.");
            using var json = JsonDocument.Parse(
                File.ReadAllText(LegacyMirrorPath));
            if (json.RootElement.ValueKind != JsonValueKind.Object)
                return BlockedLegacy(
                    "The old saved profile looks file is corrupt " +
                    "and was left untouched.");
            var documents = new Dictionary<string,
                LightingProfileDocument>(StringComparer.OrdinalIgnoreCase);
            foreach (var entry in json.RootElement.EnumerateObject())
            {
                if (documents.Count >= MaxProfiles)
                    return BlockedLegacy(
                        "Too many old saved profile looks; migration " +
                        "was refused, not truncated.");
                var doc = MigrateEntry(entry.Name, entry.Value);
                if (doc is null)
                    return BlockedLegacy(
                        "An old saved profile look is incomplete or " +
                        "invalid, so migration was refused and the " +
                        "old file was left untouched.");
                if (!documents.TryAdd(doc.Name, doc))
                    return BlockedLegacy(
                        "Duplicate old profile names; migration was " +
                        "refused and the old file was left untouched.");
            }
            if (!AtomicFileStore.BackupBeforeMigration(LegacyMirrorPath))
                return BlockedLegacy(
                    "The old profile looks could not be backed up, " +
                    "so migration did not run.");
            var writeError = WriteAll(documents);
            if (writeError is not null)
                return new LoadResult(documents, writeError, true);
            return new LoadResult(documents, null, false);
        }
        catch
        {
            return BlockedLegacy(
                "The old saved profile looks file is corrupt and " +
                "was left untouched.");
        }
    }

    private static LoadResult BlockedLegacy(string error) => new(
        new Dictionary<string, LightingProfileDocument>(
            StringComparer.OrdinalIgnoreCase), error, Blocked: true);

    private static LightingProfileDocument? MigrateEntry(
        string name, JsonElement e)
    {
        if (e.ValueKind != JsonValueKind.Object) return null;
        string? Text(string field) =>
            e.TryGetProperty(field, out var v) &&
            v.ValueKind == JsonValueKind.String ? v.GetString() : null;
        int? Int(string field) =>
            e.TryGetProperty(field, out var v) &&
            v.ValueKind == JsonValueKind.Number &&
            v.TryGetInt32(out var n) ? n : null;
        bool? Bool(string field) =>
            e.TryGetProperty(field, out var v) &&
            v.ValueKind is JsonValueKind.True or JsonValueKind.False
                ? v.GetBoolean() : null;
        List<string>? Texts(string field)
        {
            if (!e.TryGetProperty(field, out var v) ||
                v.ValueKind != JsonValueKind.Array ||
                v.GetArrayLength() > 64)
                return null;
            var list = new List<string>();
            foreach (var item in v.EnumerateArray())
            {
                if (item.ValueKind != JsonValueKind.String) return null;
                list.Add(item.GetString()!);
            }
            return list;
        }

        var effectName = Text("Effect");
        var custom = Bool("CustomMode");
        var gains = e.TryGetProperty("Gains", out var gainsEl) &&
                    gainsEl.ValueKind == JsonValueKind.Array &&
                    gainsEl.GetArrayLength() == 3 &&
                    gainsEl.EnumerateArray().All(g =>
                        g.ValueKind == JsonValueKind.Number &&
                        g.TryGetInt32(out _))
            ? gainsEl.EnumerateArray()
                .Select(g => g.GetInt32()).ToArray()
            : null;
        if (effectName is null || gains is null ||
            Text("Color") is null ||
            Texts("Selected") is null || Bool("Enabled") is null ||
            Int("Brightness") is null || Int("Speed") is null ||
            Int("Hue") is null || Int("Sat") is null ||
            Int("Light") is null || Int("Gamma") is null)
            return null;
        // Legacy Effect is the design enum name; the document
        // stores the canonical backend name. A legacy gradient
        // look (CustomMode, or Gradient/CustomRainbow/MultiColour)
        // migrates as Static with its stops ignored. An
        // undefined/numeric enum value refuses migration.
        string backendEffect;
        if (custom == true || effectName is "Gradient" or
                "CustomRainbow" or "MultiColour")
        {
            backendEffect = "static";
        }
        else
        {
            if (!Enum.TryParse<EffectId>(effectName, out var id) ||
                !Enum.IsDefined(id) ||
                id.ToString() != effectName)
                return null;
            backendEffect = EffectRegistry.Definition(id).BackendName;
        }
        var doc = new LightingProfileDocument
        {
            Name = name,
            Effect = backendEffect,
            Color = Text("Color")!,
            Brightness = Int("Brightness")!.Value,
            Speed = Int("Speed")!.Value,
            HueShift = 0, // legacy hue ignored (feature removed)
            ColourSaturation = Int("Sat")!.Value,
            ColourLightness = Int("Light")!.Value,
            Gamma = Int("Gamma")!.Value,
            RedGain = gains[0],
            GreenGain = gains[1],
            BlueGain = gains[2],
            Channels = Texts("Selected")!,
            Enabled = Bool("Enabled")!.Value
        };
        return doc.Validate() is null ? doc : null;
    }
}
