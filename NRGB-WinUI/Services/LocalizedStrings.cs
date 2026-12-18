namespace NrgbWinUI.Services;

/// <summary>
/// Localization-ready string table for service-layer messages.
/// Keys are stable; English is the complete fallback, and a
/// missing translation falls back to English rather than showing
/// a key or blank text. The frozen visual tree does not bind to
/// this table yet (documented gap in PRODUCTION-READINESS.md);
/// new service messages should be added here, not hard-coded.
/// </summary>
public static class LocalizedStrings
{
    private static readonly Dictionary<string, string> English = new()
    {
        ["engine.ready"] = "Engine ready",
        ["engine.unavailable"] = "Engine unavailable",
        ["engine.needsRedetect"] =
            "The connection was interrupted. Nothing was repeated " +
            "automatically; detect again before applying.",
        ["apply.partial"] =
            "Partially applied; only the confirmed channels changed",
        ["apply.unsupported"] =
            "Not supported on this hardware; nothing was sent",
        ["device.disconnected"] =
            "Device disconnected; it is not controllable until detected again",
        ["update.refused"] =
            "Update refused; the package was not opened or run",
        ["diagnostics.exportContents"] =
            "Timestamped log lines with secrets redacted; no settings or profiles"
    };

    private static readonly Dictionary<string, Dictionary<string, string>>
        ByCulture = new(StringComparer.OrdinalIgnoreCase)
        {
            ["en"] = English
        };

    public static string Get(string key, string? culture = null)
    {
        if (!string.IsNullOrWhiteSpace(culture))
        {
            var language = culture.Split('-')[0];
            if (ByCulture.TryGetValue(language, out var table) &&
                table.TryGetValue(key, out var text))
                return text;
        }
        return English.TryGetValue(key, out var fallback) ? fallback : key;
    }

    public static IReadOnlyCollection<string> Keys => English.Keys;
}
