namespace NrgbWinUI.Services;

/// <summary>
/// Path and filename safety at every boundary where a name could
/// become a path (profiles, exports, update packages). A name is a
/// plain label: no separators, no traversal, no reserved Windows
/// device names, no trailing dot/space tricks, bounded length.
/// Resolution additionally proves the final path stays inside the
/// intended folder before anything is read or written.
/// </summary>
public static class SafePath
{
    public const int MaxNameChars = 64;

    private static readonly HashSet<string> ReservedNames = new(
        StringComparer.OrdinalIgnoreCase)
    {
        "CON", "PRN", "AUX", "NUL",
        "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7", "COM8", "COM9",
        "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9"
    };

    public static bool IsSafeName(string? name)
    {
        if (string.IsNullOrWhiteSpace(name)) return false;
        var trimmed = name.Trim();
        if (trimmed.Length > MaxNameChars) return false;
        if (trimmed is "." or "..") return false;
        if (trimmed.StartsWith('.')) return false;
        if (trimmed.EndsWith('.') || trimmed.EndsWith(' ')) return false;
        if (trimmed.Contains("..", StringComparison.Ordinal)) return false;
        if (trimmed.Any(c => char.IsControl(c) ||
                             c is '/' or '\\' or ':' or '*' or '?' or
                                 '"' or '<' or '>' or '|'))
            return false;
        var stem = trimmed.Split('.')[0];
        return !ReservedNames.Contains(stem);
    }

    /// <summary>
    /// Resolve a safe name inside a folder, or null when the result
    /// would escape it. Callers treat null as zero-write refusal.
    /// </summary>
    public static string? ResolveWithinFolder(string folder, string? name)
    {
        if (!IsSafeName(name)) return null;
        try
        {
            var root = Path.GetFullPath(folder);
            var full = Path.GetFullPath(Path.Combine(root, name!.Trim()));
            var prefix = root.EndsWith(Path.DirectorySeparatorChar)
                ? root
                : root + Path.DirectorySeparatorChar;
            return full.StartsWith(prefix, StringComparison.OrdinalIgnoreCase)
                ? full
                : null;
        }
        catch
        {
            return null;
        }
    }
}
