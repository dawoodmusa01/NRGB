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
    return e == "comet" || e == "gradient" || e == "color-cycle";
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
    int sat = std::clamp(saturation, 0, 100);
    int illum = std::clamp(illumination, 0, 100);
    if (sat == 100 && illum == 50) return color;  // exact identity
    HslColor hsl = rgbToHsl(color);
    hsl.s = clamp01(hsl.s * (sat / 100.0));
    if (illum < 50) {
        hsl.l = clamp01(hsl.l * (illum / 50.0));
    } else if (illum > 50) {
        double t = (illum - 50) / 50.0;
        hsl.l = clamp01(hsl.l + (1.0 - hsl.l) * t);
    }
    return hslToRgb(hsl);
}

RgbColor applyRendererGain(RgbColor color) {
    return {color.r,
            (uint8_t)std::lround(color.g * 0.96),
            (uint8_t)std::lround(color.b * 0.94)};
}

const std::vector<CalibratedSwatch>& calibratedSwatches() {
    static const std::vector<CalibratedSwatch> swatches = {
        {"Red", "#ff0000", {255, 0, 0}},
        {"Orange", "#ff7a00", {255, 122, 0}},
        {"Yellow", "#ffd400", {255, 212, 0}},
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
        // as soon as the user asks for a speed/saturation/illumination
        // the firmware packet cannot carry.
        return settings.speed != 50 || settings.saturation != 100 ||
               settings.illumination != 50;
    }
    return false;
}

std::vector<RgbColor> renderStreamFrame(const EffectSettings& settings,
                                        const StreamChannel& channel,
                                        double phaseCycles) {
    const int leds = channel.ledCount;
    if (leds < 1 || leds > 255) return {};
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
    const double phase = wrap01(phase4);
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
        double v = clamp01(envelope) * brightness;
        RgbColor scaled{(uint8_t)std::lround(c.r * v),
                        (uint8_t)std::lround(c.g * v),
                        (uint8_t)std::lround(c.b * v)};
        return applyRendererGain(scaled);
    };
    // Spectrum colour at a hue, with saturation/illumination applied
    // in HSV terms: saturation scales colourfulness, illumination
    // moves value piecewise around the identity at 50 (value 1).
    // Saturation/value depend only on the settings, so they are
    // computed once per frame, not once per LED.
    const double spectrumSat = [&] {
        double sat = std::clamp(settings.saturation, 0, 100) / 100.0;
        double illum = std::clamp(settings.illumination, 0, 100);
        // Above 50, lift toward white by dropping saturation.
        if (illum > 50) sat *= 1.0 - ((illum - 50) / 50.0) * 0.85;
        return clamp01(sat);
    }();
    const double spectrumValue = [&] {
        double illum = std::clamp(settings.illumination, 0, 100);
        return clamp01(illum <= 50 ? illum / 50.0
                                   : 1.0);  // already at full value
    }();
    auto spectrum = [&](double hue, double envelope) {
        RgbColor c = hsvToRgb({wrapHue(hue), spectrumSat,
                               spectrumValue});
        return finish(c, envelope);
    };

    std::vector<RgbColor> frame;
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
        EffectSettings adjusted = settings;
        adjusted.saturation =
            (int)std::lround(settings.saturation * swell);
        double sat = std::clamp(adjusted.saturation, 0, 100) / 100.0;
        double illum = std::clamp(settings.illumination, 0, 100);
        double value = illum <= 50 ? illum / 50.0 : 1.0;
        if (illum > 50) sat *= 1.0 - ((illum - 50) / 50.0) * 0.85;
        RgbColor c = hsvToRgb({phase * 360.0, clamp01(sat),
                               clamp01(value)});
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
                double t = 1.0 - behind / 1.5;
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
    } else if (e == "breathing") {
        double envelope =
            0.08 + 0.92 * (0.5 - 0.5 * std::cos(2 * kPi * phase));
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
            settings.customStops.size() > 8)
            return {};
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
            settings.customStops.size() > 8)
            return {};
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
        // Distinct from custom-rainbow: solid colour blocks (one
        // block per stop, tiled per fan) whose boundaries step
        // around the strip instead of a smooth gradient flow.
        if (settings.customStops.size() < 2 ||
            settings.customStops.size() > 8)
            return {};
        int stops = (int)settings.customStops.size();
        double shift = phase * tile;
        for (int i = 0; i < leds; ++i) {
            double pos = std::fmod(i % tile + shift, (double)tile);
            int index = std::min(stops - 1,
                                 (int)(pos / tile * stops));
            RgbColor c = adjustSaturationIllumination(
                settings.customStops[(size_t)index],
                settings.saturation, settings.illumination);
            frame.push_back(finish(c, 1.0));
        }
    } else {
        return {};  // no renderer: caller must not stream this effect
    }
    (void)baseHsv;
    return frame;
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
