using System.Text.Json;
using NrgbWinUI.Models;

namespace NrgbWinUI.Services;

/// <summary>Persisted shell state: last page + window bounds.</summary>
public sealed class WindowState
{
    /// <summary>Internal storage schema (never displayed).</summary>
    public int SchemaVersion { get; set; } = 1;
    public string Page { get; set; } = nameof(NavId.Home);
    public double? X { get; set; }
    public double? Y { get; set; }
    public double? Width { get; set; }
    public double? Height { get; set; }
    public bool Maximised { get; set; }

    public NavId PageId =>
        Enum.TryParse<NavId>(Page, out var page) &&
        Enum.IsDefined(page)
            ? page
            : NavId.Home;

    /// <summary>Bounds are usable only when finite and sane;
    /// anything else means "use the default placement", never
    /// a window restored off-screen or at a hostile size. The
    /// shell must still clamp to the current display work area
    /// (monitor/DPI changes are a shell concern).</summary>
    public bool HasUsableBounds =>
        X is { } x && Y is { } y &&
        Width is { } w && Height is { } h &&
        double.IsFinite(x) && double.IsFinite(y) &&
        double.IsFinite(w) && double.IsFinite(h) &&
        w is >= 640 and <= 7680 && h is >= 480 and <= 4320 &&
        x is >= -7680 and <= 7680 && y is >= -4320 and <= 4320;
}

/// <summary>
/// Navigation/window persistence (P2, service level): atomic
/// write with backup, corrupt/future files preserved and never
/// overwritten with defaults, validated page enum and bounds.
/// Saving the page preserves stored bounds and vice versa.
/// Restore hooks in the shell are flagged in the P1-P5 report;
/// this store never moves a window itself.
/// </summary>
public static class WindowStateStore
{
    private static readonly object Gate = new();
    private static bool _blocked;

    private static string StorePath => Path.Combine(
        Environment.GetFolderPath(
            Environment.SpecialFolder.LocalApplicationData),
        "NRGB-WinUI", "window-state.json");

    public static WindowState Load()
    {
        lock (Gate)
        {
            try
            {
                if (!File.Exists(StorePath)) return new WindowState();
                if (new FileInfo(StorePath).Length >
                    PersistenceSchema.MaxDocumentBytes)
                {
                    AtomicFileStore.Quarantine(StorePath);
                    _blocked = true;
                    return new WindowState();
                }
                var decision = PersistenceSchema.Inspect(
                    File.ReadAllText(StorePath), currentSchema: 1);
                if (decision ==
                    PersistenceSchema.SchemaDecision.FuturePreserve)
                {
                    _blocked = true;
                    return new WindowState();
                }
                var loaded = AtomicFileStore.ReadJsonWithRecovery(
                    StorePath, NrgbJsonContext.Default.WindowState);
                return loaded ?? new WindowState();
            }
            catch
            {
                return new WindowState();
            }
        }
    }

    private static void Save(WindowState state)
    {
        lock (Gate)
        {
            if (_blocked) return;
            try
            {
                state.SchemaVersion = 1;
                AtomicFileStore.WriteJsonAtomic(
                    StorePath, state,
                    NrgbJsonContext.Default.WindowState);
            }
            catch
            {
                // Window-state saving must never break navigation.
            }
        }
    }

    /// <summary>Remember the current page, preserving bounds.
    /// No write when the page did not change.</summary>
    public static void SavePage(NavId page)
    {
        var state = Load();
        if (state.PageId == page) return;
        state.Page = page.ToString();
        Save(state);
    }

    /// <summary>Remember window bounds, preserving the page.
    /// Invalid bounds are refused, not clamped into the file.</summary>
    public static void SaveBounds(
        double x, double y, double width, double height,
        bool maximised)
    {
        var state = Load();
        state.X = x;
        state.Y = y;
        state.Width = width;
        state.Height = height;
        state.Maximised = maximised;
        if (!maximised && !state.HasUsableBounds) return;
        Save(state);
    }
}
