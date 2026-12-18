namespace NrgbWinUI.Models;

// Shared lighting canvas (Stage 1, clean-room, our own design).
//
// Devices are placed as rectangles on one canvas. An effect is a
// function over the whole canvas (normalised x/y plus a phase), and
// each device's frame is sampled from the canvas cells its LEDs
// occupy. The component mapping records, for every LED, which
// physical component it belongs to and which canvas cell it reads,
// in our own plain format. This is a backend model only: it does
// not change the preview design, and sampling a frame sends
// nothing to hardware.

/// <summary>Where one device rectangle sits on the canvas.
/// QuarterTurns rotates the rectangle in 90-degree steps.</summary>
public sealed record CanvasPlacement(
    string PluginId,
    int OffsetX,
    int OffsetY,
    int QuarterTurns = 0);

/// <summary>One LED mapped to one canvas cell (our own format).</summary>
public sealed record CanvasLedMapping(
    string PluginId,
    int LedIndex,
    string Component,
    int CanvasX,
    int CanvasY);

/// <summary>An effect over the whole canvas: normalised position
/// (0..1 across the canvas) and phase (0..1) to a #RRGGBB colour.</summary>
public delegate string CanvasEffect(double x, double y, double phase);

public sealed class LightingCanvas
{
    private readonly List<CanvasPlacement> _placements = new();
    private readonly Dictionary<string, IDevicePlugin> _plugins =
        new(StringComparer.Ordinal);

    public LightingCanvas(int width, int height)
    {
        if (width < 0 || height < 0)
            throw new ArgumentOutOfRangeException(
                nameof(width), "Canvas size cannot be negative.");
        Width = width;
        Height = height;
    }

    public int Width { get; }
    public int Height { get; }
    public IReadOnlyList<CanvasPlacement> Placements => _placements;

    /// <summary>Place a device. Devices with an unknown LED layout
    /// (zero size) are refused: they stay detected-only and are
    /// never given invented positions. Placements must fit inside
    /// the canvas and must not overlap another device's cells.</summary>
    public PluginResult Place(IDevicePlugin plugin, CanvasPlacement placement)
    {
        if (placement.PluginId != plugin.Identity.PluginId)
            return PluginResult.Refused(
                "Placement does not name this device.");
        if (!plugin.CanvasSize.IsKnown || plugin.LedPositions.Count == 0)
            return PluginResult.Refused(
                $"{plugin.Identity.DisplayName} has no known LED " +
                "layout, so it is not placed on the canvas.");
        if (_plugins.ContainsKey(plugin.Identity.PluginId))
            return PluginResult.Refused(
                $"{plugin.Identity.DisplayName} is already placed.");

        var cells = CellsFor(plugin, placement);
        if (cells.Any(c => c.CanvasX < 0 || c.CanvasY < 0 ||
                           c.CanvasX >= Width || c.CanvasY >= Height))
            return PluginResult.Refused(
                $"{plugin.Identity.DisplayName} does not fit on " +
                "the canvas at that position.");
        var occupied = Mappings()
            .Select(m => (m.CanvasX, m.CanvasY)).ToHashSet();
        if (cells.Any(c => occupied.Contains((c.CanvasX, c.CanvasY))))
            return PluginResult.Refused(
                $"{plugin.Identity.DisplayName} would overlap " +
                "another device on the canvas.");

        _plugins[plugin.Identity.PluginId] = plugin;
        _placements.Add(placement);
        return PluginResult.Success();
    }

    /// <summary>Every placed LED mapped to its canvas cell.</summary>
    public IReadOnlyList<CanvasLedMapping> Mappings() =>
        _placements
            .SelectMany(p => CellsFor(_plugins[p.PluginId], p))
            .ToList();

    /// <summary>Sample a whole-canvas effect into one frame per
    /// placed device. Pure computation: nothing is sent anywhere,
    /// and a device that may not render is reported, not sampled
    /// into a fake success.</summary>
    public IReadOnlyDictionary<string, PluginFrame> Sample(
        CanvasEffect effect, double phase, int brightness)
    {
        var frames = new Dictionary<string, PluginFrame>(
            StringComparer.Ordinal);
        foreach (var placement in _placements)
        {
            var plugin = _plugins[placement.PluginId];
            if (!plugin.Identity.MayRender) continue;
            var cells = CellsFor(plugin, placement)
                .OrderBy(c => c.LedIndex).ToList();
            var colours = cells.Select(cell => effect(
                Width <= 1 ? 0 : (double)cell.CanvasX / (Width - 1),
                Height <= 1 ? 0 : (double)cell.CanvasY / (Height - 1),
                phase)).ToList();
            frames[plugin.Identity.PluginId] =
                new PluginFrame(colours, brightness);
        }
        return frames;
    }

    private static List<CanvasLedMapping> CellsFor(
        IDevicePlugin plugin, CanvasPlacement placement)
    {
        var turns = ((placement.QuarterTurns % 4) + 4) % 4;
        var w = plugin.CanvasSize.Width;
        var h = plugin.CanvasSize.Height;
        return plugin.LedPositions.Select(led =>
        {
            var (x, y) = turns switch
            {
                1 => (h - 1 - led.Y, led.X),
                2 => (w - 1 - led.X, h - 1 - led.Y),
                3 => (led.Y, w - 1 - led.X),
                _ => (led.X, led.Y)
            };
            return new CanvasLedMapping(
                plugin.Identity.PluginId, led.Index, led.Component,
                placement.OffsetX + x, placement.OffsetY + y);
        }).ToList();
    }
}
