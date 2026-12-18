#include "urgb/effects.hpp"
#include <algorithm>
#include <cctype>

namespace urgb {
const std::vector<std::string>& effectCatalogue() {
    static const std::vector<std::string> effects = {
        "static", "rainbow", "breathing", "wave", "color-cycle", "gradient",
        "flash", "strobe", "pulse", "meteor", "reactive", "temperature",
        "music", "custom", "off"
    };
    return effects;
}
bool validateSettings(const DeviceRecord& device, EffectSettings& settings, std::string& error) {
    settings.brightness = std::clamp(settings.brightness, 0, 100);
    settings.speed = std::clamp(settings.speed, 0, 100);
    // Saturation/illumination removed: old fields are ignored and
    // pinned to identity so nothing downstream can apply them.
    settings.saturation = 100;
    settings.illumination = 50;
    // Advanced Colour Engine ranges (clamped, never UB).
    settings.hueShift = ((settings.hueShift % 360) + 360) % 360;
    settings.colourSaturation =
        std::clamp(settings.colourSaturation, 0, 100);
    settings.colourLightness =
        std::clamp(settings.colourLightness, 0, 100);
    settings.gamma = std::clamp(settings.gamma, 50, 150);
    settings.redGain = std::clamp(settings.redGain, 50, 150);
    settings.greenGain = std::clamp(settings.greenGain, 50, 150);
    settings.blueGain = std::clamp(settings.blueGain, 50, 150);
    // Verified effects khaali hon to koi effect verified nahi hai.
    if (device.effects.empty()) {
        error = "no verified effects for " + device.model;
        return false;
    }
    if (std::find(device.effects.begin(), device.effects.end(), settings.effect) ==
        device.effects.end()) {
        error = "effect '" + settings.effect + "' is not verified for " + device.model;
        return false;
    }
    // Custom gradient: 2..8 stops lazmi hain, warna frame banta hi
    // nahi. Ye jaanch packet se pehle hai; ghalat stops par kuch
    // nahi bheja jata.
    if ((settings.effect == "custom" ||
         settings.effect == "custom-rainbow" ||
         settings.effect == "multi-colour" ||
         settings.effect == "gradient" ||
         settings.effect == "per-led") &&
        (settings.customStops.size() < 2 || settings.customStops.size() > 8)) {
        error = "custom effect needs 2 to 8 colour stops";
        return false;
    }
    if (settings.direction != "forward" && settings.direction != "reverse" &&
        settings.direction != "alternate") {
        error = "unknown direction '" + settings.direction + "'";
        return false;
    }
    // Brightness/speed sirf jahan record support kahe; neutral se
    // alag value chup chaap ignore nahi hogi.
    if (!device.brightnessSupport && settings.brightness != 100) {
        error = "brightness is not supported on " + device.model;
        return false;
    }
    if (!device.speedSupport && settings.speed != 50) {
        error = "speed is not supported on " + device.model;
        return false;
    }
    return true;
}
bool parseHexColor(const std::string& hex, RgbColor& out) {
    std::string h = hex;
    if (!h.empty() && h[0] == '#') h.erase(h.begin());
    if (h.size() != 6) return false;
    for (char c : h) if (!std::isxdigit((unsigned char)c)) return false;
    auto byte = [&](size_t i) { return (uint8_t)std::stoul(h.substr(i, 2), nullptr, 16); };
    out = {byte(0), byte(2), byte(4)};
    return true;
}
} // namespace urgb
