namespace NrgbWinUI.Models;

// Local effects model (Stage 1 expanded, clean-room, our own
// design). An effect is a pure function over the shared canvas:
// normalised position + phase + validated parameters -> colour.
// The engine below only computes colours; frame timing/scheduling
// and hardware output stay with the existing gated Apply path, so
// no effect here can send anything by itself. Effect definitions
// carry a parameter schema so settings UI and profiles share one
// honest description of what can be adjusted.

public sealed record EffectParameterDefinition(
    string Id,
    string Label,
    PluginSettingKind Kind,
    double? Minimum = null,
    double? Maximum = null,
    string? DefaultValue = null,
    IReadOnlyList<string>? Choices = null);

public sealed record LocalEffectDefinition(
    string Id,
    string Label,
    bool UsesPickedColour,
    bool UsesSpeed,
    IReadOnlyList<EffectParameterDefinition> Parameters);

public static class LocalEffectRegistry
{
    private static EffectParameterDefinition ColourParam() => new(
        "colour", "Colour", PluginSettingKind.Colour,
        DefaultValue: "#ffffff");

    private static EffectParameterDefinition SpeedParam() => new(
        "speed", "Speed", PluginSettingKind.Range,
        Minimum: 0, Maximum: 100, DefaultValue: "50");

    private static EffectParameterDefinition BrightnessParam() => new(
        "brightness", "Brightness", PluginSettingKind.Range,
        Minimum: 0, Maximum: 100, DefaultValue: "100");

    public static IReadOnlyList<LocalEffectDefinition> All { get; } =
        new[]
        {
            new LocalEffectDefinition(
                "static", "Static", true, false,
                new[] { ColourParam(), BrightnessParam() }),
            new LocalEffectDefinition(
                "breathing", "Breathing", true, true,
                new[] { ColourParam(), SpeedParam(), BrightnessParam() }),
            new LocalEffectDefinition(
                "rainbow-wave", "Rainbow Wave", false, true,
                new[] { SpeedParam(), BrightnessParam() }),
            new LocalEffectDefinition(
                "spectrum-cycle", "Spectrum Cycle", false, true,
                new[] { SpeedParam(), BrightnessParam() }),
            new LocalEffectDefinition(
                "comet", "Comet", true, true,
                new[] { ColourParam(), SpeedParam(), BrightnessParam() })
        };

    public static LocalEffectDefinition? Find(string? id) =>
        All.FirstOrDefault(e =>
            string.Equals(e.Id, id, StringComparison.OrdinalIgnoreCase));
}

/// <summary>Validated parameter values for one effect instance.
/// Unknown ids, invalid colours and out-of-range numbers are
/// refused whole, never clamped silently.</summary>
public sealed class EffectParameters
{
    private readonly Dictionary<string, string> _values =
        new(StringComparer.Ordinal);

    public EffectParameters(LocalEffectDefinition definition)
    {
        Definition = definition;
        foreach (var parameter in definition.Parameters)
            if (parameter.DefaultValue is not null)
                _values[parameter.Id] = parameter.DefaultValue;
    }

    public LocalEffectDefinition Definition { get; }

    public string? Get(string id) =>
        _values.TryGetValue(id, out var value) ? value : null;

    public double GetNumber(string id, double fallback) =>
        _values.TryGetValue(id, out var value) &&
        double.TryParse(value,
            System.Globalization.NumberStyles.Float,
            System.Globalization.CultureInfo.InvariantCulture,
            out var number)
            ? number
            : fallback;

    public bool TrySet(string id, string value, out string? error)
    {
        error = null;
        var parameter = Definition.Parameters
            .FirstOrDefault(p => p.Id == id);
        if (parameter is null)
        {
            error = $"'{Definition.Label}' has no '{id}' parameter.";
            return false;
        }
        if (parameter.Kind == PluginSettingKind.Colour &&
            !EffectRegistry.IsValidColour(value))
        {
            error = $"'{parameter.Label}' needs a #RRGGBB colour.";
            return false;
        }
        if (parameter.Kind == PluginSettingKind.Range &&
            (!double.TryParse(value,
                 System.Globalization.NumberStyles.Float,
                 System.Globalization.CultureInfo.InvariantCulture,
                 out var number) ||
             (parameter.Minimum is { } min && number < min) ||
             (parameter.Maximum is { } max && number > max)))
        {
            error = $"'{parameter.Label}' must be between " +
                    $"{parameter.Minimum} and {parameter.Maximum}.";
            return false;
        }
        _values[id] = value;
        return true;
    }
}

/// <summary>Pure colour computation for the local effects. Given a
/// canvas position and phase it returns a colour; it owns no
/// timer, no thread and no hardware access.</summary>
public static class LocalEffectEngine
{
    public static CanvasEffect CanvasFunction(
        EffectParameters parameters)
    {
        var id = parameters.Definition.Id;
        var colour = parameters.Get("colour") ?? "#ffffff";
        return (x, y, phase) => ColourAt(
            id, colour, x, y, phase);
    }

    public static string ColourAt(
        string effectId, string pickedColour,
        double x, double y, double phase)
    {
        var p = phase - Math.Floor(phase);
        return effectId.ToLowerInvariant() switch
        {
            "static" => pickedColour,
            "breathing" => Scale(pickedColour,
                0.15 + 0.85 * (0.5 - 0.5 * Math.Cos(p * 2 * Math.PI))),
            "rainbow-wave" => HsvToHex(Frac(x * 0.85 + p), 1, 1),
            "spectrum-cycle" => HsvToHex(p, 1, 1),
            "comet" => Scale(pickedColour,
                Math.Pow(Math.Max(0, 1 - Math.Abs(
                    Frac(x - p + 0.5) - 0.5) * 2), 3)),
            _ => "#000000"
        };
    }

    private static double Frac(double value) =>
        value - Math.Floor(value);

    private static (double R, double G, double B) Parse(string hex) =>
        EffectRegistry.IsValidColour(hex)
            ? (Convert.ToInt32(hex[1..3], 16),
               Convert.ToInt32(hex[3..5], 16),
               Convert.ToInt32(hex[5..7], 16))
            : (0, 0, 0);

    private static string Scale(string hex, double factor)
    {
        var c = Parse(hex);
        var f = Math.Clamp(factor, 0, 1);
        return ToHex(c.R * f, c.G * f, c.B * f);
    }

    private static string HsvToHex(double h, double s, double v)
    {
        var i = (int)Math.Floor(h * 6);
        var f = h * 6 - i;
        var p = v * (1 - s);
        var q = v * (1 - f * s);
        var t = v * (1 - (1 - f) * s);
        var (r, g, b) = (i % 6) switch
        {
            0 => (v, t, p),
            1 => (q, v, p),
            2 => (p, v, t),
            3 => (p, q, v),
            4 => (t, p, v),
            _ => (v, p, q)
        };
        return ToHex(r * 255, g * 255, b * 255);
    }

    private static string ToHex(double r, double g, double b) =>
        $"#{Clamp(r):x2}{Clamp(g):x2}{Clamp(b):x2}";

    private static int Clamp(double value) =>
        (int)Math.Round(Math.Clamp(value, 0, 255));
}
