using System.Text;
using System.Text.RegularExpressions;

namespace NrgbWinUI.Services;

public enum LogSeverity { Debug, Info, Warning, Error }

/// <summary>
/// Structured, bounded, local-only diagnostics.
///
/// - Every entry: UTC timestamp, severity, category, message.
/// - In-memory ring is capped; the file rotates at a size cap and
///   keeps a bounded number of generations. Nothing grows without
///   bound, however long the app runs.
/// - Secrets are redacted before anything is stored: user-profile
///   paths, tokens/passwords/keys in key=value form, and long hex
///   blobs. Lighting colours and channel names are not secrets.
/// - No auto-upload, no network, no telemetry: the only way data
///   leaves is <see cref="ExportAsync"/>, an explicit user action
///   whose file starts by explaining exactly what it contains.
/// - Writing never throws and never blocks the UI thread: callers
///   enqueue into the ring; flushing is async and best-effort.
/// </summary>
public static class DiagnosticsLog
{
    /// <summary>Native version shown in diagnostics/package metadata.</summary>
    public const string NativeVersion = "2.6";

    public const int MaxRingEntries = 500;
    public const int MaxEntryChars = 1024;
    public const long MaxFileBytes = 512 * 1024;
    public const int MaxGenerations = 3;
    public const bool AutoUploadEnabled = false;

    private static readonly object Gate = new();
    private static readonly Queue<string> Ring = new();

    private static string Folder => Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
        "NRGB-WinUI", "logs");
    private static string FilePath => Path.Combine(Folder, "diagnostics.log");

    /// <summary>
    /// Build identifier for diagnostics: Native version plus the
    /// build date of the running executable. No commit is invented
    /// when none is embedded.
    /// </summary>
    public static string BuildIdentifier
    {
        get
        {
            try
            {
                var exe = Environment.ProcessPath;
                var built = string.IsNullOrEmpty(exe)
                    ? "unknown-date"
                    : File.GetLastWriteTimeUtc(exe)
                        .ToString("yyyy-MM-dd");
                return $"N/RGB Native {NativeVersion} (built {built} UTC)";
            }
            catch
            {
                return $"N/RGB Native {NativeVersion}";
            }
        }
    }

    public static void Write(LogSeverity severity, string category, string message)
    {
        try
        {
            var entry = Format(DateTimeOffset.UtcNow, severity, category, message);
            lock (Gate)
            {
                Ring.Enqueue(entry);
                while (Ring.Count > MaxRingEntries) Ring.Dequeue();
            }
        }
        catch
        {
            // Logging must never break the app it describes.
        }
    }

    public static string Format(
        DateTimeOffset when, LogSeverity severity, string category, string message)
    {
        var safeCategory = Redact(category ?? "general");
        var safeMessage = Redact(message ?? "");
        var line = $"{when:yyyy-MM-ddTHH:mm:ss.fffZ} " +
                   $"[{severity.ToString().ToUpperInvariant()}] " +
                   $"{safeCategory}: {safeMessage}";
        return line.Length <= MaxEntryChars
            ? line
            : line[..MaxEntryChars] + " [truncated]";
    }

    private static readonly Regex KeyValueSecret = new(
        @"(?i)\b(password|passwd|pwd|token|secret|api[_-]?key|authorization|cookie|session)\b\s*[:=]\s*(""[^""]*""|'[^']*'|\S+)",
        RegexOptions.Compiled);
    private static readonly Regex BearerSecret = new(
        @"(?i)\b(bearer|basic)\s+[A-Za-z0-9._~+/=-]{8,}",
        RegexOptions.Compiled);
    private static readonly Regex UncPath = new(
        @"\\\\[^\\\s]+\\[^\\\s]+",
        RegexOptions.Compiled);
    private static readonly Regex LongHex = new(
        @"\b[0-9a-fA-F]{40,}\b", RegexOptions.Compiled);
    private static readonly Regex UserPath = new(
        @"(?i)[A-Z]:\\Users\\[^\\\s]+", RegexOptions.Compiled);

    /// <summary>Remove secrets and user-identifying paths from text.</summary>
    public static string Redact(string text)
    {
        if (string.IsNullOrEmpty(text)) return "";
        var result = KeyValueSecret.Replace(text, "$1=[redacted]");
        result = BearerSecret.Replace(result, "$1 [redacted]");
        result = LongHex.Replace(result, "[redacted]");
        result = UserPath.Replace(result, @"C:\Users\[user]");
        result = UncPath.Replace(result, @"\\[server]\[share]");
        var profile = Environment.GetFolderPath(
            Environment.SpecialFolder.UserProfile);
        if (!string.IsNullOrEmpty(profile))
            result = result.Replace(profile, "[user-profile]",
                StringComparison.OrdinalIgnoreCase);
        return result.Replace("\r", " ").Replace("\n", " ");
    }

    private static readonly SemaphoreSlim FlushGate = new(1, 1);

    /// <summary>Append the ring to the rotating file, off the UI thread.
    /// Flushes are serialised: concurrent appends/rotations can
    /// neither interleave nor lose entries to a sharing error.</summary>
    public static async Task FlushAsync()
    {
        await FlushGate.WaitAsync().ConfigureAwait(false);
        try
        {
            await Task.Run(() =>
            {
                try
                {
                    string[] entries;
                    lock (Gate)
                    {
                        entries = Ring.ToArray();
                        Ring.Clear();
                    }
                    if (entries.Length == 0) return;
                    try
                    {
                        Directory.CreateDirectory(Folder);
                        RotateIfNeeded();
                        File.AppendAllLines(
                            FilePath, entries, Encoding.UTF8);
                    }
                    catch
                    {
                        // Requeue (bounded) so a transient write
                        // failure does not silently lose entries.
                        lock (Gate)
                        {
                            foreach (var entry in entries)
                            {
                                Ring.Enqueue(entry);
                                while (Ring.Count > MaxRingEntries)
                                    Ring.Dequeue();
                            }
                        }
                    }
                }
                catch
                {
                    // Best-effort only.
                }
            }).ConfigureAwait(false);
        }
        finally
        {
            FlushGate.Release();
        }
    }

    private static void RotateIfNeeded()
    {
        try
        {
            if (!File.Exists(FilePath) ||
                new FileInfo(FilePath).Length < MaxFileBytes)
                return;
            for (var i = MaxGenerations - 1; i >= 1; i--)
            {
                var from = $"{FilePath}.{i}";
                var to = $"{FilePath}.{i + 1}";
                if (File.Exists(from)) File.Move(from, to, overwrite: true);
            }
            File.Move(FilePath, $"{FilePath}.1", overwrite: true);
            var oldest = $"{FilePath}.{MaxGenerations + 1}";
            if (File.Exists(oldest)) File.Delete(oldest);
        }
        catch
        {
            // Rotation failure never blocks logging or the app.
        }
    }

    /// <summary>
    /// Explicit user export only. The file explains its contents
    /// first: build identifier, timestamps, severities, engine
    /// state transitions and redacted errors. It contains no
    /// settings values, no profile contents and no secrets, and
    /// it is never sent anywhere by the app.
    /// </summary>
    public static async Task<string> ExportAsync(string destinationPath)
    {
        // The destination is the user's explicit choice, but it
        // must never overwrite the app's own settings/profile
        // data or land inside the config folder by accident.
        if (string.IsNullOrWhiteSpace(destinationPath) ||
            !Path.IsPathFullyQualified(destinationPath))
            throw new ArgumentException(
                "Choose a full destination path for the export.",
                nameof(destinationPath));
        var fullDestination = Path.GetFullPath(destinationPath);
        var configFolder = Path.GetFullPath(Path.Combine(
            Environment.GetFolderPath(
                Environment.SpecialFolder.LocalApplicationData),
            "NRGB-WinUI"));
        if (fullDestination.StartsWith(
                configFolder + Path.DirectorySeparatorChar,
                StringComparison.OrdinalIgnoreCase) ||
            Directory.Exists(fullDestination))
            throw new ArgumentException(
                "The export cannot overwrite N/RGB settings data; " +
                "choose a file outside the app data folder.",
                nameof(destinationPath));
        await FlushAsync();
        var header = new StringBuilder()
            .AppendLine("N/RGB diagnostics export")
            .AppendLine(BuildIdentifier)
            .AppendLine($"Exported {DateTimeOffset.UtcNow:yyyy-MM-ddTHH:mm:ssZ}")
            .AppendLine("Contents: timestamped severity log lines about " +
                        "engine state and errors, with secrets and user " +
                        "paths redacted. No settings, profiles " +
                        "or personal files are included, and " +
                        "profile contents are not included. This " +
                        "file was created only because you asked " +
                        "for it and has not been sent anywhere.")
            .AppendLine("---")
            .ToString();
        // Bounded read: rotation caps the file, and even if
        // rotation failed the export never loads an unbounded log.
        string body;
        if (!File.Exists(FilePath))
        {
            body = "(no log entries yet)";
        }
        else
        {
            await using var stream = File.OpenRead(FilePath);
            var length = Math.Min(stream.Length, MaxFileBytes * 2);
            if (stream.Length > length)
                stream.Seek(stream.Length - length, SeekOrigin.Begin);
            using var reader = new StreamReader(stream, Encoding.UTF8);
            body = await reader.ReadToEndAsync();
        }
        await AtomicFileStore.WriteTextAtomicAsync(
            fullDestination, header + body);
        return fullDestination;
    }
}
