#include "urgb/streaming.hpp"

#include <algorithm>
#include <cmath>

namespace urgb {
namespace {

constexpr double kPi = 3.14159265358979323846;

// Non-finite inputs (NaN/inf from a corrupt setting or a phase
// computed after a very long stall) must never reach a float->int
// cast, which is undefined behaviour. They collapse to 0 here, so a
// bad value renders black/phase-0 instead of crashing the worker.
double clamp01(double v) {
    return std::isfinite(v) ? std::clamp(v, 0.0, 1.0) : 0.0;
}
double wrapHue(double h) {
    if (!std::isfinite(h)) return 0.0;
    h = std::fmod(h, 360.0);
    return h < 0.0 ? h + 360.0 : h;
}
double wrap01(double v) {
    if (!std::isfinite(v)) return 0.0;
    v = std::fmod(v, 1.0);
    return v < 0.0 ? v + 1.0 : v;
}
uint8_t toByte(double v) {
    return (uint8_t)std::lround(clamp01(v) * 255.0);
}
// Shortest signed hue distance from a to b, in (-180, 180].
double hueDelta(double from, double to) {
    double d = wrapHue(to - from);
    return d > 180.0 ? d - 360.0 : d;
}

bool isMultiColourAnimated(const std::string& e) {
    return e == "rainbow" || e == "spectrum-cycle" || e == "wave" ||
           e == "spectrum-breathing" || e == "spectrum-chase" ||
           e == "spectrum-chase-fade" || e == "chase-rainbow" ||
           e == "random-flicker" || e == "gentle-transition" ||
           e == "wave-propagation" || e == "wave-propagation-pause" ||
           e == "red-pulse";
}
bool isColourAnimated(const std::string& e) {
    return e == "breathing" || e == "flashing" || e == "chase" ||
           e == "chase-fade";
}
// Software-only animated effects with no firmware mode: always
// streamed, at every setting (identity included).
bool isSoftwareAnimated(const std::string& e) {
    return e == "comet" || e == "gradient" || e == "color-cycle" ||
           e == "aurora-drift" || e == "meteor-rain" || e == "ocean-pulse" ||
           e == "aurora" || e == "plasma" || e == "fire" || e == "ocean" ||
           e == "nebula" || e == "comet-tail" || e == "ember-glow" ||
           e == "crystal-rain" || e == "solar-flare" || e == "forest-mist" ||
           e == "velvet-night";
}
}  // namespace

bool isSoftwareAnimatedEffect(const std::string& effect) {
    return isSoftwareAnimated(effect);
}

namespace {

// Deterministic per-LED flicker value in 0..1 (hash of LED index and
// time bucket). No RNG state, so frames are reproducible in tests.
double flickerValue(int led, int64_t bucket) {
    uint32_t x = (uint32_t)(led + 1) * 2654435761u ^
                 (uint32_t)(bucket + 1) * 2246822519u;
    x ^= x >> 13;
    x *= 3266489917u;
    x ^= x >> 16;
    return (x & 0xFFFF) / 65535.0;
}

}  // namespace

HsvColor rgbToHsv(RgbColor color) {
    double r = color.r / 255.0, g = color.g / 255.0, b = color.b / 255.0;
    double max = std::max({r, g, b}), min = std::min({r, g, b});
    double delta = max - min;
    HsvColor out;
    out.v = max;
    out.s = max == 0.0 ? 0.0 : delta / max;
    if (delta == 0.0) {
        out.h = 0.0;
    } else if (max == r) {
        out.h = wrapHue(60.0 * std::fmod((g - b) / delta, 6.0));
    } else if (max == g) {
        out.h = 60.0 * ((b - r) / delta + 2.0);
    } else {
        out.h = 60.0 * ((r - g) / delta + 4.0);
    }
    return out;
}

RgbColor hsvToRgb(HsvColor color) {
    double h = wrapHue(color.h);
    double s = clamp01(color.s), v = clamp01(color.v);
    double c = v * s;
    double x = c * (1.0 - std::abs(std::fmod(h / 60.0, 2.0) - 1.0));
    double m = v - c;
    double r = 0, g = 0, b = 0;
    if (h < 60) { r = c; g = x; }
    else if (h < 120) { r = x; g = c; }
    else if (h < 180) { g = c; b = x; }
    else if (h < 240) { g = x; b = c; }
    else if (h < 300) { r = x; b = c; }
    else { r = c; b = x; }
    return {toByte(r + m), toByte(g + m), toByte(b + m)};
}

HslColor rgbToHsl(RgbColor color) {
    double r = color.r / 255.0, g = color.g / 255.0, b = color.b / 255.0;
    double max = std::max({r, g, b}), min = std::min({r, g, b});
    double delta = max - min;
    HslColor out;
    out.l = (max + min) / 2.0;
    if (delta == 0.0) {
        out.h = 0.0;
        out.s = 0.0;
        return out;
    }
    out.s = out.l > 0.5 ? delta / (2.0 - max - min)
                        : delta / (max + min);
    if (max == r) out.h = wrapHue(60.0 * std::fmod((g - b) / delta, 6.0));
    else if (max == g) out.h = 60.0 * ((b - r) / delta + 2.0);
    else out.h = 60.0 * ((r - g) / delta + 4.0);
    return out;
}

RgbColor hslToRgb(HslColor color) {
    double h = wrapHue(color.h);
    double s = clamp01(color.s), l = clamp01(color.l);
    double c = (1.0 - std::abs(2.0 * l - 1.0)) * s;
    double x = c * (1.0 - std::abs(std::fmod(h / 60.0, 2.0) - 1.0));
    double m = l - c / 2.0;
    double r = 0, g = 0, b = 0;
    if (h < 60) { r = c; g = x; }
    else if (h < 120) { r = x; g = c; }
    else if (h < 180) { g = c; b = x; }
    else if (h < 240) { g = x; b = c; }
    else if (h < 300) { r = x; b = c; }
    else { r = c; b = x; }
    return {toByte(r + m), toByte(g + m), toByte(b + m)};
}

RgbColor adjustSaturationIllumination(RgbColor color, int saturation,
                                      int illumination) {
    // Saturation/illumination sliders were removed at the owner's
    // request (Brightness is the only intensity control). Old
    // payloads/profiles may still carry the fields: they are
    // ignored, never an error, and the picked colour goes out
    // exactly as picked.
    (void)saturation;
    (void)illumination;
    return color;
}


namespace {
double srgbToLinear(double v) {
    v = clamp01(v);
    return v <= 0.04045 ? v / 12.92
                        : std::pow((v + 0.055) / 1.055, 2.4);
}
double linearToSrgb(double v) {
    v = std::max(0.0, std::isfinite(v) ? v : 0.0);
    return v <= 0.0031308 ? 12.92 * v
                          : 1.055 * std::pow(v, 1.0 / 2.4) - 0.055;
}
double cbrtSigned(double v) {
    return std::cbrt(std::isfinite(v) ? v : 0.0);
}
}  // namespace

OklchColor rgbToOklch(RgbColor color) {
    double r = srgbToLinear(color.r / 255.0);
    double g = srgbToLinear(color.g / 255.0);
    double b = srgbToLinear(color.b / 255.0);
    double l = cbrtSigned(0.4122214708 * r + 0.5363325363 * g +
                          0.0514459929 * b);
    double m = cbrtSigned(0.2119034982 * r + 0.6806995451 * g +
                          0.1073969566 * b);
    double s = cbrtSigned(0.0883024619 * r + 0.2817188376 * g +
                          0.6299787005 * b);
    double L = 0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s;
    double A = 1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s;
    double B = 0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s;
    OklchColor out;
    out.l = L;
    out.c = std::sqrt(A * A + B * B);
    out.h = wrapHue(std::atan2(B, A) * 180.0 / kPi);
    return out;
}

RgbColor oklchToRgb(OklchColor color) {
    double h = wrapHue(color.h) * kPi / 180.0;
    double A = color.c * std::cos(h);
    double B = color.c * std::sin(h);
    double l = color.l + 0.3963377774 * A + 0.2158037573 * B;
    double m = color.l - 0.1055613458 * A - 0.0638541728 * B;
    double s = color.l - 0.0894841775 * A - 1.2914855480 * B;
    l = l * l * l; m = m * m * m; s = s * s * s;
    double r = +4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s;
    double g = -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s;
    double b = -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s;
    return {toByte(linearToSrgb(r)), toByte(linearToSrgb(g)),
            toByte(linearToSrgb(b))};
}

bool colourEngineIsNeutral(const EffectSettings& settings) {
    return ((settings.hueShift % 360) + 360) % 360 == 0 &&
           settings.colourSaturation == 50 &&
           settings.colourLightness == 50 && settings.gamma == 100 &&
           settings.redGain == 100 && settings.greenGain == 100 &&
           settings.blueGain == 100;
}

RgbColor applyColourEngine(RgbColor color,
                           const EffectSettings& settings) {
    if (colourEngineIsNeutral(settings)) return color;
    OklchColor o = rgbToOklch(color);
    o.h = wrapHue(o.h + settings.hueShift);
    double sat = std::clamp(settings.colourSaturation, 0, 100) / 50.0;
    o.c *= sat;
    double dl = (std::clamp(settings.colourLightness, 0, 100) - 50) /
                50.0;
    // Soft perceptual limits: full lightness travel moves L by at
    // most 0.35 and stays inside 0.03..0.97, so the hue survives
    // instead of washing to white or crushing to black.
    o.l = std::clamp(o.l + dl * 0.35, 0.03, 0.97);
    RgbColor out = oklchToRgb(o);
    double gamma = std::clamp(settings.gamma, 50, 150) / 100.0;
    auto calibrate = [&](uint8_t v, int gain) {
        double x = clamp01(v / 255.0 *
                           (std::clamp(gain, 50, 150) / 100.0));
        return toByte(std::pow(x, gamma));
    };
    return {calibrate(out.r, settings.redGain),
            calibrate(out.g, settings.greenGain),
            calibrate(out.b, settings.blueGain)};
}

RgbColor applyRendererGain(RgbColor color) {
    // Identity: the old green/blue gain was never hardware-verified
    // and made streamed colours differ from static. Exact colour
    // everywhere; manual calibration gains are the honest control.
    return color;
}

const std::vector<CalibratedSwatch>& calibratedSwatches() {
    static const std::vector<CalibratedSwatch> swatches = {
        {"Red", "#ff0000", {255, 0, 0}},
        {"Orange", "#ffa500", {255, 165, 0}},
        {"Yellow", "#ffea00", {255, 234, 0}},
        {"Green", "#00e65c", {0, 230, 92}},
        {"Cyan", "#00e5ff", {0, 229, 255}},
        {"Blue", "#0057ff", {0, 87, 255}},
        {"Purple", "#a020f0", {160, 32, 240}},
        {"Pink", "#ff4fa3", {255, 79, 163}},
    };
    return swatches;
}

RgbColor gradientColourAt(const std::vector<RgbColor>& stops,
                          double position, bool wrap) {
    if (stops.empty()) return {0, 0, 0};
    if (stops.size() == 1) return stops[0];
    // Non-finite position: std::clamp passes NaN through and the
    // segment index cast below would be undefined behaviour.
    double pos = !std::isfinite(position)
                     ? 0.0
                     : (wrap ? wrap01(position)
                             : std::clamp(position, 0.0, 1.0));
    // Segment coordinate: wrap mode has one segment per stop (last
    // wraps back to first); non-wrap has stops-1 segments.
    double segments = wrap ? (double)stops.size()
                           : (double)(stops.size() - 1);
    double scaled = pos * segments;
    size_t lo = (size_t)std::floor(scaled);
    if (lo >= stops.size()) lo = stops.size() - 1;
    double frac = scaled - (double)lo;
    size_t hi = wrap ? (lo + 1) % stops.size()
                     : std::min(lo + 1, stops.size() - 1);
    if (frac <= 0.0 || lo == hi) return stops[lo];
    HsvColor a = rgbToHsv(stops[lo]);
    HsvColor b = rgbToHsv(stops[hi]);
    // Achromatic stops have no hue; borrow the other stop's hue so a
    // white->purple ramp does not swing through red.
    if (a.s < 0.001 && b.s >= 0.001) a.h = b.h;
    if (b.s < 0.001 && a.s >= 0.001) b.h = a.h;
    HsvColor mix;
    mix.h = wrapHue(a.h + hueDelta(a.h, b.h) * frac);
    mix.s = a.s + (b.s - a.s) * frac;
    mix.v = a.v + (b.v - a.v) * frac;
    return hsvToRgb(mix);
}

double speedPhaseRate(int speed) {
    double t = std::clamp(speed, 0, 100) / 100.0;
    return 0.02 + std::pow(t, 1.5) * 0.48;
}

bool effectUsesGradient(const std::string& effect) {
    return effect == "custom" || effect == "custom-rainbow" ||
           effect == "multi-colour" || effect == "gradient" ||
           effect == "per-led";
}

bool effectUsesColour(const std::string& effect) {
    return effect == "static" || effect == "direct" ||
           effect == "comet" || isColourAnimated(effect) ||
           effectUsesGradient(effect);
}

bool effectIsAnimated(const std::string& effect) {
    return isMultiColourAnimated(effect) || isColourAnimated(effect) ||
           isSoftwareAnimated(effect) ||
           effect == "custom-rainbow" || effect == "multi-colour" ||
           effect == "music";
}

bool effectStreams(const EffectSettings& settings) {
    const std::string& e = settings.effect;
    if (e == "custom-rainbow" || e == "multi-colour" ||
        e == "per-led")
        return true;
    if (isSoftwareAnimated(e)) return true;
    if (isMultiColourAnimated(e)) return true;
    if (isColourAnimated(e)) {
        // Firmware at identity (hardware-verified breathing); stream
        // as soon as the user asks for a speed the firmware packet
        // cannot carry. Saturation/illumination no longer exist.
        return settings.speed != 50 ||
               !colourEngineIsNeutral(settings);
    }
    return false;
}

void renderStreamFrameInto(const EffectSettings& settings,
                           const StreamChannel& channel,
                           double phaseCycles,
                           std::vector<RgbColor>& out) {
    out.clear();
    const int leds = channel.ledCount;
    if (leds < 1 || leds > 255) return;
    const std::string& e = settings.effect;
    // Normalise the phase into [0, 4) cycles once: gentle-transition
    // runs at quarter rate (period 4), every other renderer has
    // period 1, and the flicker time-bucket cast below stays far
    // from overflow no matter how long the stream has been running
    // (or how corrupt the caller's phase is).
    const double phase4 =
        std::isfinite(phaseCycles)
            ? wrap01(phaseCycles / 4.0) * 4.0
            : 0.0;
    const double phase = settings.direction == "reverse"
                             ? wrap01(-phase4)
                             : wrap01(phase4);
    // A per-header colour override (colour + its own brightness,
    // mirroring the firmware EC36 path) applies only where the
    // effect actually uses the picked colour. Spectrum/gradient
    // effects ignore the picked colour, so a stale override from an
    // earlier static apply must not hijack their brightness either:
    // dimming Rainbow has to dim every selected header.
    const bool overrideApplies = channel.hasColourOverride &&
                                 effectUsesColour(e) &&
                                 !effectUsesGradient(e);
    const double brightness =
        std::clamp(overrideApplies ? channel.overrideBrightness
                                   : settings.brightness,
                   0, 100) /
        100.0;

    // Base picked colour for colour effects, adjusted once per frame.
    RgbColor base = overrideApplies ? channel.colourOverride
                                    : channel.colour;
    base = adjustSaturationIllumination(base, settings.saturation,
                                        settings.illumination);
    HsvColor baseHsv = rgbToHsv(base);

    auto finish = [&](RgbColor c, double envelope) {
        c = applyColourEngine(c, settings);
        double v = clamp01(envelope) * brightness;
        RgbColor scaled{(uint8_t)std::lround(c.r * v),
                        (uint8_t)std::lround(c.g * v),
                        (uint8_t)std::lround(c.b * v)};
        return applyRendererGain(scaled);
    };
    // Spectrum colour at a hue: full saturation/value always
    // (saturation/illumination sliders removed; Brightness scales
    // in finish()).
    const double spectrumSat = 1.0;
    const double spectrumValue = 1.0;
    auto spectrum = [&](double hue, double envelope) {
        RgbColor c = hsvToRgb({wrapHue(hue), spectrumSat,
                               spectrumValue});
        return finish(c, envelope);
    };

    std::vector<RgbColor>& frame = out;
    frame.reserve((size_t)leds);
    // Rainbow tile: one fan (12 LEDs) carries the whole spectrum.
    const int tile = std::min(leds, 12);

    if (e == "rainbow") {
        for (int i = 0; i < leds; ++i) {
            double hue = phase * 360.0 +
                         360.0 * (i % tile) / (double)tile;
            frame.push_back(spectrum(hue, 1.0));
        }
    } else if (e == "spectrum-cycle" || e == "gentle-transition") {
        double rate = e == "gentle-transition" ? 0.25 : 1.0;
        RgbColor c = spectrum(wrap01(phase4 * rate) * 360.0, 1.0);
        frame.assign((size_t)leds, c);
    } else if (e == "color-cycle") {
        // Uniform hue cycle with a soft saturation swell: distinct
        // from spectrum-cycle's flat full-saturation cycle.
        double swell = 0.72 + 0.28 * std::sin(2 * kPi * phase);
        RgbColor c = hsvToRgb({phase * 360.0, clamp01(swell), 1.0});
        frame.assign((size_t)leds, finish(c, 1.0));
    } else if (e == "comet") {
        // Picked-colour comet: white-hot head, long exponential
        // tail, dark sky behind. Distinct from chase's even meteor.
        double head = phase * leds;
        double tailLength = std::max(4.0, leds * 0.75);
        for (int i = 0; i < leds; ++i) {
            double behind = std::fmod(head - i + leds, (double)leds);
            double envelope = behind <= tailLength
                                  ? std::exp(-behind / (tailLength / 3.0))
                                  : 0.0;
            RgbColor c = base;
            if (behind < 1.5) {  // hot head toward white
                double t = (1.0 - behind / 1.5) * 0.35;
                c = {(uint8_t)std::lround(base.r + (255 - base.r) * t),
                     (uint8_t)std::lround(base.g + (255 - base.g) * t),
                     (uint8_t)std::lround(base.b + (255 - base.b) * t)};
            }
            frame.push_back(finish(c, envelope));
        }
    } else if (e == "spectrum-breathing") {
        double envelope =
            0.15 + 0.85 * (0.5 - 0.5 * std::cos(2 * kPi * phase));
        RgbColor c = spectrum(phase * 360.0, envelope);
        frame.assign((size_t)leds, c);
    } else if (e == "wave") {
        // Hue wave with a travelling brightness swell: visibly
        // different from rainbow's even tile (wavelength 24 LEDs,
        // envelope peaks travel with the hue front).
        for (int i = 0; i < leds; ++i) {
            double pos = i / 24.0;
            double hue = (phase + pos) * 360.0;
            double envelope =
                0.35 + 0.65 * (0.5 + 0.5 * std::sin(
                                   2 * kPi * (pos - phase)));
            frame.push_back(spectrum(hue, envelope));
        }
    } else if (e == "wave-propagation" ||
               e == "wave-propagation-pause") {
        // Expanding pulse from the centre; the pause variant holds
        // darkness for the second half of each cycle.
        double cycle = phase;
        if (e == "wave-propagation-pause") {
            cycle = phase < 0.5 ? phase * 2.0 : 1.0;
        }
        double centre = (leds - 1) / 2.0;
        double radius = cycle * (centre + 4.0);
        for (int i = 0; i < leds; ++i) {
            double dist = std::abs(i - centre);
            double envelope =
                std::exp(-std::pow(dist - radius, 2.0) / 8.0);
            if (e == "wave-propagation-pause" && phase >= 0.5)
                envelope = 0.0;
            frame.push_back(
                spectrum(phase * 360.0 + dist * 6.0, envelope));
        }
    } else if (e == "chase-rainbow" || e == "spectrum-chase" ||
               e == "spectrum-chase-fade" || e == "chase" ||
               e == "chase-fade") {
        // Meteor: bright head travelling the strip, fading tail.
        // Rainbow variant colours the tail by position; spectrum
        // variants cycle the head hue; colour variants use the
        // picked colour. Chase-fade has the longer, softer tail.
        bool fade = e == "chase-fade" || e == "spectrum-chase-fade";
        double tailLength = fade ? leds * 0.9 : leds * 0.45;
        double head = phase * leds;
        for (int i = 0; i < leds; ++i) {
            double behind = std::fmod(head - i + leds, (double)leds);
            double envelope = behind <= tailLength
                                  ? std::pow(1.0 - behind / tailLength,
                                             fade ? 1.2 : 2.0)
                                  : 0.0;
            if (e == "chase-rainbow") {
                frame.push_back(spectrum(
                    360.0 * (i % tile) / (double)tile + phase * 360.0,
                    envelope));
            } else if (e == "spectrum-chase" ||
                       e == "spectrum-chase-fade") {
                frame.push_back(spectrum(phase * 360.0, envelope));
            } else {
                frame.push_back(finish(base, envelope));
            }
        }
    } else if (e == "aurora-drift") {
        // Smooth sine-blended green, teal, blue and violet flow.
        static const std::vector<RgbColor> palette = {
            {0, 212, 126},   // #00d47e
            {0, 184, 169},   // #00b8a9
            {31, 122, 224},  // #1f7ae0
            {108, 76, 230},  // #6c4ce6
            {138, 79, 255},  // #8a4fff
            {24, 201, 176},  // #18c9b0
        };
        auto paletteAt = [&](double pos) -> RgbColor {
            double w = wrap01(pos) * (double)palette.size();
            size_t idx = (size_t)std::floor(w) % palette.size();
            size_t nxt = (idx + 1) % palette.size();
            double t = w - std::floor(w);
            double f = t * t * (3.0 - 2.0 * t);
            const RgbColor& a = palette[idx];
            const RgbColor& b = palette[nxt];
            return {(uint8_t)std::lround(a.r + (b.r - a.r) * f),
                    (uint8_t)std::lround(a.g + (b.g - a.g) * f),
                    (uint8_t)std::lround(a.b + (b.b - a.b) * f)};
        };
        for (int i = 0; i < leds; ++i) {
            double x = leds > 1 ? (double)i / (double)(leds - 1) : 0.0;
            double driftA = 0.5 + 0.5 * std::sin(2 * kPi * (1.25 * x - 0.35 * phase));
            double driftB = 0.5 + 0.5 * std::sin(2 * kPi * (2.1 * x + 0.22 * phase) + 1.4);
            double pos = 0.65 * driftA + 0.35 * driftB;
            double swell = 0.62 + 0.38 * (0.5 + 0.5 * std::sin(2 * kPi * (0.9 * x + 0.28 * phase)));
            frame.push_back(finish(paletteAt(pos), swell));
        }
    } else if (e == "meteor-rain") {
        // Deep base colour with a single smooth travelling wave
        // and fading tail repeating in one consistent direction.
        const RgbColor baseCol{6, 13, 36};      // #060d24
        const RgbColor trailCol{58, 200, 255};  // #3ac8ff
        const RgbColor crestCol{232, 249, 255}; // #e8f9ff
        const double tail = 0.58;
        for (int i = 0; i < leds; ++i) {
            double x = leds > 1 ? (double)i / (double)(leds - 1) : 0.0;
            double behind = wrap01(phase * 1.15 - x);
            double wave = behind <= tail
                              ? std::pow(1.0 - behind / tail, 2.4)
                              : 0.0;
            double crest = 0.0;
            if (behind <= 0.09) {
                double t = clamp01(1.0 - behind / 0.09);
                crest = t * t * (3.0 - 2.0 * t);
            }
            double r = baseCol.r + (trailCol.r - baseCol.r) * wave +
                       (crestCol.r - trailCol.r) * crest * 0.85;
            double g = baseCol.g + (trailCol.g - baseCol.g) * wave +
                       (crestCol.g - trailCol.g) * crest * 0.85;
            double b = baseCol.b + (trailCol.b - baseCol.b) * wave +
                       (crestCol.b - trailCol.b) * crest * 0.85;
            RgbColor c{(uint8_t)std::lround(std::clamp(r, 0.0, 255.0)),
                       (uint8_t)std::lround(std::clamp(g, 0.0, 255.0)),
                       (uint8_t)std::lround(std::clamp(b, 0.0, 255.0))};
            frame.push_back(finish(c, 1.0));
        }
    } else if (e == "ocean-pulse") {
        // Blue and turquoise slowly breathing with a gentle
        // spatial colour shift.
        static const std::vector<RgbColor> palette = {
            {4, 74, 156},    // #044a9c
            {8, 126, 196},   // #087ec4
            {13, 184, 201},  // #0db8c9
            {42, 214, 192},  // #2ad6c0
        };
        auto paletteAt = [&](double pos) -> RgbColor {
            double w = clamp01(pos) * (double)palette.size();
            size_t idx = (size_t)std::floor(w) % palette.size();
            size_t nxt = (idx + 1) % palette.size();
            double t = w - std::floor(w);
            double f = t * t * (3.0 - 2.0 * t);
            const RgbColor& a = palette[idx];
            const RgbColor& b = palette[nxt];
            return {(uint8_t)std::lround(a.r + (b.r - a.r) * f),
                    (uint8_t)std::lround(a.g + (b.g - a.g) * f),
                    (uint8_t)std::lround(a.b + (b.b - a.b) * f)};
        };
        double breath = 0.5 - 0.5 * std::cos(2 * kPi * (phase * 0.65));
        double intensity = 0.28 + 0.72 * breath;
        for (int i = 0; i < leds; ++i) {
            double x = leds > 1 ? (double)i / (double)(leds - 1) : 0.0;
            double pos = clamp01(0.5 + 0.42 * (breath - 0.5) * 2.0 +
                                 0.08 * std::sin(2 * kPi * (x - 0.25 * phase)));
            frame.push_back(finish(paletteAt(pos), intensity));
        }
    } else if (e == "aurora") {
        // Matches Models/ColourEngine.cs GeneratedColour(EffectId.Aurora)
        static const std::vector<RgbColor> palette = {
            {6, 59, 63},     // #063b3f
            {10, 122, 92},   // #0a7a5c
            {25, 214, 143},  // #19d68f
            {18, 181, 201},  // #12b5c9
            {91, 79, 214},   // #5b4fd6
            {138, 63, 252},  // #8a3ffc
        };
        auto paletteAt = [&](double pos) -> RgbColor {
            double w = wrap01(pos) * (double)palette.size();
            size_t idx = (size_t)std::floor(w) % palette.size();
            size_t nxt = (idx + 1) % palette.size();
            double t = w - std::floor(w);
            double f = t * t * (3.0 - 2.0 * t);
            const RgbColor& a = palette[idx];
            const RgbColor& b = palette[nxt];
            return {(uint8_t)std::lround(a.r + (b.r - a.r) * f),
                    (uint8_t)std::lround(a.g + (b.g - a.g) * f),
                    (uint8_t)std::lround(a.b + (b.b - a.b) * f)};
        };
        const double p = phase * 0.7;
        for (int i = 0; i < leds; ++i) {
            double x = leds > 1 ? (double)i / (double)(leds - 1) : 0.0;
            double bend = 0.22 * std::sin(2 * kPi * (x + 0.35 * p));
            double curtain = 0.5 + 0.5 * std::sin(2 * kPi * (2.0 * x - p + bend));
            double shimmer = 0.5 + 0.5 * std::sin(2 * kPi * (5.0 * x + 1.6 * p) + 1.1);
            double pos = 0.12 + 0.76 * curtain;
            double intensity = 0.3 + 0.7 * std::pow(curtain, 1.5) * (0.8 + 0.2 * shimmer);
            frame.push_back(finish(paletteAt(pos), intensity));
        }
    } else if (e == "plasma") {
        // Matches Models/ColourEngine.cs GeneratedColour(EffectId.Plasma)
        static const std::vector<RgbColor> palette = {
            {43, 10, 74},    // #2b0a4a
            {106, 31, 208},  // #6a1fd0
            {31, 111, 224},  // #1f6fe0
            {18, 200, 216},  // #12c8d8
            {255, 79, 163},  // #ff4fa3
            {255, 138, 61},  // #ff8a3d
        };
        auto paletteAt = [&](double pos) -> RgbColor {
            double w = wrap01(pos) * (double)palette.size();
            size_t idx = (size_t)std::floor(w) % palette.size();
            size_t nxt = (idx + 1) % palette.size();
            double t = w - std::floor(w);
            double f = t * t * (3.0 - 2.0 * t);
            const RgbColor& a = palette[idx];
            const RgbColor& b = palette[nxt];
            return {(uint8_t)std::lround(a.r + (b.r - a.r) * f),
                    (uint8_t)std::lround(a.g + (b.g - a.g) * f),
                    (uint8_t)std::lround(a.b + (b.b - a.b) * f)};
        };
        const double p = phase * 0.28;
        for (int i = 0; i < leds; ++i) {
            double x = leds > 1 ? (double)i / (double)(leds - 1) : 0.0;
            double s = (std::sin(2 * kPi * (3.0 * x + p)) +
                        std::sin(2 * kPi * (2.0 * x - 1.7 * p) + 1.3) +
                        std::sin(2 * kPi * (5.0 * x + 0.6 * p) + 4.1)) / 3.0;
            double pos = 0.5 + 0.5 * s;
            double intensity = 0.55 + 0.45 * pos;
            frame.push_back(finish(paletteAt(pos), intensity));
        }
    } else if (e == "fire") {
        // Matches Models/ColourEngine.cs GeneratedColour(EffectId.Fire)
        static const std::vector<RgbColor> palette = {
            {13, 2, 0},      // #0d0200
            {77, 10, 0},     // #4d0a00
            {168, 30, 0},    // #a81e00
            {232, 93, 4},    // #e85d04
            {250, 163, 7},   // #faa307
            {255, 232, 163}, // #ffe8a3
        };
        auto paletteAt = [&](double pos) -> RgbColor {
            double w = wrap01(pos) * (double)palette.size();
            size_t idx = (size_t)std::floor(w) % palette.size();
            size_t nxt = (idx + 1) % palette.size();
            double t = w - std::floor(w);
            double f = t * t * (3.0 - 2.0 * t);
            const RgbColor& a = palette[idx];
            const RgbColor& b = palette[nxt];
            return {(uint8_t)std::lround(a.r + (b.r - a.r) * f),
                    (uint8_t)std::lround(a.g + (b.g - a.g) * f),
                    (uint8_t)std::lround(a.b + (b.b - a.b) * f)};
        };
        const double p = phase * 0.16;
        for (int i = 0; i < leds; ++i) {
            double x = leds > 1 ? (double)i / (double)(leds - 1) : 0.0;
            double heat = clamp01(
                0.5 + 0.5 * (0.55 * std::sin(2 * kPi * (2.0 * x - 1.5 * p)) +
                             0.3 * std::sin(2 * kPi * (5.0 * x - 2.6 * p) + 1.7) +
                             0.15 * std::sin(2 * kPi * (9.0 * x - 4.2 * p) + 4.0)));
            frame.push_back(finish(paletteAt(std::pow(heat, 1.4)), 1.0));
        }
    } else if (e == "ocean") {
        // Matches Models/ColourEngine.cs GeneratedColour(EffectId.Ocean)
        static const std::vector<RgbColor> palette = {
            {2, 26, 58},     // #021a3a
            {4, 58, 122},    // #043a7a
            {7, 104, 159},   // #07689f
            {10, 166, 194},  // #0aa6c2
            {63, 217, 192},  // #3fd9c0
            {184, 241, 228}, // #b8f1e4
        };
        auto paletteAt = [&](double pos) -> RgbColor {
            double w = wrap01(pos) * (double)palette.size();
            size_t idx = (size_t)std::floor(w) % palette.size();
            size_t nxt = (idx + 1) % palette.size();
            double t = w - std::floor(w);
            double f = t * t * (3.0 - 2.0 * t);
            const RgbColor& a = palette[idx];
            const RgbColor& b = palette[nxt];
            return {(uint8_t)std::lround(a.r + (b.r - a.r) * f),
                    (uint8_t)std::lround(a.g + (b.g - a.g) * f),
                    (uint8_t)std::lround(a.b + (b.b - a.b) * f)};
        };
        const double p = phase * 0.5;
        for (int i = 0; i < leds; ++i) {
            double x = leds > 1 ? (double)i / (double)(leds - 1) : 0.0;
            double swell = 0.5 + 0.5 * std::sin(2 * kPi * (1.5 * x - 0.8 * p));
            double chop = 0.5 + 0.5 * std::sin(2 * kPi * (4.0 * x + 1.3 * p) + 2.2);
            double pos = clamp01(0.08 + 0.62 * swell + 0.3 * swell * chop);
            double intensity = 0.45 + 0.55 * swell;
            frame.push_back(finish(paletteAt(pos), intensity));
        }
    } else if (e == "nebula") {
        static const std::vector<RgbColor> palette = {
            {42, 16, 82},    // #2a1052
            {109, 40, 217},  // #6d28d9
            {168, 85, 247},  // #a855f7
            {236, 72, 153},  // #ec4899
            {244, 114, 182}, // #f472b6
            {91, 33, 182},   // #5b21b6
        };
        auto paletteAt = [&](double pos) -> RgbColor {
            double w = wrap01(pos) * (double)palette.size();
            size_t idx = (size_t)std::floor(w) % palette.size();
            size_t nxt = (idx + 1) % palette.size();
            double t = w - std::floor(w);
            double f = t * t * (3.0 - 2.0 * t);
            const RgbColor& a = palette[idx];
            const RgbColor& b = palette[nxt];
            return {(uint8_t)std::lround(a.r + (b.r - a.r) * f),
                    (uint8_t)std::lround(a.g + (b.g - a.g) * f),
                    (uint8_t)std::lround(a.b + (b.b - a.b) * f)};
        };
        for (int i = 0; i < leds; ++i) {
            double x = leds > 1 ? (double)i / (double)(leds - 1) : 0.0;
            double driftA = 0.5 + 0.5 * std::sin(2 * kPi * (1.1 * x - 0.28 * phase));
            double driftB = 0.5 + 0.5 * std::sin(2 * kPi * (1.9 * x + 0.2 * phase) + 2.1);
            double pos = 0.6 * driftA + 0.4 * driftB;
            double cloud = 0.48 + 0.52 * (0.5 + 0.5 * std::sin(2 * kPi * (0.85 * x + 0.22 * phase) + 0.7));
            frame.push_back(finish(paletteAt(pos), cloud));
        }
    } else if (e == "comet-tail") {
        const RgbColor baseCol{8, 10, 24};      // #080a18
        const RgbColor midCol{124, 58, 237};    // #7c3aed
        const RgbColor headCol{240, 249, 255};  // #f0f9ff
        const double tail = 0.62;
        for (int i = 0; i < leds; ++i) {
            double x = leds > 1 ? (double)i / (double)(leds - 1) : 0.0;
            double behind = wrap01(phase * 1.05 - x);
            double wave = behind <= tail ? std::pow(1.0 - behind / tail, 2.2) : 0.0;
            double crest = 0.0;
            if (behind <= 0.10) {
                double t = clamp01(1.0 - behind / 0.10);
                crest = t * t * (3.0 - 2.0 * t);
            }
            double r = baseCol.r + (midCol.r - baseCol.r) * wave +
                       (headCol.r - midCol.r) * crest * 0.9;
            double g = baseCol.g + (midCol.g - baseCol.g) * wave +
                       (headCol.g - midCol.g) * crest * 0.9;
            double b = baseCol.b + (midCol.b - baseCol.b) * wave +
                       (headCol.b - midCol.b) * crest * 0.9;
            RgbColor c{(uint8_t)std::lround(std::clamp(r, 0.0, 255.0)),
                       (uint8_t)std::lround(std::clamp(g, 0.0, 255.0)),
                       (uint8_t)std::lround(std::clamp(b, 0.0, 255.0))};
            frame.push_back(finish(c, 1.0));
        }
    } else if (e == "ember-glow") {
        static const std::vector<RgbColor> palette = {
            {26, 4, 0},      // #1a0400
            {92, 16, 0},     // #5c1000
            {166, 36, 0},    // #a62400
            {224, 72, 0},    // #e04800
            {255, 122, 26},  // #ff7a1a
            {255, 179, 71},  // #ffb347
        };
        auto paletteAt = [&](double pos) -> RgbColor {
            double w = wrap01(pos) * (double)palette.size();
            size_t idx = (size_t)std::floor(w) % palette.size();
            size_t nxt = (idx + 1) % palette.size();
            double t = w - std::floor(w);
            double f = t * t * (3.0 - 2.0 * t);
            const RgbColor& a = palette[idx];
            const RgbColor& b = palette[nxt];
            return {(uint8_t)std::lround(a.r + (b.r - a.r) * f),
                    (uint8_t)std::lround(a.g + (b.g - a.g) * f),
                    (uint8_t)std::lround(a.b + (b.b - a.b) * f)};
        };
        const double p = phase * 0.45;
        const double pulse = 0.45 + 0.55 * (0.5 - 0.5 * std::cos(2 * kPi * p));
        const double intensity = 0.42 + 0.58 * pulse;
        for (int i = 0; i < leds; ++i) {
            double x = leds > 1 ? (double)i / (double)(leds - 1) : 0.0;
            double glow = 0.5 + 0.5 * std::sin(2 * kPi * (0.8 * x - 0.6 * p));
            double pos = clamp01(0.25 + 0.55 * glow + 0.2 * pulse);
            frame.push_back(finish(paletteAt(pos), intensity));
        }
    } else if (e == "crystal-rain") {
        const RgbColor baseCol{6, 17, 38};      // #061126
        const RgbColor dropCol{125, 211, 252};  // #7dd3fc
        const RgbColor iceCol{224, 247, 255};   // #e0f7ff
        const double tail = 0.36;
        for (int i = 0; i < leds; ++i) {
            double x = leds > 1 ? (double)i / (double)(leds - 1) : 0.0;
            double b1 = wrap01(phase * 1.1 - x);
            double b2 = wrap01(phase * 1.1 - x + 0.5);
            double d1 = b1 <= tail ? std::pow(1.0 - b1 / tail, 2.6) : 0.0;
            double d2 = b2 <= tail ? std::pow(1.0 - b2 / tail, 2.6) : 0.0;
            double drop = std::max(d1, d2 * 0.82);
            double i1 = 0.0, i2 = 0.0;
            if (b1 <= 0.08) {
                double t = clamp01(1.0 - b1 / 0.08);
                i1 = t * t * (3.0 - 2.0 * t);
            }
            if (b2 <= 0.08) {
                double t = clamp01(1.0 - b2 / 0.08);
                i2 = t * t * (3.0 - 2.0 * t) * 0.75;
            }
            double ice = std::max(i1, i2);
            double r = baseCol.r + (dropCol.r - baseCol.r) * drop +
                       (iceCol.r - dropCol.r) * ice * 0.85;
            double g = baseCol.g + (dropCol.g - baseCol.g) * drop +
                       (iceCol.g - dropCol.g) * ice * 0.85;
            double b = baseCol.b + (dropCol.b - baseCol.b) * drop +
                       (iceCol.b - dropCol.b) * ice * 0.85;
            RgbColor c{(uint8_t)std::lround(std::clamp(r, 0.0, 255.0)),
                       (uint8_t)std::lround(std::clamp(g, 0.0, 255.0)),
                       (uint8_t)std::lround(std::clamp(b, 0.0, 255.0))};
            frame.push_back(finish(c, 1.0));
        }
    } else if (e == "solar-flare") {
        static const std::vector<RgbColor> palette = {
            {46, 10, 0},     // #2e0a00
            {143, 37, 0},    // #8f2500
            {230, 81, 0},    // #e65100
            {255, 145, 0},   // #ff9100
            {255, 214, 0},   // #ffd600
            {255, 245, 157}, // #fff59d
        };
        auto paletteAt = [&](double pos) -> RgbColor {
            double w = wrap01(pos) * (double)palette.size();
            size_t idx = (size_t)std::floor(w) % palette.size();
            size_t nxt = (idx + 1) % palette.size();
            double t = w - std::floor(w);
            double f = t * t * (3.0 - 2.0 * t);
            const RgbColor& a = palette[idx];
            const RgbColor& b = palette[nxt];
            return {(uint8_t)std::lround(a.r + (b.r - a.r) * f),
                    (uint8_t)std::lround(a.g + (b.g - a.g) * f),
                    (uint8_t)std::lround(a.b + (b.b - a.b) * f)};
        };
        for (int i = 0; i < leds; ++i) {
            double x = leds > 1 ? (double)i / (double)(leds - 1) : 0.0;
            double wave = 0.5 + 0.5 * std::sin(2 * kPi * (1.2 * x - 0.75 * phase));
            double ridge = std::pow(wave, 1.35);
            double pos = clamp01(0.1 + 0.9 * ridge);
            double intensity = 0.45 + 0.55 * ridge;
            frame.push_back(finish(paletteAt(pos), intensity));
        }
    } else if (e == "forest-mist") {
        static const std::vector<RgbColor> palette = {
            {6, 31, 20},     // #061f14
            {13, 74, 46},    // #0d4a2e
            {26, 127, 76},   // #1a7f4c
            {61, 184, 118},  // #3db876
            {122, 224, 160}, // #7ae0a0
            {37, 111, 73},   // #256f49
        };
        auto paletteAt = [&](double pos) -> RgbColor {
            double w = wrap01(pos) * (double)palette.size();
            size_t idx = (size_t)std::floor(w) % palette.size();
            size_t nxt = (idx + 1) % palette.size();
            double t = w - std::floor(w);
            double f = t * t * (3.0 - 2.0 * t);
            const RgbColor& a = palette[idx];
            const RgbColor& b = palette[nxt];
            return {(uint8_t)std::lround(a.r + (b.r - a.r) * f),
                    (uint8_t)std::lround(a.g + (b.g - a.g) * f),
                    (uint8_t)std::lround(a.b + (b.b - a.b) * f)};
        };
        const double p = phase * 0.35;
        for (int i = 0; i < leds; ++i) {
            double x = leds > 1 ? (double)i / (double)(leds - 1) : 0.0;
            double m1 = 0.5 + 0.5 * std::sin(2 * kPi * (1.15 * x - 0.5 * p));
            double m2 = 0.5 + 0.5 * std::sin(2 * kPi * (2.3 * x + 0.3 * p) + 1.8);
            double pos = 0.65 * m1 + 0.35 * m2;
            double intensity = 0.4 + 0.6 * (0.55 + 0.45 * m1);
            frame.push_back(finish(paletteAt(pos), intensity));
        }
    } else if (e == "velvet-night") {
        static const std::vector<RgbColor> palette = {
            {7, 6, 26},      // #07061a
            {20, 16, 66},    // #141042
            {42, 29, 110},   // #2a1d6e
            {69, 44, 158},   // #452c9e
            {30, 58, 138},   // #1e3a8a
            {49, 46, 129},   // #312e81
        };
        auto paletteAt = [&](double pos) -> RgbColor {
            double w = wrap01(pos) * (double)palette.size();
            size_t idx = (size_t)std::floor(w) % palette.size();
            size_t nxt = (idx + 1) % palette.size();
            double t = w - std::floor(w);
            double f = t * t * (3.0 - 2.0 * t);
            const RgbColor& a = palette[idx];
            const RgbColor& b = palette[nxt];
            return {(uint8_t)std::lround(a.r + (b.r - a.r) * f),
                    (uint8_t)std::lround(a.g + (b.g - a.g) * f),
                    (uint8_t)std::lround(a.b + (b.b - a.b) * f)};
        };
        const double p = phase * 0.25;
        for (int i = 0; i < leds; ++i) {
            double x = leds > 1 ? (double)i / (double)(leds - 1) : 0.0;
            double drift = 0.5 + 0.5 * std::sin(2 * kPi * (0.9 * x + 0.4 * p));
            double shimmer = 0.5 + 0.5 * std::cos(2 * kPi * (1.7 * x - 0.3 * p) + 1.2);
            double pos = 0.7 * drift + 0.3 * shimmer;
            double intensity = 0.38 + 0.42 * drift;
            frame.push_back(finish(paletteAt(pos), intensity));
        }
    } else if (e == "breathing") {
        double envelope =
            0.5 - 0.5 * std::cos(2 * kPi * phase);
        frame.assign((size_t)leds, finish(base, envelope));
    } else if (e == "flashing") {
        double envelope = phase < 0.5 ? 1.0 : 0.0;
        frame.assign((size_t)leds, finish(base, envelope));
    } else if (e == "red-pulse") {
        double envelope =
            0.1 + 0.9 * (0.5 - 0.5 * std::cos(2 * kPi * phase));
        RgbColor red = adjustSaturationIllumination(
            {255, 0, 0}, settings.saturation, settings.illumination);
        frame.assign((size_t)leds, finish(red, envelope));
    } else if (e == "random-flicker") {
        int64_t bucket = (int64_t)std::floor(phase * 24.0);
        for (int i = 0; i < leds; ++i) {
            double v = flickerValue(i, bucket);
            double hue = flickerValue(i + 1000, bucket) * 360.0;
            frame.push_back(spectrum(hue, v > 0.55 ? v : 0.05));
        }
    } else if (e == "custom-rainbow") {
        // User gradient scrolling continuously around the strip
        // (wrap ramp, tiled per fan like rainbow).
        if (settings.customStops.size() < 2 ||
            settings.customStops.size() > 8) {
            frame.clear();
            return;
        }
        for (int i = 0; i < leds; ++i) {
            double pos = phase + (i % tile) / (double)tile;
            RgbColor c = gradientColourAt(settings.customStops, pos,
                                          /*wrap=*/true);
            c = adjustSaturationIllumination(c, settings.saturation,
                                             settings.illumination);
            frame.push_back(finish(c, 1.0));
        }
    } else if (e == "gradient" || e == "per-led") {
        // Gradient: user stops scroll across the whole strip (not
        // tiled per fan, slower spatial rate than custom-rainbow).
        // Per-LED: the same stops mapped statically per LED, no
        // motion, exact per-LED colours from the gradient.
        if (settings.customStops.size() < 2 ||
            settings.customStops.size() > 8) {
            frame.clear();
            return;
        }
        for (int i = 0; i < leds; ++i) {
            double pos = e == "per-led"
                             ? (leds == 1 ? 0.0
                                          : i / (double)(leds - 1))
                             : phase * 0.5 + i / (double)leds;
            RgbColor c = gradientColourAt(settings.customStops, pos,
                                          /*wrap=*/e == "gradient");
            c = adjustSaturationIllumination(c, settings.saturation,
                                             settings.illumination);
            frame.push_back(finish(c, 1.0));
        }
    } else if (e == "multi-colour") {
        // Chosen colours flow around the strip (tiled per fan) as
        // soft blocks: each colour holds solid for most of its
        // block, then blends smoothly into the next over the last
        // ~55% of the block. The old renderer stepped hard block
        // boundaries LED by LED, which looked jumpy/ajeeb; the
        // preview now uses the same soft-block shape.
        if (settings.customStops.size() < 2 ||
            settings.customStops.size() > 8) {
            frame.clear();
            return;
        }
        int stops = (int)settings.customStops.size();
        for (int i = 0; i < leds; ++i) {
            double u = std::fmod(
                (i % tile) / (double)tile * stops + phase * stops,
                (double)stops);
            if (u < 0) u += stops;
            int index = std::min(stops - 1, (int)std::floor(u));
            double frac = u - index;
            RgbColor c = settings.customStops[(size_t)index];
            if (frac > 0.45) {
                double t = (frac - 0.45) / 0.55;
                t = t * t * (3.0 - 2.0 * t);  // smoothstep
                RgbColor next =
                    settings.customStops[(size_t)((index + 1) % stops)];
                c = {(uint8_t)std::lround(c.r + (next.r - c.r) * t),
                     (uint8_t)std::lround(c.g + (next.g - c.g) * t),
                     (uint8_t)std::lround(c.b + (next.b - c.b) * t)};
            }
            frame.push_back(finish(c, 1.0));
        }
    } else {
        frame.clear(); return;  // no renderer: caller must not stream this effect
    }
    (void)baseHsv;
}

std::vector<RgbColor> renderStreamFrame(const EffectSettings& settings,
                                        const StreamChannel& channel,
                                        double phaseCycles) {
    std::vector<RgbColor> frame;
    renderStreamFrameInto(settings, channel, phaseCycles, frame);
    return frame;
}

// --- FramePacer -------------------------------------------------------------

double FramePacer::intervalMs() const {
    if (!haveSample_) return kTargetIntervalMs;
    // 15% headroom plus 1 ms for render/scheduling slop, so the
    // deadline is normally reachable and intervals stay even.
    double needed = writeEmaMs_ * 1.15 + 1.0;
    return std::clamp(needed, kTargetIntervalMs, kMaxIntervalMs);
}

double FramePacer::nextDeadlineMs(double scheduledMs,
                                  double frameStartMs,
                                  double frameFinishMs) {
    double cost = frameFinishMs - frameStartMs;
    if (std::isfinite(cost) && cost >= 0.0) {
        // First sample seeds the average directly so pacing adapts
        // from the second frame, not after a long warm-up.
        writeEmaMs_ = haveSample_ ? writeEmaMs_ + 0.2 * (cost - writeEmaMs_)
                                  : cost;
        haveSample_ = true;
    }
    double deadline = scheduledMs + intervalMs();
    // Overrun: do not fire immediately (back-to-back burst, then a
    // long wait -- visible judder) and do not try to catch up the
    // missed schedule. Re-anchor just after this frame finished;
    // phase comes from elapsed time, so motion speed stays exact
    // and only the frame rate settles to what the wire sustains.
    if (deadline <= frameFinishMs) deadline = frameFinishMs + kMinGapMs;
    return deadline;
}

// --- CommandQueue -----------------------------------------------------------

QueuePushResult CommandQueue::push(QueuedCommand command) {
    // Oversized payloads are refused, never stored (see
    // kMaxQueuedPayloadBytes). The dedupe key normally embeds the
    // same request line, so it is bounded by the same cap.
    if (command.payload.size() > kMaxQueuedPayloadBytes ||
        command.dedupeKey.size() > kMaxQueuedPayloadBytes + 1024)
        return QueuePushResult::Full;
    if (!command.dedupeKey.empty() && !command.important) {
        for (const auto& queued : queue_) {
            if (queued.dedupeKey == command.dedupeKey &&
                !queued.cancelled->load())
                return QueuePushResult::Deduped;
        }
    }
    // Capacity counts live commands. Cancelled entries still owe
    // their client a FIFO answer, so they stay queued, but they no
    // longer block new work; total storage is hard-bounded at twice
    // the capacity so repeated cancel/evict cycles cannot grow the
    // queue without limit while the executor is stalled.
    size_t live = 0;
    for (const auto& queued : queue_)
        if (!queued.cancelled->load()) ++live;
    if (live < capacity_ && queue_.size() < capacity_ * 2) {
        queue_.push_back(std::move(command));
        return QueuePushResult::Accepted;
    }
    if (command.important && queue_.size() < capacity_ * 2) {
        // Important commands are never dropped while any evictable
        // command exists: evict the oldest non-important command
        // (marked cancelled so its client gets an honest answer in
        // FIFO order) to make room.
        for (auto& queued : queue_) {
            if (!queued.important && !queued.cancelled->load()) {
                queued.cancelled->store(true);
                queue_.push_back(std::move(command));
                return QueuePushResult::ReplacedOldest;
            }
        }
    }
    return QueuePushResult::Full;
}

std::optional<QueuedCommand> CommandQueue::pop() {
    if (queue_.empty()) return std::nullopt;
    QueuedCommand out = std::move(queue_.front());
    queue_.pop_front();
    return out;
}

std::optional<QueuedCommand> CommandQueue::peek() const {
    if (queue_.empty()) return std::nullopt;
    return queue_.front();
}

bool CommandQueue::hasNewerCoalescible(const std::string& kind,
                                       uint64_t id) const {
    for (const auto& queued : queue_) {
        if (queued.coalescible && queued.kind == kind &&
            queued.id > id && !queued.cancelled->load())
            return true;
    }
    return false;
}

int CommandQueue::cancel(uint64_t id) {
    int count = 0;
    for (auto& queued : queue_) {
        if (queued.id == id && !queued.cancelled->load()) {
            queued.cancelled->store(true);
            ++count;
        }
    }
    return count;
}

int CommandQueue::cancelKind(const std::string& kind) {
    int count = 0;
    for (auto& queued : queue_) {
        if (queued.kind == kind && !queued.important &&
            !queued.cancelled->load()) {
            queued.cancelled->store(true);
            ++count;
        }
    }
    return count;
}

std::vector<QueuedCommand> CommandQueue::takeExpired(
    int64_t nowMs, int64_t timeoutMs) {
    // Only the front of the queue expires: removing a command from
    // the middle would answer it out of order and desync a client
    // that matches responses FIFO. An important command at the front
    // blocks expiry behind it until it runs -- it is never dropped.
    std::vector<QueuedCommand> expired;
    while (!queue_.empty() && !queue_.front().important &&
           nowMs - queue_.front().enqueuedMs > timeoutMs) {
        expired.push_back(std::move(queue_.front()));
        queue_.pop_front();
    }
    return expired;
}

}  // namespace urgb
