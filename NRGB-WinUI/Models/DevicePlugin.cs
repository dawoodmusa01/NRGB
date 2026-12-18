namespace NrgbWinUI.Models;

// Device plugin model (Stage 1, clean-room, our own design).
//
// A plugin describes one physical lighting device in the terms the
// rest of the app needs, and nothing more:
//   identity     - who the device is (name, category, USB VID/PID
//                  when the engine actually reported them)
//   canvas size  - the rectangle the device occupies on the shared
//                  lighting canvas, in LED cells
//   LED positions- where each LED sits inside that rectangle
//   settings     - the user-facing knobs the device honestly offers
//   lifecycle    - Initialize / Render / Shutdown
//
// Detection is not controllability. A plugin whose status is not
// VERIFIED (or EXPERIMENTAL with its confirmations) must refuse to
// render, and Render itself never talks to hardware directly: it
// validates a frame and hands it back. The only hardware write path
// in this app remains the existing gated Apply path, so putting a
// device in this model changes no verified behaviour.

/// <summary>Who a plugin device is. Vid/Pid are null when the engine
/// did not report them; they are never guessed from a name.</summary>
public sealed record PluginIdentity(
    string PluginId,
    string DisplayName,
    string Manufacturer,
    DeviceCategory Category,
    string? Vid,
    string? Pid,
    CapabilityStatus Status)
{
    /// <summary>Honest status word for display, e.g. VERIFIED,
    /// DETECTED ONLY, PENDING CAPTURE, BLOCKED.</summary>
    public string StatusLabel => Status switch
    {
        CapabilityStatus.Verified => "VERIFIED",
        CapabilityStatus.Experimental => "EXPERIMENTAL",
        CapabilityStatus.PendingCapture => "PENDING CAPTURE",
        CapabilityStatus.Blocked => "BLOCKED",
        CapabilityStatus.Compatible => "COMPATIBLE",
        CapabilityStatus.Unsupported => "UNSUPPORTED",
        CapabilityStatus.DetectedOnly => "DETECTED ONLY",
        _ => "NOT VERIFIED"
    };

    /// <summary>Only a VERIFIED identity may render in this stage.
    /// EXPERIMENTAL keeps its existing per-device confirmation path
    /// and is not promoted by the plugin model.</summary>
    public bool MayRender => Status == CapabilityStatus.Verified;
}

/// <summary>Size of a device rectangle on the canvas, in LED cells.
/// Zero width/height means the LED layout is unknown (detected-only
/// device): no positions are invented for it.</summary>
public readonly record struct PluginCanvasSize(int Width, int Height)
{
    public bool IsKnown => Width > 0 && Height > 0;
}

/// <summary>One LED inside a device rectangle. Component names the
/// physical part the LED belongs to (for example a header key), so a
/// frame can be mapped back to zones without guessing.</summary>
public sealed record LedPosition(
    int Index,
    int X,
    int Y,
    string Component);

public enum PluginSettingKind
{
    Colour,
    Choice,
    Range,
    Toggle
}

/// <summary>One user-facing setting a device honestly offers.
/// A detected-only device offers none.</summary>
public sealed record PluginSettingDefinition(
    string Id,
    string Label,
    PluginSettingKind Kind,
    double? Minimum = null,
    double? Maximum = null,
    string? DefaultValue = null,
    IReadOnlyList<string>? Choices = null);

/// <summary>Values for a plugin's settings, validated against the
/// definitions before use. Unknown ids and out-of-range values are
/// refused whole, never clamped or repaired silently.</summary>
public sealed class PluginSettings
{
    private readonly Dictionary<string, string> _values =
        new(StringComparer.Ordinal);

    public PluginSettings(
        IReadOnlyList<PluginSettingDefinition> definitions)
    {
        Definitions = definitions;
        foreach (var definition in definitions)
            if (definition.DefaultValue is not null)
                _values[definition.Id] = definition.DefaultValue;
    }

    public IReadOnlyList<PluginSettingDefinition> Definitions { get; }

    public string? Get(string id) =>
        _values.TryGetValue(id, out var value) ? value : null;

    public bool TrySet(string id, string value, out string? error)
    {
        error = null;
        var definition = Definitions.FirstOrDefault(d => d.Id == id);
        if (definition is null)
        {
            error = $"Unknown setting '{id}' for this device.";
            return false;
        }
        if (definition.Kind == PluginSettingKind.Range)
        {
            if (!double.TryParse(value,
                    System.Globalization.NumberStyles.Float,
                    System.Globalization.CultureInfo.InvariantCulture,
                    out var number) ||
                (definition.Minimum is { } min && number < min) ||
                (definition.Maximum is { } max && number > max))
            {
                error = $"'{definition.Label}' must be between " +
                        $"{definition.Minimum} and {definition.Maximum}.";
                return false;
            }
        }
        if (definition.Kind == PluginSettingKind.Choice &&
            definition.Choices is { Count: > 0 } choices &&
            !choices.Contains(value, StringComparer.Ordinal))
        {
            error = $"'{value}' is not an offered choice for " +
                    $"'{definition.Label}'.";
            return false;
        }
        if (definition.Kind == PluginSettingKind.Colour &&
            !EffectRegistry.IsValidColour(value))
        {
            error = $"'{definition.Label}' needs a #RRGGBB colour.";
            return false;
        }
        _values[id] = value;
        return true;
    }
}

/// <summary>One frame for one device: one #RRGGBB colour per LED, in
/// LED index order, plus overall brightness 0-100.</summary>
public sealed record PluginFrame(
    IReadOnlyList<string> LedColours,
    int Brightness);

/// <summary>Outcome of a lifecycle call. Ok is true only when the
/// step actually succeeded; a refusal carries its reason.</summary>
public sealed record PluginResult(bool Ok, string? Message)
{
    public static PluginResult Success(string? message = null) =>
        new(true, message);

    public static PluginResult Refused(string message) =>
        new(false, message);
}

/// <summary>What Initialize is given: the engine detect report the
/// plugin was built from, so it can re-check its own identity
/// against live evidence instead of trusting its constructor.</summary>
public sealed record PluginContext(DetectResult Detect);

/// <summary>The device plugin contract.</summary>
public interface IDevicePlugin
{
    PluginIdentity Identity { get; }
    PluginCanvasSize CanvasSize { get; }
    IReadOnlyList<LedPosition> LedPositions { get; }
    PluginSettings Settings { get; }
    bool IsInitialised { get; }

    PluginResult Initialize(PluginContext context);

    /// <summary>Validate one frame for this device and return it
    /// ready for the gated Apply path. Never writes hardware and
    /// never reports success for a frame it refused.</summary>
    PluginResult Render(PluginFrame frame);

    void Shutdown();
}

/// <summary>Shared frame validation for plugins: exact LED count,
/// valid colours, brightness in range, initialised first.</summary>
public static class PluginFrameValidator
{
    public static PluginResult Validate(
        IDevicePlugin plugin, PluginFrame frame)
    {
        if (!plugin.Identity.MayRender)
            return PluginResult.Refused(
                $"{plugin.Identity.DisplayName} is " +
                $"{plugin.Identity.StatusLabel}; no commands are sent.");
        if (!plugin.IsInitialised)
            return PluginResult.Refused(
                $"{plugin.Identity.DisplayName} is not initialised; " +
                "nothing was sent.");
        if (frame.Brightness is < 0 or > 100)
            return PluginResult.Refused(
                "Brightness must be between 0 and 100; nothing was sent.");
        if (frame.LedColours.Count != plugin.LedPositions.Count)
            return PluginResult.Refused(
                $"Frame has {frame.LedColours.Count} colours for " +
                $"{plugin.LedPositions.Count} LEDs; nothing was sent.");
        if (frame.LedColours.Any(c => !EffectRegistry.IsValidColour(c)))
            return PluginResult.Refused(
                "Frame contains an invalid colour; nothing was sent.");
        return PluginResult.Success();
    }
}
