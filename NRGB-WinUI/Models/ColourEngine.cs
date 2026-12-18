namespace NrgbWinUI.Models;

/// <summary>One sRGB colour, channels 0..255 (may be fractional mid-math).</summary>
public readonly record struct RgbColour(double R, double G, double B);

/// <summary>
/// The single colour pipeline for the whole app. Exact colour
/// mode (AppState.ExactColourMode, default ON) is an identity:
/// the colour the user picked is the colour previewed and sent,
/// whatever saturation/lightness/gamma/gain values happen to be
/// saved. Only when the user moves an Advanced slider does the
/// opt-in transform apply: saturation scales OKLCH chroma by
/// sat/50, lightness offsets OKLCH L by ((lightness-50)/50)*0.35
/// clamped to 0.03..0.97, then per-channel calibration
/// pow(clamp01(gain*v), gamma/100). There is NO hue rotation
/// (hue feature removed in v1.7): a legacy hueShift value is
/// ignored here and always sent as 0. Studio EffectiveColour,
/// the LED strip and the sidebar preview all call this; there
/// is no second HSV/HSL pipeline and gamma is never inverted.
/// Brightness is a separate output scale, not part of the
/// transform. Neutral settings are an exact identity, so a pure
/// #ffff00 stays #ffff00.
///
/// The generated effects (Aurora / Plasma / Fire / Ocean) port
/// effectColourAt from the same Electron file exactly: deterministic
/// functions of (timeSeconds, ledIndex, ledCount, speed, brightness),
/// clean-room original math. Preview samples these functions; the
/// effects stay preview-only until the engine reports the exact
/// name, and are never sent under a guessed or substituted name.
/// </summary>
public static class ColourEngine
{
    // JS Math.round semantics (half up), not bankers rounding.
    private static double JsRound(double v) => Math.Floor(v + 0.5);

    public static double Clamp01(double v) =>
        double.IsFinite(v) ? Math.Min(1, Math.Max(0, v)) : 0;

    public static double Clamp(double v, double lo, double hi) =>
        double.IsFinite(v) ? Math.Min(hi, Math.Max(lo, v)) : lo;

    public static double WrapHue(double h)
    {
        if (!double.IsFinite(h)) return 0;
        var w = h % 360;
        return w < 0 ? w + 360 : w;
    }

    /// <summary>Strict #RRGGBB parse. False (and no colour) for
    /// anything else; callers that must not invent a colour use
    /// this instead of the legacy HexToRgb black fallback.</summary>
    public static bool TryHexToRgb(string? hex, out RgbColour rgb)
    {
        rgb = new RgbColour(0, 0, 0);
        if (!EffectRegistry.IsValidColour(hex)) return false;
        var n = Convert.ToInt32(hex![1..], 16);
        rgb = new RgbColour((n >> 16) & 255, (n >> 8) & 255, n & 255);
        return true;
    }

    /// <summary>Legacy parse for already-validated colours.
    /// Invalid input returns black; new code must validate with
    /// TryHexToRgb / EffectRegistry.IsValidColour first so an
    /// invalid colour is refused, never silently shown as black.</summary>
    public static RgbColour HexToRgb(string hex) =>
        TryHexToRgb(hex, out var rgb) ? rgb : new RgbColour(0, 0, 0);

    public static string RgbToHex(RgbColour c)
    {
        static string Byte(double v) =>
            ((int)JsRound(Clamp(v, 0, 255))).ToString("x2",
                System.Globalization.CultureInfo.InvariantCulture);
        return $"#{Byte(c.R)}{Byte(c.G)}{Byte(c.B)}";
    }

    private static double SrgbToLinear(double v)
    {
        v = Clamp01(v);
        return v <= 0.04045 ? v / 12.92 : Math.Pow((v + 0.055) / 1.055, 2.4);
    }

    private static double LinearToSrgb(double v)
    {
        v = Math.Max(0, double.IsFinite(v) ? v : 0);
        return v <= 0.0031308
            ? 12.92 * v
            : 1.055 * Math.Pow(v, 1 / 2.4) - 0.055;
    }

    public readonly record struct Oklch(double L, double C, double H);

    public static Oklch RgbToOklch(RgbColour rgb)
    {
        var r = SrgbToLinear(Clamp(rgb.R, 0, 255) / 255);
        var g = SrgbToLinear(Clamp(rgb.G, 0, 255) / 255);
        var b = SrgbToLinear(Clamp(rgb.B, 0, 255) / 255);
        var l = Math.Cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b);
        var m = Math.Cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b);
        var s = Math.Cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);
        var lightness = 0.2104542553 * l + 0.793617785 * m - 0.0040720468 * s;
        var a = 1.9779984951 * l - 2.428592205 * m + 0.4505937099 * s;
        var bb = 0.0259040371 * l + 0.7827717662 * m - 0.808675766 * s;
        return new Oklch(
            lightness,
            Math.Sqrt(a * a + bb * bb),
            WrapHue(Math.Atan2(bb, a) * 180 / Math.PI));
    }

    public static RgbColour OklchToRgb(Oklch oklch)
    {
        // Editor range contract: L 0..1, C 0..0.4. Out-of-range
        // input is bounded here for display math only; profile /
        // payload validation refuses it before anything is sent.
        var lightness = Clamp(oklch.L, 0, 1);
        var chroma = Clamp(oklch.C, 0, 0.4);
        var rad = WrapHue(oklch.H) * Math.PI / 180;
        var a = chroma * Math.Cos(rad);
        var b = chroma * Math.Sin(rad);
        var ll = lightness + 0.3963377774 * a + 0.2158037573 * b;
        var mm = lightness - 0.1055613458 * a - 0.0638541728 * b;
        var ss = lightness - 0.0894841775 * a - 1.291485548 * b;
        ll = ll * ll * ll;
        mm = mm * mm * mm;
        ss = ss * ss * ss;
        var r = 4.0767416621 * ll - 3.3077115913 * mm + 0.2309699292 * ss;
        var g = -1.2684380046 * ll + 2.6097574011 * mm - 0.3413193965 * ss;
        var bl = -0.0041960863 * ll - 0.7034186147 * mm + 1.707614701 * ss;
        static double Byte(double v) => JsRound(Clamp01(LinearToSrgb(v)) * 255);
        return new RgbColour(Byte(r), Byte(g), Byte(bl));
    }

    /// <summary>True when Apply is an identity for this state:
    /// exact colour mode, or neutral transform values. Hue is
    /// not part of the pipeline any more.</summary>
    public static bool IsNeutral(AppState s) =>
        s.ExactColourMode ||
        (s.ColourSaturation == 50 && s.ColourLightness == 50 &&
         s.Gamma == 100 && s.RedGain == 100 && s.GreenGain == 100 &&
         s.BlueGain == 100);

    /// <summary>The colour pipeline: see class summary. Exact
    /// colour mode returns the picked colour unchanged.</summary>
    public static RgbColour Apply(RgbColour rgb, AppState s) =>
        s.ExactColourMode
            ? rgb
            : Apply(rgb, 0, s.ColourSaturation, s.ColourLightness,
                s.Gamma, s.RedGain, s.GreenGain, s.BlueGain);

    /// <summary>Opt-in transform with explicit values (a power
    /// look may differ from the draft). The legacy hueShift
    /// parameter is accepted only so old callers/profiles keep
    /// compiling and parsing; it is IGNORED - no hue rotation
    /// is ever applied. exactColour forces identity.</summary>
    public static RgbColour Apply(RgbColour rgb, int hueShift,
        int colourSaturation, int colourLightness, int gamma,
        int redGain, int greenGain, int blueGain,
        bool exactColour = false)
    {
        _ = hueShift; // hue feature removed: never rotates a colour
        if (exactColour ||
            (colourSaturation == 50 && colourLightness == 50 &&
             gamma == 100 && redGain == 100 && greenGain == 100 &&
             blueGain == 100))
            return rgb;
        var o = RgbToOklch(rgb);
        var hue = o.H;
        var chroma = o.C * (Clamp(colourSaturation, 0, 100) / 50);
        var dl = (Clamp(colourLightness, 0, 100) - 50) / 50;
        var lightness = Clamp(o.L + dl * 0.35, 0.03, 0.97);
        var outRgb = OklchToRgb(new Oklch(lightness, chroma, hue));
        var gammaValue = Clamp(gamma, 50, 150) / 100;
        double Calibrate(double v, int gain) => JsRound(
            Clamp01(Math.Pow(
                Clamp01(v / 255 * (Clamp(gain, 50, 150) / 100)),
                gammaValue)) * 255);
        return new RgbColour(
            Calibrate(outRgb.R, redGain),
            Calibrate(outRgb.G, greenGain),
            Calibrate(outRgb.B, blueGain));
    }

    /// <summary>Effective hex. An invalid colour is returned
    /// unchanged (never silently turned black or another colour);
    /// a valid colour at neutral settings keeps its exact value,
    /// only normalised to lowercase hex spelling.</summary>
    public static string ApplyHex(string hex, AppState s) =>
        ApplyHex(hex, 0, s.ColourSaturation,
            s.ColourLightness, s.Gamma, s.RedGain, s.GreenGain,
            s.BlueGain, exactColour: s.ExactColourMode);

    /// <summary>Effective hex under explicit colour-engine values
    /// (a power-restore look may differ from the current draft; the
    /// values transformed with are the values that were gated).</summary>
    public static string ApplyHex(string hex, int hueShift,
        int colourSaturation, int colourLightness, int gamma,
        int redGain, int greenGain, int blueGain,
        bool exactColour = false)
    {
        if (!TryHexToRgb(hex, out var rgb)) return hex;
        // Hue ignored (feature removed); exact mode is identity,
        // so preview hex == payload hex byte for byte.
        var neutral = exactColour ||
            (colourSaturation == 50 && colourLightness == 50 &&
             gamma == 100 && redGain == 100 && greenGain == 100 &&
             blueGain == 100);
        return neutral
            ? hex.ToLowerInvariant()
            : RgbToHex(Apply(rgb, 0, colourSaturation,
                colourLightness, gamma, redGain, greenGain,
                blueGain));
    }

    /// <summary>
    /// Inverse of Apply for colour pickers. The picker edits the
    /// effective colour the user actually sees beside the swatch,
    /// while AppState.Color remains the base colour consumed by the
    /// existing pipeline. Returning the base colour that reproduces
    /// the picked effective colour keeps the picker, its name/hex
    /// readout, the swatch and the preview telling the same story
    /// without changing the user's colour-engine settings.
    /// Gamut-clipped colours are refined to the closest integer
    /// base colour instead of pretending an exact inverse exists.
    /// </summary>
    public static RgbColour InverseApply(RgbColour effective, AppState s)
    {
        var target = new RgbColour(
            JsRound(Clamp(effective.R, 0, 255)),
            JsRound(Clamp(effective.G, 0, 255)),
            JsRound(Clamp(effective.B, 0, 255)));
        if (IsNeutral(s)) return target;

        var gammaValue = Clamp(s.Gamma, 50, 150) / 100;
        double Uncalibrate(double v, int gain) => JsRound(
            Clamp01(Math.Pow(Clamp01(v / 255), 1 / gammaValue) /
                (Clamp(gain, 50, 150) / 100)) * 255);
        var preCalibration = new RgbColour(
            Uncalibrate(target.R, s.RedGain),
            Uncalibrate(target.G, s.GreenGain),
            Uncalibrate(target.B, s.BlueGain));
        var o = RgbToOklch(preCalibration);
        var saturationFactor =
            Clamp(s.ColourSaturation, 0, 100) / 50;
        var dl = (Clamp(s.ColourLightness, 0, 100) - 50) / 50;
        var candidate = OklchToRgb(new Oklch(
            Clamp(o.L - dl * 0.35, 0, 1),
            saturationFactor > 0.0001
                ? o.C / saturationFactor
                : o.C,
            o.H)); // no hue rotation to invert (feature removed)

        var best = new[]
        {
            JsRound(Clamp(candidate.R, 0, 255)),
            JsRound(Clamp(candidate.G, 0, 255)),
            JsRound(Clamp(candidate.B, 0, 255))
        };
        double Error(double[] baseColour)
        {
            var shown = Apply(new RgbColour(
                baseColour[0], baseColour[1], baseColour[2]), s);
            var dr = shown.R - target.R;
            var dg = shown.G - target.G;
            var db = shown.B - target.B;
            return dr * dr + dg * dg + db * db;
        }

        var bestError = Error(best);
        // Diagonal neighbours too: a one-channel move can look
        // worse while the exact base colour sits one step away
        // in two channels at once (the reported picker case).
        for (var step = 8; step >= 1; step /= 2)
        {
            var improved = true;
            while (improved && bestError > 0)
            {
                improved = false;
                foreach (var dx in new[] { -step, 0, step })
                foreach (var dy in new[] { -step, 0, step })
                foreach (var dz in new[] { -step, 0, step })
                {
                    if (dx == 0 && dy == 0 && dz == 0) continue;
                    var trial = new[]
                    {
                        Clamp(best[0] + dx, 0, 255),
                        Clamp(best[1] + dy, 0, 255),
                        Clamp(best[2] + dz, 0, 255)
                    };
                    var error = Error(trial);
                    if (error + 0.000001 < bestError)
                    {
                        best = trial;
                        bestError = error;
                        improved = true;
                    }
                }
            }
        }
        return new RgbColour(best[0], best[1], best[2]);
    }

    /// <summary>Base-colour hex that reproduces a picked
    /// effective colour under the current colour-engine settings.</summary>
    public static string BaseHexForEffective(
        RgbColour effective, AppState s) =>
        RgbToHex(InverseApply(effective, s));
    // --- Editor conversions (HSV / HSL), for the numeric editor only.
    // These edit the base colour; they are not a display pipeline. ---

    public readonly record struct Hsv(double H, double S, double V);
    public readonly record struct Hsl(double H, double S, double L);

    public static Hsv RgbToHsv(RgbColour rgb)
    {
        double r = rgb.R / 255, g = rgb.G / 255, b = rgb.B / 255;
        var max = Math.Max(r, Math.Max(g, b));
        var min = Math.Min(r, Math.Min(g, b));
        var d = max - min;
        double h = 0;
        if (d != 0)
        {
            if (max == r) h = WrapHue(60 * (((g - b) / d) % 6));
            else if (max == g) h = 60 * ((b - r) / d + 2);
            else h = 60 * ((r - g) / d + 4);
        }
        return new Hsv(h, max == 0 ? 0 : d / max, max);
    }

    public static RgbColour HsvToRgb(Hsv hsv)
    {
        var h = WrapHue(hsv.H);
        var s = Clamp01(hsv.S);
        var v = Clamp01(hsv.V);
        var c = v * s;
        var x = c * (1 - Math.Abs(h / 60 % 2 - 1));
        var m = v - c;
        double r = 0, g = 0, b = 0;
        if (h < 60) { r = c; g = x; }
        else if (h < 120) { r = x; g = c; }
        else if (h < 180) { g = c; b = x; }
        else if (h < 240) { g = x; b = c; }
        else if (h < 300) { r = x; b = c; }
        else { r = c; b = x; }
        return new RgbColour(
            JsRound((r + m) * 255),
            JsRound((g + m) * 255),
            JsRound((b + m) * 255));
    }

    public static Hsl RgbToHsl(RgbColour rgb)
    {
        double r = rgb.R / 255, g = rgb.G / 255, b = rgb.B / 255;
        var max = Math.Max(r, Math.Max(g, b));
        var min = Math.Min(r, Math.Min(g, b));
        var d = max - min;
        var l = (max + min) / 2;
        if (d == 0) return new Hsl(0, 0, l);
        var s = l > 0.5 ? d / (2 - max - min) : d / (max + min);
        double h;
        if (max == r) h = WrapHue(60 * (((g - b) / d) % 6));
        else if (max == g) h = 60 * ((b - r) / d + 2);
        else h = 60 * ((r - g) / d + 4);
        return new Hsl(h, s, l);
    }

    public static RgbColour HslToRgb(Hsl hsl)
    {
        var h = WrapHue(hsl.H);
        var s = Clamp01(hsl.S);
        var l = Clamp01(hsl.L);
        var c = (1 - Math.Abs(2 * l - 1)) * s;
        var x = c * (1 - Math.Abs(h / 60 % 2 - 1));
        var m = l - c / 2;
        double r = 0, g = 0, b = 0;
        if (h < 60) { r = c; g = x; }
        else if (h < 120) { r = x; g = c; }
        else if (h < 180) { g = c; b = x; }
        else if (h < 240) { g = x; b = c; }
        else if (h < 300) { r = x; b = c; }
        else { r = c; b = x; }
        return new RgbColour(
            JsRound((r + m) * 255),
            JsRound((g + m) * 255),
            JsRound((b + m) * 255));
    }

    /// <summary>
    /// HSL shorter-hue interpolation, the native equivalent of the CSS
    /// "in hsl shorter hue" gradient. A grey end borrows the other
    /// end's hue. Gradient blending only; not a colour pipeline.
    /// </summary>
    public static RgbColour BlendHslShorterHue(
        RgbColour a, RgbColour b, double frac)
    {
        var ha = RgbToHsl(a);
        var hb = RgbToHsl(b);
        var hueA = ha.S < 0.01 ? hb.H : ha.H;
        var hueB = hb.S < 0.01 ? hueA : hb.H;
        var delta = ((hueB - hueA + 540) % 360) - 180;
        var f = Clamp01(frac);
        return HslToRgb(new Hsl(
            hueA + delta * f,
            ha.S + (hb.S - ha.S) * f,
            ha.L + (hb.L - ha.L) * f));
    }

    // --- Generated effects (Aurora / Plasma / Fire / Ocean) ---
    // Exact port of effectColourAt and helpers. No hidden gain: the
    // only intensity scale is brightness/100 (100 = identity). The
    // optional manual Colour Engine settings are a separate, visible
    // transform the caller applies after this math.

    public static bool IsGenerated(EffectId id) =>
        id is EffectId.Aurora or EffectId.Plasma or
            EffectId.Fire or EffectId.Ocean or
            EffectId.SilkWave or EffectId.RainbowBreath or
            EffectId.PrismChase or EffectId.AuroraDrift or
            EffectId.MeteorRain or EffectId.OceanPulse or
            EffectId.Nebula or EffectId.CometTail or
            EffectId.EmberGlow or EffectId.CrystalRain or
            EffectId.SolarFlare or EffectId.ForestMist or
            EffectId.VelvetNight;

    /// <summary>cycles/sec = 0.02 + (speed/100)^1.5 * 0.48.</summary>
    public static double EffectPhaseCycles(double timeSeconds, double speed)
    {
        var t = double.IsFinite(timeSeconds) ? timeSeconds : 0;
        var s = Clamp(speed, 0, 100) / 100;
        return t * (0.02 + Math.Pow(s, 1.5) * 0.48);
    }

    /// <summary>Exact brightness scale: 100 identity, 0 black.</summary>
    public static RgbColour ApplyBrightness(RgbColour c, double brightness)
    {
        var scale = Clamp(brightness, 0, 100) / 100;
        return new RgbColour(
            JsRound(Clamp(c.R, 0, 255) * scale),
            JsRound(Clamp(c.G, 0, 255) * scale),
            JsRound(Clamp(c.B, 0, 255) * scale));
    }

    private const double Tau = Math.PI * 2;

    private static double Smooth01(double v)
    {
        var x = Clamp01(v);
        return x * x * (3 - 2 * x);
    }

    private static RgbColour PaletteAt(RgbColour[] stops, double position)
    {
        var safe = double.IsFinite(position) ? position : 0;
        var wrapped = ((safe % 1) + 1) % 1;
        var scaled = wrapped * stops.Length;
        var index = (int)Math.Floor(scaled) % stops.Length;
        var next = stops[(index + 1) % stops.Length];
        var f = Smooth01(scaled - Math.Floor(scaled));
        var a = stops[index];
        return new RgbColour(
            a.R + (next.R - a.R) * f,
            a.G + (next.G - a.G) * f,
            a.B + (next.B - a.B) * f);
    }

    private static RgbColour[] Palette(params string[] hexes) =>
        hexes.Select(HexToRgb).ToArray();

    private static readonly RgbColour[] AuroraPalette = Palette(
        "#063b3f", "#0a7a5c", "#19d68f", "#12b5c9", "#5b4fd6", "#8a3ffc");
    private static readonly RgbColour[] PlasmaPalette = Palette(
        "#2b0a4a", "#6a1fd0", "#1f6fe0", "#12c8d8", "#ff4fa3", "#ff8a3d");
    private static readonly RgbColour[] FirePalette = Palette(
        "#0d0200", "#4d0a00", "#a81e00", "#e85d04", "#faa307", "#ffe8a3");
    private static readonly RgbColour[] OceanPalette = Palette(
        "#021a3a", "#043a7a", "#07689f", "#0aa6c2", "#3fd9c0", "#b8f1e4");
    private static readonly RgbColour[] AuroraDriftPalette = Palette(
        "#00d47e", "#00b8a9", "#1f7ae0", "#6c4ce6", "#8a4fff", "#18c9b0");
    private static readonly RgbColour[] OceanPulsePalette = Palette(
        "#044a9c", "#087ec4", "#0db8c9", "#2ad6c0");
    private static readonly RgbColour MeteorBaseColour = HexToRgb("#060d24");
    private static readonly RgbColour MeteorTrailColour = HexToRgb("#3ac8ff");
    private static readonly RgbColour MeteorCrestColour = HexToRgb("#e8f9ff");
    private static readonly RgbColour[] NebulaPalette = Palette(
        "#2a1052", "#6d28d9", "#a855f7", "#ec4899", "#f472b6", "#5b21b6");
    private static readonly RgbColour[] EmberGlowPalette = Palette(
        "#1a0400", "#5c1000", "#a62400", "#e04800", "#ff7a1a", "#ffb347");
    private static readonly RgbColour[] SolarFlarePalette = Palette(
        "#2e0a00", "#8f2500", "#e65100", "#ff9100", "#ffd600", "#fff59d");
    private static readonly RgbColour[] ForestMistPalette = Palette(
        "#061f14", "#0d4a2e", "#1a7f4c", "#3db876", "#7ae0a0", "#256f49");
    private static readonly RgbColour[] VelvetNightPalette = Palette(
        "#07061a", "#141042", "#2a1d6e", "#452c9e", "#1e3a8a", "#312e81");
    private static readonly RgbColour CometTailBase = HexToRgb("#080a18");
    private static readonly RgbColour CometTailMid = HexToRgb("#7c3aed");
    private static readonly RgbColour CometTailHead = HexToRgb("#f0f9ff");
    private static readonly RgbColour CrystalBase = HexToRgb("#061126");
    private static readonly RgbColour CrystalDrop = HexToRgb("#7dd3fc");
    private static readonly RgbColour CrystalIce = HexToRgb("#e0f7ff");

    private static RgbColour GeneratedColour(
        EffectId effect, double phase, double x)
    {
        switch (effect)
        {
            case EffectId.Aurora:
            {
                phase *= 0.7;
                var bend = 0.22 * Math.Sin(Tau * (x + 0.35 * phase));
                var curtain =
                    0.5 + 0.5 * Math.Sin(Tau * (2 * x - phase + bend));
                var shimmer =
                    0.5 + 0.5 * Math.Sin(Tau * (5 * x + 1.6 * phase) + 1.1);
                var pos = 0.12 + 0.76 * curtain;
                var intensity = 0.3 + 0.7 * Math.Pow(curtain, 1.5) *
                                (0.8 + 0.2 * shimmer);
                var c = PaletteAt(AuroraPalette, pos);
                return new RgbColour(
                    c.R * intensity, c.G * intensity, c.B * intensity);
            }
            case EffectId.Plasma:
            {
                phase *= 0.28;
                var s =
                    (Math.Sin(Tau * (3 * x + phase)) +
                     Math.Sin(Tau * (2 * x - 1.7 * phase) + 1.3) +
                     Math.Sin(Tau * (5 * x + 0.6 * phase) + 4.1)) / 3;
                var pos = 0.5 + 0.5 * s;
                var intensity = 0.55 + 0.45 * pos;
                var c = PaletteAt(PlasmaPalette, pos);
                return new RgbColour(
                    c.R * intensity, c.G * intensity, c.B * intensity);
            }
            case EffectId.Fire:
            {
                phase *= 0.16;
                var heat = Clamp01(
                    0.5 + 0.5 *
                    (0.55 * Math.Sin(Tau * (2 * x - 1.5 * phase)) +
                     0.3 * Math.Sin(Tau * (5 * x - 2.6 * phase) + 1.7) +
                     0.15 * Math.Sin(Tau * (9 * x - 4.2 * phase) + 4.0)));
                return PaletteAt(FirePalette, Math.Pow(heat, 1.4));
            }
            case EffectId.Ocean:
            {
                phase *= 0.5;
                var swell = 0.5 + 0.5 * Math.Sin(Tau * (1.5 * x - 0.8 * phase));
                var chop =
                    0.5 + 0.5 * Math.Sin(Tau * (4 * x + 1.3 * phase) + 2.2);
                var pos = Clamp01(0.08 + 0.62 * swell + 0.3 * swell * chop);
                var intensity = 0.45 + 0.55 * swell;
                var c = PaletteAt(OceanPalette, pos);
                return new RgbColour(
                    c.R * intensity, c.G * intensity, c.B * intensity);
            }
            case EffectId.SilkWave:
            {
                // Engine wave math: hue travels with a brightness
                // swell (wavelength 24 LEDs, so half a cycle across
                // one 12-LED fan; x is 0..1 across the tube).
                var pos = x * 0.5;
                var hue = (phase + pos) * 360.0;
                var envelope = 0.35 + 0.65 * (0.5 + 0.5 *
                    Math.Sin(Tau * (pos - phase)));
                var c = HsvToRgb(new Hsv(hue, 1, 1));
                return new RgbColour(
                    c.R * envelope, c.G * envelope, c.B * envelope);
            }
            case EffectId.RainbowBreath:
            {
                // Engine spectrum-breathing: whole strip one hue,
                // breathing envelope 0.15..1, hue cycles with it.
                var envelope = 0.15 + 0.85 *
                    (0.5 - 0.5 * Math.Cos(Tau * phase));
                var c = HsvToRgb(new Hsv(phase * 360.0, 1, 1));
                return new RgbColour(
                    c.R * envelope, c.G * envelope, c.B * envelope);
            }
            case EffectId.PrismChase:
            {
                // Engine spectrum-chase: bright head, quadratic
                // tail over 45% of the strip, head hue cycles.
                var behind = phase - x;
                behind -= Math.Floor(behind);
                var tail = 0.45;
                var envelope = behind <= tail
                    ? Math.Pow(1 - behind / tail, 2.0) : 0;
                var c = HsvToRgb(new Hsv(phase * 360.0, 1, 1));
                return new RgbColour(
                    c.R * envelope, c.G * envelope, c.B * envelope);
            }
            case EffectId.AuroraDrift:
            {
                // Smooth sine-blended green, teal, blue, violet flow.
                var driftA = 0.5 + 0.5 * Math.Sin(Tau * (1.25 * x - 0.35 * phase));
                var driftB = 0.5 + 0.5 * Math.Sin(Tau * (2.1 * x + 0.22 * phase) + 1.4);
                var pos = 0.65 * driftA + 0.35 * driftB;
                var swell = 0.62 + 0.38 * (0.5 + 0.5 * Math.Sin(Tau * (0.9 * x + 0.28 * phase)));
                var c = PaletteAt(AuroraDriftPalette, pos);
                return new RgbColour(
                    c.R * swell, c.G * swell, c.B * swell);
            }
            case EffectId.MeteorRain:
            {
                // Deep base colour with a single smooth travelling wave
                // and fading tail repeating in one consistent direction.
                var behind = phase * 1.15 - x;
                behind -= Math.Floor(behind);
                const double tail = 0.58;
                var wave = behind <= tail
                    ? Math.Pow(1 - behind / tail, 2.4) : 0;
                var crest = behind <= 0.09
                    ? Smooth01(1 - behind / 0.09) : 0;
                var r = MeteorBaseColour.R + (MeteorTrailColour.R - MeteorBaseColour.R) * wave
                        + (MeteorCrestColour.R - MeteorTrailColour.R) * crest * 0.85;
                var g = MeteorBaseColour.G + (MeteorTrailColour.G - MeteorBaseColour.G) * wave
                        + (MeteorCrestColour.G - MeteorTrailColour.G) * crest * 0.85;
                var b = MeteorBaseColour.B + (MeteorTrailColour.B - MeteorBaseColour.B) * wave
                        + (MeteorCrestColour.B - MeteorTrailColour.B) * crest * 0.85;
                return new RgbColour(r, g, b);
            }
            case EffectId.OceanPulse:
            {
                // Blue and turquoise slowly breathing with a gentle
                // spatial colour shift.
                var breath = 0.5 - 0.5 * Math.Cos(Tau * (phase * 0.65));
                var intensity = 0.28 + 0.72 * breath;
                var pos = Clamp01(0.5 + 0.42 * (breath - 0.5) * 2
                    + 0.08 * Math.Sin(Tau * (x - 0.25 * phase)));
                var c = PaletteAt(OceanPulsePalette, pos);
                return new RgbColour(
                    c.R * intensity, c.G * intensity, c.B * intensity);
            }
            case EffectId.Nebula:
            {
                var driftA = 0.5 + 0.5 * Math.Sin(Tau * (1.1 * x - 0.28 * phase));
                var driftB = 0.5 + 0.5 * Math.Sin(Tau * (1.9 * x + 0.2 * phase) + 2.1);
                var pos = 0.6 * driftA + 0.4 * driftB;
                var cloud = 0.48 + 0.52 * (0.5 + 0.5 * Math.Sin(Tau * (0.85 * x + 0.22 * phase) + 0.7));
                var c = PaletteAt(NebulaPalette, pos);
                return new RgbColour(c.R * cloud, c.G * cloud, c.B * cloud);
            }
            case EffectId.CometTail:
            {
                var behind = phase * 1.05 - x;
                behind -= Math.Floor(behind);
                const double tail = 0.62;
                var wave = behind <= tail ? Math.Pow(1 - behind / tail, 2.2) : 0;
                var crest = behind <= 0.10 ? Smooth01(1 - behind / 0.10) : 0;
                var r = CometTailBase.R + (CometTailMid.R - CometTailBase.R) * wave
                        + (CometTailHead.R - CometTailMid.R) * crest * 0.9;
                var g = CometTailBase.G + (CometTailMid.G - CometTailBase.G) * wave
                        + (CometTailHead.G - CometTailMid.G) * crest * 0.9;
                var b = CometTailBase.B + (CometTailMid.B - CometTailBase.B) * wave
                        + (CometTailHead.B - CometTailMid.B) * crest * 0.9;
                return new RgbColour(r, g, b);
            }
            case EffectId.EmberGlow:
            {
                var p = phase * 0.45;
                var glow = 0.5 + 0.5 * Math.Sin(Tau * (0.8 * x - 0.6 * p));
                var pulse = 0.45 + 0.55 * (0.5 - 0.5 * Math.Cos(Tau * p));
                var pos = Clamp01(0.25 + 0.55 * glow + 0.2 * pulse);
                var intensity = 0.42 + 0.58 * pulse;
                var c = PaletteAt(EmberGlowPalette, pos);
                return new RgbColour(c.R * intensity, c.G * intensity, c.B * intensity);
            }
            case EffectId.CrystalRain:
            {
                var b1 = phase * 1.1 - x; b1 -= Math.Floor(b1);
                var b2 = phase * 1.1 - x + 0.5; b2 -= Math.Floor(b2);
                const double tail = 0.36;
                var d1 = b1 <= tail ? Math.Pow(1 - b1 / tail, 2.6) : 0;
                var d2 = b2 <= tail ? Math.Pow(1 - b2 / tail, 2.6) : 0;
                var drop = Math.Max(d1, d2 * 0.82);
                var ice = Math.Max(
                    b1 <= 0.08 ? Smooth01(1 - b1 / 0.08) : 0,
                    b2 <= 0.08 ? Smooth01(1 - b2 / 0.08) * 0.75 : 0);
                var r = CrystalBase.R + (CrystalDrop.R - CrystalBase.R) * drop
                        + (CrystalIce.R - CrystalDrop.R) * ice * 0.85;
                var g = CrystalBase.G + (CrystalDrop.G - CrystalBase.G) * drop
                        + (CrystalIce.G - CrystalDrop.G) * ice * 0.85;
                var b = CrystalBase.B + (CrystalDrop.B - CrystalBase.B) * drop
                        + (CrystalIce.B - CrystalDrop.B) * ice * 0.85;
                return new RgbColour(r, g, b);
            }
            case EffectId.SolarFlare:
            {
                var wave = 0.5 + 0.5 * Math.Sin(Tau * (1.2 * x - 0.75 * phase));
                var ridge = Math.Pow(wave, 1.35);
                var pos = Clamp01(0.1 + 0.9 * ridge);
                var intensity = 0.45 + 0.55 * ridge;
                var c = PaletteAt(SolarFlarePalette, pos);
                return new RgbColour(c.R * intensity, c.G * intensity, c.B * intensity);
            }
            case EffectId.ForestMist:
            {
                var p = phase * 0.35;
                var m1 = 0.5 + 0.5 * Math.Sin(Tau * (1.15 * x - 0.5 * p));
                var m2 = 0.5 + 0.5 * Math.Sin(Tau * (2.3 * x + 0.3 * p) + 1.8);
                var pos = 0.65 * m1 + 0.35 * m2;
                var intensity = 0.4 + 0.6 * (0.55 + 0.45 * m1);
                var c = PaletteAt(ForestMistPalette, pos);
                return new RgbColour(c.R * intensity, c.G * intensity, c.B * intensity);
            }
            case EffectId.VelvetNight:
            {
                var p = phase * 0.25;
                var drift = 0.5 + 0.5 * Math.Sin(Tau * (0.9 * x + 0.4 * p));
                var shimmer = 0.5 + 0.5 * Math.Cos(Tau * (1.7 * x - 0.3 * p) + 1.2);
                var pos = 0.7 * drift + 0.3 * shimmer;
                var intensity = 0.38 + 0.42 * drift;
                var c = PaletteAt(VelvetNightPalette, pos);
                return new RgbColour(c.R * intensity, c.G * intensity, c.B * intensity);
            }
            default:
                return new RgbColour(0, 0, 0);
        }
    }

    /// <summary>
    /// Colour of one LED at one instant, exactly as the Electron
    /// effectColourAt (audio hook omitted: nothing captures audio and
    /// no caller passes a level, so no fake input is invented).
    /// </summary>
    public static RgbColour EffectColourAt(EffectId effect,
        double timeSeconds, int ledIndex, int ledCount,
        double speed = 50, double brightness = 100)
    {
        // Only the four generated effects have generated colours.
        // Anything else is a caller error, refused loudly instead
        // of silently previewing black or a substituted effect.
        if (!IsGenerated(effect))
            throw new ArgumentOutOfRangeException(nameof(effect),
                effect, "Effect does not generate its own colours.");
        var count = Math.Max(1, ledCount);
        var index = ((ledIndex % count) + count) % count;
        var x = count == 1 ? 0 : index / (double)count;
        var phase = EffectPhaseCycles(timeSeconds, speed);
        var baseColour = GeneratedColour(effect, phase, x);
        return ApplyBrightness(baseColour, brightness);
    }
}
