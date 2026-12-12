#include "urgb/effects_engine.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace urgb {
namespace {

constexpr double kPi = 3.14159265358979323846;

double clamp01(double v) {
    return std::isfinite(v) ? std::clamp(v, 0.0, 1.0) : 0.0;
}
double frac(double v) {
    if (!std::isfinite(v)) return 0.0;
    return v - std::floor(v);
}
uint8_t toByte(double v) {
    if (!std::isfinite(v)) return 0;
    return (uint8_t)std::lround(std::clamp(v, 0.0, 255.0));
}

// speed 0..100 -> cycles/sec. 0 = ruka hua, 50 = 0.5, 100 = 2.
double cyclesPerSec(int speed) {
    double s = std::clamp(speed, 0, 100) / 100.0;
    return s * s * 2.0;
}

RgbColor sampleSequence(const std::vector<RgbColor>& colors, double t, bool cyclic) {
    if (colors.empty()) return {255, 255, 255};
    if (colors.size() == 1) return colors[0];
    double pos = cyclic ? frac(t) * (double)colors.size()
                        : clamp01(t) * (double)(colors.size() - 1);
    size_t i = (size_t)std::floor(pos);
    double f = pos - (double)i;
    size_t j = cyclic ? (i + 1) % colors.size()
                      : std::min(i + 1, colors.size() - 1);
    return lerpColor(colors[i % colors.size()], colors[j], f);
}

} // namespace

const std::vector<EffectDescriptor>& effectDescriptors() {
    static const std::vector<EffectDescriptor> d = {
        {EffectKind::Static, "static", true, false, false, "Ek rang, musalsal"},
        {EffectKind::Rainbow, "rainbow", true, false, false, "Hue ghoomta hua"},
        {EffectKind::Breathing, "breathing", true, false, true, "Dheere roshni barhti/ghatti"},
        {EffectKind::Wave, "wave", true, false, true, "Leher LEDs par chalti hai"},
        {EffectKind::ColorCycle, "color-cycle", true, false, true, "Rang sequence badalti hai"},
        {EffectKind::Gradient, "gradient", false, true, true, "Spatial gradient, scroll hota hai"},
        {EffectKind::Flash, "flash", true, false, true, "On/off barabar waqfa"},
        {EffectKind::Strobe, "strobe", true, false, true, "Tez chhoti chamak"},
        {EffectKind::Pulse, "pulse", true, false, true, "Tez ubhaar, dheere ghulna"},
        {EffectKind::Meteor, "meteor", false, true, true, "Sar + dum wali roshni chalti hai"},
        {EffectKind::Reactive, "reactive", false, true, true, "Trigger par chamak, phir decay"},
        {EffectKind::Temperature, "temperature", false, true, true, "Temperature se rang"},
        {EffectKind::Music, "music", false, true, true, "Audio level se VU roshni"},
        {EffectKind::Custom, "custom", false, true, false, "Keyframe sequence"},
        {EffectKind::Off, "off", true, false, false, "Roshni band"},
    };
    return d;
}

const EffectDescriptor* findEffectDescriptor(const std::string& name) {
    for (const auto& d : effectDescriptors())
        if (name == d.name) return &d;
    return nullptr;
}
bool effectKindFromName(const std::string& name, EffectKind& out) {
    const auto* d = findEffectDescriptor(name);
    if (!d) return false;
    out = d->kind;
    return true;
}
const char* toString(EffectKind kind) {
    for (const auto& d : effectDescriptors())
        if (d.kind == kind) return d.name;
    return "static";
}
bool directionFromString(const std::string& text, EffectDirection& out) {
    if (text == "forward") out = EffectDirection::Forward;
    else if (text == "reverse") out = EffectDirection::Reverse;
    else if (text == "alternate") out = EffectDirection::Alternate;
    else return false;
    return true;
}
const char* toString(EffectDirection d) {
    switch (d) {
        case EffectDirection::Forward: return "forward";
        case EffectDirection::Reverse: return "reverse";
        case EffectDirection::Alternate: return "alternate";
    }
    return "forward";
}

// --- Rang helpers ---
bool parseHexColorExt(const std::string& text, RgbColor& out) {
    std::string h = text;
    size_t hb = h.find_first_not_of(" \t");
    size_t he = h.find_last_not_of(" \t");
    if (hb == std::string::npos) return false;
    h = h.substr(hb, he - hb + 1);
    if (h.rfind("0x", 0) == 0 || h.rfind("0X", 0) == 0) h = h.substr(2);
    if (!h.empty() && h[0] == '#') h.erase(h.begin());
    for (char c : h) if (!std::isxdigit((unsigned char)c)) return false;
    auto nib = [](char c) {
        return c <= '9' ? c - '0' : (std::tolower((unsigned char)c) - 'a' + 10);
    };
    if (h.size() == 3) {
        out = {(uint8_t)(nib(h[0]) * 17), (uint8_t)(nib(h[1]) * 17),
               (uint8_t)(nib(h[2]) * 17)};
        return true;
    }
    if (h.size() != 6) return false;
    out = {(uint8_t)(nib(h[0]) * 16 + nib(h[1])),
           (uint8_t)(nib(h[2]) * 16 + nib(h[3])),
           (uint8_t)(nib(h[4]) * 16 + nib(h[5]))};
    return true;
}
std::string formatHexColor(RgbColor c, bool withHash) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%s%02X%02X%02X", withHash ? "#" : "",
                  c.r, c.g, c.b);
    return buf;
}
bool parseRgbColor(const std::string& text, RgbColor& out) {
    std::string s = text;
    size_t b = s.find_first_not_of(" \t");
    size_t e = s.find_last_not_of(" \t");
    if (b == std::string::npos) return false;
    s = s.substr(b, e - b + 1);
    // "rgb(...)" wrapper ho to poora text wohi ho; "foo(1,2,3)" ya
    // "rgb(1,2,3)extra" qabool nahi.
    if (s.rfind("rgb(", 0) == 0 || s.rfind("RGB(", 0) == 0) {
        if (s.back() != ')') return false;
        s = s.substr(4, s.size() - 5);
    } else if (s.find('(') != std::string::npos ||
               s.find(')') != std::string::npos) {
        return false;
    }
    int vals[3], count = 0;
    size_t pos = 0;
    while (pos <= s.size()) {
        size_t comma = s.find(',', pos);
        std::string part = s.substr(pos, comma == std::string::npos
                                             ? std::string::npos : comma - pos);
        size_t pb = part.find_first_not_of(" \t");
        size_t pe = part.find_last_not_of(" \t");
        if (pb == std::string::npos) return false;
        part = part.substr(pb, pe - pb + 1);
        if (part.size() > 3) return false;  // stoi overflow se pehle refuse
        for (char c : part) if (!std::isdigit((unsigned char)c)) return false;
        if (count >= 3) return false;
        vals[count] = std::stoi(part);
        if (vals[count] > 255) return false;
        ++count;
        if (comma == std::string::npos) break;
        pos = comma + 1;
    }
    if (count != 3) return false;
    out = {(uint8_t)vals[0], (uint8_t)vals[1], (uint8_t)vals[2]};
    return true;
}
std::string formatRgbColor(RgbColor c) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "rgb(%u,%u,%u)", c.r, c.g, c.b);
    return buf;
}
bool parseColor(const std::string& text, RgbColor& out) {
    if (text.find(',') != std::string::npos || text.find('(') != std::string::npos)
        return parseRgbColor(text, out);
    return parseHexColorExt(text, out);
}

RgbColor hsvToRgb(double hDeg, double s, double v) {
    if (!std::isfinite(hDeg)) hDeg = 0;
    hDeg = std::fmod(std::fmod(hDeg, 360.0) + 360.0, 360.0);
    s = clamp01(s); v = clamp01(v);
    double c = v * s, x = c * (1.0 - std::fabs(std::fmod(hDeg / 60.0, 2.0) - 1.0));
    double m = v - c, r = 0, g = 0, b = 0;
    if (hDeg < 60) { r = c; g = x; }
    else if (hDeg < 120) { r = x; g = c; }
    else if (hDeg < 180) { g = c; b = x; }
    else if (hDeg < 240) { g = x; b = c; }
    else if (hDeg < 300) { r = x; b = c; }
    else { r = c; b = x; }
    return {toByte((r + m) * 255), toByte((g + m) * 255), toByte((b + m) * 255)};
}
RgbColor lerpColor(RgbColor a, RgbColor b, double t) {
    t = clamp01(t);
    return {toByte(a.r + (b.r - a.r) * t), toByte(a.g + (b.g - a.g) * t),
            toByte(a.b + (b.b - a.b) * t)};
}
RgbColor scaleColor(RgbColor c, double factor) {
    factor = clamp01(factor);
    return {toByte(c.r * factor), toByte(c.g * factor), toByte(c.b * factor)};
}
RgbColor temperatureColor(double tempC, double minC, double maxC) {
    if (!std::isfinite(tempC)) tempC = minC;
    if (!std::isfinite(minC)) minC = 0;
    if (!std::isfinite(maxC) || maxC <= minC) maxC = minC + 1.0;
    double t = clamp01((tempC - minC) / (maxC - minC));
    static const RgbColor stops[] = {
        {0, 64, 255}, {0, 200, 255}, {0, 220, 80}, {255, 200, 0}, {255, 32, 0}};
    double pos = t * 4.0;
    size_t i = std::min<size_t>((size_t)std::floor(pos), 3);
    return lerpColor(stops[i], stops[i + 1], pos - (double)i);
}

// --- Engine ---
void EffectsEngine::reactiveTrigger(int ledIndex, int64_t timeMs) {
    if (ledIndex < 0) {
        for (auto& t : reactiveAt_) t = timeMs;
        reactiveAllAt_ = timeMs;  // buffer abhi chhota ho to bhi yaad rahe
    } else {
        if (ledIndex > 65535) return;  // be-lagaam allocation refuse
        if ((size_t)ledIndex >= reactiveAt_.size())
            reactiveAt_.resize((size_t)ledIndex + 1, -1);
        reactiveAt_[(size_t)ledIndex] = timeMs;
    }
}
void EffectsEngine::clearReactive() {
    std::fill(reactiveAt_.begin(), reactiveAt_.end(), -1);
    reactiveAllAt_ = -1;
}
double EffectsEngine::smoothMusicLevel(double rawLevel, int64_t timeMs) {
    rawLevel = clamp01(rawLevel);
    if (musicLastMs_ < 0) {
        musicSmoothed_ = rawLevel;
    } else if (rawLevel >= musicSmoothed_) {
        musicSmoothed_ += (rawLevel - musicSmoothed_) * 0.7;  // tez attack
    } else {
        double dt = (double)std::max<int64_t>(timeMs - musicLastMs_, 0);
        musicSmoothed_ = std::max(rawLevel, musicSmoothed_ * std::exp(-dt / 250.0));
    }
    musicLastMs_ = timeMs;
    return musicSmoothed_;
}

std::span<const RgbColor> EffectsEngine::render(const EffectParams& params,
                                                int ledCount, int64_t timeMs) {
    if (ledCount <= 0 || ledCount > 100000) { buffer_.clear(); return {}; }
    buffer_.resize((size_t)ledCount);  // capacity reuse, growth par hi alloc
    renderInto(params, std::span<RgbColor>(buffer_), timeMs);
    return buffer_;
}

void EffectsEngine::renderInto(const EffectParams& params,
                               std::span<RgbColor> out, int64_t timeMs) {
    const int n = (int)out.size();
    std::fill(out.begin(), out.end(), RgbColor{0, 0, 0});
    if (n == 0 || params.kind == EffectKind::Off) return;
    if (reactiveAt_.size() < out.size()) reactiveAt_.resize(out.size(), -1);

    const double bright = std::clamp(params.brightness, 0, 100) / 100.0;
    double phase = (timeMs / 1000.0) * cyclesPerSec(params.speed);  // cycles
    double dirSign = 1.0;
    if (params.direction == EffectDirection::Reverse) { phase = -phase; dirSign = -1.0; }
    if (params.direction == EffectDirection::Alternate) {
        double f = frac(phase / 2.0) * 2.0;         // 0..2
        phase = f <= 1.0 ? f : 2.0 - f;            // ping-pong 0..1..0
    }

    // Reactive/Music ke frame-level values ek dafa (per-LED dobara nahi).
    const RgbColor reactiveHit =
        params.kind == EffectKind::Reactive
            ? sampleSequence(params.colors, 0.0, false)
            : RgbColor{0, 0, 0};
    const double reactiveDecay = std::max(params.reactiveDecayMs, 1);
    // Is se purana trigger kisi channel ko 0.5 se zyada nahi badal
    // sakta, to lround ke baad rang bilkul wahi rehta hai: exp skip
    // karna exact hai, taqreeban nahi.
    const int reactiveHitMax =
        std::max({reactiveHit.r, reactiveHit.g, reactiveHit.b});
    const double reactiveMaxElapsedMs =
        reactiveHitMax > 0
            ? reactiveDecay * std::log(2.0 * reactiveHitMax)
            : -1.0;
    const double musicLevel = clamp01(params.musicLevel);
    const double musicEnv = 0.35 + 0.65 * musicLevel;

    // Zones: khaali ho to poora frame ek zone (stack par, alloc nahi).
    ZoneSpan whole{0, n, true, 0.0};
    const ZoneSpan* zones = params.zones.empty() ? &whole : params.zones.data();
    const size_t zoneCount = params.zones.empty() ? 1 : params.zones.size();

    for (size_t z = 0; z < zoneCount; ++z) {
        const ZoneSpan& zone = zones[z];
        if (!zone.enabled) continue;
        int start = std::clamp(zone.offset, 0, n);
        int count = zone.count <= 0 ? n - start
                                    : std::min(zone.count, n - start);
        if (count <= 0) continue;
        const double zphase = phase + (std::isfinite(zone.phaseOffset) ? zone.phaseOffset : 0.0);

        // Uniform effects: rang + envelope zone ke har LED ke liye ek
        // hi hai (x par depend nahi karta), to ek dafa hisaab karke
        // poora zone fill karo. Nateeja per-LED hisaab se bilkul wahi.
        {
            bool uniform = true;
            RgbColor uc{0, 0, 0};
            double uenv = 1.0;
            switch (params.kind) {
                case EffectKind::Static:
                case EffectKind::Flash:
                case EffectKind::Strobe:
                    uc = sampleSequence(params.colors, 0.0, false);
                    if (params.kind == EffectKind::Flash)
                        uenv = frac(zphase * 2.0) < 0.5 ? 1.0 : 0.0;
                    else if (params.kind == EffectKind::Strobe)
                        uenv = frac(zphase * 8.0) < 0.125 ? 1.0 : 0.0;
                    break;
                case EffectKind::Breathing:
                    uc = sampleSequence(params.colors, zphase, true);
                    uenv = 0.5 - 0.5 * std::cos(2.0 * kPi * zphase);
                    break;
                case EffectKind::ColorCycle:
                    uc = sampleSequence(params.colors, zphase, true);
                    break;
                case EffectKind::Pulse: {
                    uc = sampleSequence(params.colors, zphase, true);
                    double s =
                        0.5 + 0.5 * std::sin(2.0 * kPi * zphase - kPi / 2.0);
                    uenv = s * s * s;
                    break;
                }
                case EffectKind::Temperature: {
                    double lo = params.tempMinC, hi = params.tempMaxC;
                    if (params.colors.size() >= 2) {
                        double t = hi > lo
                                       ? (params.temperatureC - lo) / (hi - lo)
                                       : 0.0;
                        uc = sampleSequence(params.colors, t, false);
                    } else {
                        uc = temperatureColor(params.temperatureC, lo, hi);
                    }
                    break;
                }
                case EffectKind::Custom: {
                    const auto& kf = params.keyframes;
                    if (kf.empty()) break;  // keyframe nahi to roshni nahi
                    int64_t loop = params.customLoopMs > 0
                                       ? params.customLoopMs
                                       : std::max<int64_t>(kf.back().timeMs, 1);
                    double scaled =
                        timeMs * (std::clamp(params.speed, 0, 100) / 50.0);
                    double t =
                        std::fmod(std::fmod(scaled, (double)loop) + loop, loop);
                    // keyframes waqt ke hisaab se sorted maane jate hain
                    size_t a = kf.size() - 1;
                    for (size_t k = 0; k < kf.size(); ++k)
                        if ((double)kf[k].timeMs <= t) a = k;
                    size_t b = (a + 1) % kf.size();
                    double t0 = (double)kf[a].timeMs;
                    double t1 = b == 0 ? (double)loop : (double)kf[b].timeMs;
                    double f = t1 > t0 ? clamp01((t - t0) / (t1 - t0)) : 0.0;
                    uc = lerpColor(kf[a].color, kf[b].color, f);
                    uenv = clamp01((std::clamp(kf[a].brightness, 0, 100) +
                                    (std::clamp(kf[b].brightness, 0, 100) -
                                     std::clamp(kf[a].brightness, 0, 100)) * f) /
                                   100.0);
                    break;
                }
                default:
                    uniform = false;
                    break;
            }
            if (uniform) {
                std::fill(out.begin() + start, out.begin() + start + count,
                          scaleColor(uc, uenv * bright));
                continue;
            }
        }

        // Rainbow fast path: hue har LED par x se dobara hisaab aur
        // hsvToRgb ke do fmod fazool thay. Base hue ek dafa, phir
        // seedha qadam; sector hisaab wahi hai jo hsvToRgb karta
        // hai (s=v=1), nateeja wahi rang.
        if (params.kind == EffectKind::Rainbow) {
            double baseHue = frac(zphase) * 360.0;
            double step = count > 1 ? 360.0 / (double)(count - 1) : 0.0;
            for (int i = 0; i < count; ++i) {
                double hue = baseHue + step * i;
                if (hue >= 360.0) hue -= 360.0;
                if (hue >= 360.0) hue -= 360.0;  // base<360, step*i<=360
                double xx = 1.0 - std::fabs(std::fmod(hue / 60.0, 2.0) - 1.0);
                double r = 0, g = 0, b = 0;
                if (hue < 60) { r = 1; g = xx; }
                else if (hue < 120) { r = xx; g = 1; }
                else if (hue < 180) { g = 1; b = xx; }
                else if (hue < 240) { g = xx; b = 1; }
                else if (hue < 300) { r = xx; b = 1; }
                else { r = 1; b = xx; }
                RgbColor c{toByte(r * 255), toByte(g * 255), toByte(b * 255)};
                out[(size_t)(start + i)] =
                    bright >= 1.0 ? c : scaleColor(c, bright);
            }
            continue;
        }

        for (int i = 0; i < count; ++i) {
            const int idx = start + i;
            const double x = count > 1 ? (double)i / (double)(count - 1) : 0.0;
            RgbColor c{0, 0, 0};
            double env = 1.0;
            // Sirf spatial effects yahan aate hain; uniform upar fill ho gaye.
            switch (params.kind) {
                case EffectKind::Wave:
                    c = sampleSequence(params.colors, x, true);
                    env = 0.15 + 0.85 * (0.5 + 0.5 * std::sin(
                              2.0 * kPi * (x - zphase))); break;
                case EffectKind::Gradient:
                    c = sampleSequence(params.colors, x - zphase * 0.5, true); break;
                case EffectKind::Meteor: {
                    c = sampleSequence(params.colors, x, true);
                    double head = frac(zphase);
                    double behind = frac((head - x) * dirSign);
                    env = behind < 0.6 ? std::exp(-behind * 6.0) : 0.0; break;
                }
                case EffectKind::Reactive: {
                    c = params.reactiveBase;
                    int64_t trig = reactiveAt_[(size_t)idx];
                    if (reactiveAllAt_ > trig) trig = reactiveAllAt_;
                    if (trig >= 0 && timeMs >= trig &&
                        (double)(timeMs - trig) <= reactiveMaxElapsedMs) {
                        double k = std::exp(-(double)(timeMs - trig) /
                                            reactiveDecay);
                        c = {toByte(std::min(255.0, c.r + reactiveHit.r * k)),
                             toByte(std::min(255.0, c.g + reactiveHit.g * k)),
                             toByte(std::min(255.0, c.b + reactiveHit.b * k))};
                    }
                    break;
                }
                case EffectKind::Music: {
                    double pos = dirSign > 0 ? x : 1.0 - x;
                    if (pos <= musicLevel && musicLevel > 0.0) {
                        c = params.colors.size() >= 2
                                ? sampleSequence(params.colors, pos, false)
                                : temperatureColor(pos, 0.0, 1.0);
                        env = musicEnv;
                    }
                    break;
                }
                default: break;  // uniform kinds upar handle ho gaye
            }
            out[(size_t)idx] = scaleColor(c, env * bright);
        }
    }
}

} // namespace urgb
