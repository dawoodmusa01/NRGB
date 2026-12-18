using System.Text.Json;
using System.Text.Json.Serialization.Metadata;
using NrgbWinUI.Models;

namespace NrgbWinUI.Services;

/// <summary>
/// Crash-safe local JSON storage for settings and the last look.
///
/// Writes are atomic: content goes to a unique temp file in the
/// same folder, is flushed to disk, the previous file is kept as
/// a .bak backup, then the temp file replaces the target in one
/// move. A crash or power loss mid-write therefore leaves either
/// the old file or the new file, never a half-written one.
///
/// Reads never crash the app: a corrupt main file is quarantined
/// (copied aside with a timestamp, not deleted), the .bak backup
/// is tried next, and only then do defaults apply.
/// </summary>
public static class AtomicFileStore
{
    public static string BackupPath(string path) => path + ".bak";

    /// <summary>Atomically write text, keeping the previous file as .bak.</summary>
    public static void WriteTextAtomic(string path, string content)
    {
        var folder = Path.GetDirectoryName(path);
        if (!string.IsNullOrEmpty(folder)) Directory.CreateDirectory(folder);
        var tmp = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
        try
        {
            using (var stream = new FileStream(tmp, FileMode.CreateNew,
                       FileAccess.Write, FileShare.None))
            using (var writer = new StreamWriter(stream))
            {
                writer.Write(content);
                writer.Flush();
                stream.Flush(flushToDisk: true);
            }
            if (File.Exists(path) && IsParseableJson(path))
            {
                // Keep the last good file recoverable before replacing
                // it. A corrupt main file never overwrites a good .bak.
                var backupTmp = BackupPath(path) + "." +
                                Guid.NewGuid().ToString("N") + ".tmp";
                File.Copy(path, backupTmp);
                File.Move(backupTmp, BackupPath(path), overwrite: true);
            }
            File.Move(tmp, path, overwrite: true);
        }
        finally
        {
            try { if (File.Exists(tmp)) File.Delete(tmp); }
            catch { /* a stray temp file must never break saving */ }
        }
    }

    private static bool IsParseableJson(string path)
    {
        try
        {
            // Bounded: an oversize file is never loaded whole
            // just to decide whether it may become the backup.
            if (new FileInfo(path).Length >
                PersistenceSchema.MaxDocumentBytes)
                return false;
            using var doc = JsonDocument.Parse(File.ReadAllText(path));
            return doc.RootElement.ValueKind == JsonValueKind.Object;
        }
        catch { return false; }
    }

    /// <summary>Async wrapper so file IO never blocks the UI thread.</summary>
    public static Task WriteTextAtomicAsync(string path, string content) =>
        Task.Run(() => WriteTextAtomic(path, content));

    public static void WriteJsonAtomic<T>(
        string path, T value, JsonTypeInfo<T> typeInfo) =>
        WriteTextAtomic(path, JsonSerializer.Serialize(value, typeInfo));

    public static Task WriteJsonAtomicAsync<T>(
        string path, T value, JsonTypeInfo<T> typeInfo) =>
        WriteTextAtomicAsync(path,
            JsonSerializer.Serialize(value, typeInfo));

    /// <summary>
    /// Read JSON with recovery: main file, then .bak backup, then
    /// null (caller applies defaults). A corrupt file is
    /// quarantined aside for inspection instead of being deleted
    /// or crashing startup. A missing file is simply null.
    /// </summary>
    public static T? ReadJsonWithRecovery<T>(
        string path, JsonTypeInfo<T> typeInfo) where T : class
    {
        var value = TryRead(path, typeInfo, quarantineOnCorrupt: true);
        if (value is not null) return value;
        return TryRead(
            BackupPath(path), typeInfo, quarantineOnCorrupt: false);
    }

    public static Task<T?> ReadJsonWithRecoveryAsync<T>(
        string path, JsonTypeInfo<T> typeInfo) where T : class =>
        Task.Run(() => ReadJsonWithRecovery(path, typeInfo));

    private static T? TryRead<T>(
        string path, JsonTypeInfo<T> typeInfo,
        bool quarantineOnCorrupt) where T : class
    {
        try
        {
            if (!File.Exists(path)) return null;
            // Oversized documents are corrupt/hostile, never loaded
            // into memory whole and never repaired into defaults
            // over the original: quarantine preserves the evidence.
            if (new FileInfo(path).Length > PersistenceSchema.MaxDocumentBytes)
            {
                if (quarantineOnCorrupt) Quarantine(path);
                return null;
            }
            return JsonSerializer.Deserialize(File.ReadAllText(path), typeInfo);
        }
        catch
        {
            // Corrupt or unreadable: quarantine a copy, never crash,
            // never silently destroy the only evidence of the data.
            if (quarantineOnCorrupt) Quarantine(path);
            return null;
        }
    }

    /// <summary>Copy a corrupt file aside with a timestamp; bounded and best-effort.</summary>
    public static void Quarantine(string path)
    {
        try
        {
            if (!File.Exists(path)) return;
            var stamp = DateTime.UtcNow.ToString("yyyyMMddHHmmss");
            var quarantine = $"{path}.corrupt-{stamp}";
            if (!File.Exists(quarantine))
                File.Copy(path, quarantine);
            PruneQuarantine(path);
        }
        catch
        {
            // Recovery must never throw into startup or saving.
        }
    }

    /// <summary>Bounded quarantine retention: newest copies only.</summary>
    public const int MaxQuarantineCopies = 5;

    public static void PruneQuarantine(string path)
    {
        try
        {
            var folder = Path.GetDirectoryName(path);
            var name = Path.GetFileName(path);
            if (string.IsNullOrEmpty(folder) || !Directory.Exists(folder))
                return;
            var copies = Directory.GetFiles(folder, name + ".corrupt-*")
                .OrderByDescending(f => f, StringComparer.Ordinal)
                .Skip(MaxQuarantineCopies);
            foreach (var old in copies)
                try { File.Delete(old); } catch { /* best-effort */ }
        }
        catch { /* retention must never break recovery */ }
    }

    /// <summary>
    /// Backup taken before any destructive migration. The original
    /// is copied aside first; migration only proceeds when this
    /// returns true, so a failed migration can always roll back.
    /// </summary>
    public static bool BackupBeforeMigration(string path)
    {
        try
        {
            if (!File.Exists(path)) return true;
            var stamp = DateTime.UtcNow.ToString("yyyyMMddHHmmss");
            var backup = $"{path}.pre-migration-{stamp}.bak";
            File.Copy(path, backup, overwrite: false);
            return File.Exists(backup);
        }
        catch { return false; }
    }

    /// <summary>
    /// Roll back to the .bak backup. The backup must parse before
    /// it replaces anything, and the current file is quarantined
    /// first, so rollback itself never destroys evidence.
    /// </summary>
    public static bool RestoreFromBackup(string path)
    {
        try
        {
            var backup = BackupPath(path);
            if (!File.Exists(backup) || !IsParseableJson(backup))
                return false;
            if (File.Exists(path)) Quarantine(path);
            var tmp = path + "." + Guid.NewGuid().ToString("N") + ".tmp";
            File.Copy(backup, tmp);
            File.Move(tmp, path, overwrite: true);
            return IsParseableJson(path);
        }
        catch { return false; }
    }
}
