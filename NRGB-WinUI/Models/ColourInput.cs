using System.Globalization;

namespace NrgbWinUI.Models;

/// <summary>
/// Strict text input for the Studio colour editor (P3):
/// HEX / RGB / HSV / HSL / OKLCH.
///
/// Contract, identical for every format:
/// - Invalid text, out-of-range values, alpha, and unexpected
///   precision are refused with a reason. The caller keeps the
///   previous colour exactly; a refused edit never overwrites
///   it, never clamps into range and never silently rounds a
///   value the user typed as an integer.
/// - Alpha is not supported anywhere in this app (the engine
///   payload is #RRGGBB): #RGBA, #RRGGBBAA, rgba(), hsla() and
///   oklch(... / alpha) are refused, not stripped.
/// - Decimal input is accepted only where the format is
///   inherently fractional (hue, percentages, OKLCH L/C/H).
///   Conversion to #RRGGBB rounds half-up (JS Math.round
///   semantics, matching ColourEngine); formatting shows
///   HSV/HSL to 1 decimal and OKLCH L/C to 3 decimals, H to 1.
/// - OKLCH colours outside the sRGB gamut are reported via
///   <c>gamutClipped</c>: the returned hex is the nearest
///   displayable colour and the UI must say so, because the
///   exact OKLCH value cannot be shown or sent.
/// Ranges: RGB 0-255 integers; hue 0-360; S/V/L 0-100%;
/// OKLCH L 0-1 (or 0-100%), C 0-0.4, H 0-360.
/// </summary>
public static class ColourInput
{
    private static bool Number(string text, out double value) =>
        double.TryParse(text.Trim(), NumberStyles.Float,
            CultureInfo.InvariantCulture, out value) &&
        double.IsFinite(value);

    private static string[] Parts(string text, params char[] separators) =>
        text.Split(separators,
            StringSplitOptions.RemoveEmptyEntries |
            StringSplitOptions.TrimEntries);

    /// <summary>#RRGGBB only. Alpha/short forms refused.</summary>
    public static bool TryParseHex(
        string? text, out string hex, out string? error)
    {
        hex = "";
        error = null;
        var value = (text ?? "").Trim();
        if (value.Length is 5 or 9 && value.StartsWith('#') &&
            value[1..].All(Uri.IsHexDigit))
        {
            error = "Alpha is not supported; use #RRGGBB. " +
                    "Your colour was not changed.";
            return false;
        }
        if (!EffectRegistry.IsValidColour(value))
        {
            error = "Enter a colour as #RRGGBB. " +
                    "Your colour was not changed.";
            return false;
        }
        hex = value.ToUpperInvariant();
        return true;
    }

    /// <summary>"255, 122, 0" or "rgb(255, 122, 0)". Integers only.</summary>
    public static bool TryParseRgb(
        string? text, out string hex, out string? error)
    {
        hex = "";
        error = null;
        var value = (text ?? "").Trim();
        if (value.StartsWith("rgba", StringComparison.OrdinalIgnoreCase))
        {
            error = "Alpha is not supported; use rgb(r, g, b). " +
                    "Your colour was not changed.";
            return false;
        }
        if (value.StartsWith("rgb(", StringComparison.OrdinalIgnoreCase) &&
            value.EndsWith(')'))
            value = value[4..^1];
        var parts = Parts(value, ',', ' ');
        if (parts.Length != 3)
        {
            error = "Enter RGB as three numbers, for example " +
                    "255, 122, 0. Your colour was not changed.";
            return false;
        }
        var channels = new int[3];
        for (var i = 0; i < 3; i++)
        {
            if (parts[i].Contains('.') ||
                !int.TryParse(parts[i], NumberStyles.Integer,
                    CultureInfo.InvariantCulture, out channels[i]))
            {
                error = "RGB values are whole numbers 0-255; " +
                        "decimals are not rounded for you. " +
                        "Your colour was not changed.";
                return false;
            }
            if (channels[i] is < 0 or > 255)
            {
                error = "RGB values must be 0-255. " +
                        "Your colour was not changed.";
                return false;
            }
        }
        hex = ColourEngine.RgbToHex(new RgbColour(
            channels[0], channels[1], channels[2])).ToUpperInvariant();
        return true;
    }

    private static bool TryParseHuePercent(
        string? text, string format, out double hue,
        out double first, out double second, out string? error)
    {
        hue = first = second = 0;
        error = null;
        var value = (text ?? "").Trim();
        if (value.StartsWith(format + "a",
                StringComparison.OrdinalIgnoreCase))
        {
            error = "Alpha is not supported. " +
                    "Your colour was not changed.";
            return false;
        }
        if (value.StartsWith(format + "(",
                StringComparison.OrdinalIgnoreCase) &&
            value.EndsWith(')'))
            value = value[(format.Length + 1)..^1];
        var parts = Parts(value, ',', ' ');
        if (parts.Length != 3 ||
            !Number(parts[0].TrimEnd('°'), out hue) ||
            !Number(parts[1].TrimEnd('%'), out first) ||
            !Number(parts[2].TrimEnd('%'), out second))
        {
            error = $"Enter {format.ToUpperInvariant()} as hue, " +
                    "percent, percent. Your colour was not changed.";
            return false;
        }
        if (hue is < 0 or > 360)
        {
            error = "Hue must be 0-360. Your colour was not changed.";
            return false;
        }
        if (first is < 0 or > 100 || second is < 0 or > 100)
        {
            error = "Percentages must be 0-100. " +
                    "Your colour was not changed.";
            return false;
        }
        return true;
    }

    public static bool TryParseHsv(
        string? text, out string hex, out string? error)
    {
        hex = "";
        if (!TryParseHuePercent(text, "hsv",
                out var h, out var s, out var v, out error))
            return false;
        hex = ColourEngine.RgbToHex(ColourEngine.HsvToRgb(
            new ColourEngine.Hsv(h % 360, s / 100, v / 100)))
            .ToUpperInvariant();
        return true;
    }

    public static bool TryParseHsl(
        string? text, out string hex, out string? error)
    {
        hex = "";
        if (!TryParseHuePercent(text, "hsl",
                out var h, out var s, out var l, out error))
            return false;
        hex = ColourEngine.RgbToHex(ColourEngine.HslToRgb(
            new ColourEngine.Hsl(h % 360, s / 100, l / 100)))
            .ToUpperInvariant();
        return true;
    }

    /// <summary>"0.65 0.15 240" or "oklch(65% 0.15 240)".</summary>
    public static bool TryParseOklch(
        string? text, out string hex, out bool gamutClipped,
        out string? error)
    {
        hex = "";
        gamutClipped = false;
        error = null;
        var value = (text ?? "").Trim();
        if (value.Contains('/'))
        {
            error = "Alpha is not supported. " +
                    "Your colour was not changed.";
            return false;
        }
        if (value.StartsWith("oklch(",
                StringComparison.OrdinalIgnoreCase) &&
            value.EndsWith(')'))
            value = value[6..^1];
        var parts = Parts(value, ',', ' ');
        if (parts.Length != 3)
        {
            error = "Enter OKLCH as lightness, chroma, hue. " +
                    "Your colour was not changed.";
            return false;
        }
        var lightnessText = parts[0];
        var percent = lightnessText.EndsWith('%');
        if (!Number(lightnessText.TrimEnd('%'), out var lightness) ||
            !Number(parts[1], out var chroma) ||
            !Number(parts[2].TrimEnd('°'), out var hue))
        {
            error = "OKLCH values must be numbers. " +
                    "Your colour was not changed.";
            return false;
        }
        if (percent) lightness /= 100;
        if (lightness is < 0 or > 1)
        {
            error = "OKLCH lightness must be 0-1 (or 0-100%). " +
                    "Your colour was not changed.";
            return false;
        }
        if (chroma is < 0 or > 0.4)
        {
            error = "OKLCH chroma must be 0-0.4. " +
                    "Your colour was not changed.";
            return false;
        }
        if (hue is < 0 or > 360)
        {
            error = "OKLCH hue must be 0-360. " +
                    "Your colour was not changed.";
            return false;
        }
        var rgb = ColourEngine.OklchToRgb(
            new ColourEngine.Oklch(lightness, chroma, hue % 360));
        hex = ColourEngine.RgbToHex(rgb).ToUpperInvariant();
        // Round-trip check: if the displayable hex converts back
        // materially differently, the exact colour is outside
        // the sRGB gamut and was clipped to the nearest hex.
        var back = ColourEngine.RgbToOklch(rgb);
        gamutClipped =
            Math.Abs(back.L - lightness) > 0.01 ||
            Math.Abs(back.C - chroma) > 0.01;
        return true;
    }

    // ---------- formatting (display precision, documented) ----------

    public static string FormatHex(string hex) =>
        EffectRegistry.IsValidColour(hex)
            ? hex.ToUpperInvariant() : hex;

    public static string FormatRgb(string hex)
    {
        if (!ColourEngine.TryHexToRgb(hex, out var rgb)) return "";
        return string.Create(CultureInfo.InvariantCulture,
            $"{(int)rgb.R}, {(int)rgb.G}, {(int)rgb.B}");
    }

    public static string FormatHsv(string hex)
    {
        if (!ColourEngine.TryHexToRgb(hex, out var rgb)) return "";
        var hsv = ColourEngine.RgbToHsv(rgb);
        return string.Create(CultureInfo.InvariantCulture,
            $"{hsv.H:0.0}, {hsv.S * 100:0.0}%, {hsv.V * 100:0.0}%");
    }

    public static string FormatHsl(string hex)
    {
        if (!ColourEngine.TryHexToRgb(hex, out var rgb)) return "";
        var hsl = ColourEngine.RgbToHsl(rgb);
        return string.Create(CultureInfo.InvariantCulture,
            $"{hsl.H:0.0}, {hsl.S * 100:0.0}%, {hsl.L * 100:0.0}%");
    }

    public static string FormatOklch(string hex)
    {
        if (!ColourEngine.TryHexToRgb(hex, out var rgb)) return "";
        var oklch = ColourEngine.RgbToOklch(rgb);
        return string.Create(CultureInfo.InvariantCulture,
            $"{oklch.L:0.000} {oklch.C:0.000} {oklch.H:0.0}");
    }
}
