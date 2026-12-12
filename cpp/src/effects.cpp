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
    if (!device.effects.empty() &&
        std::find(device.effects.begin(), device.effects.end(), settings.effect) == device.effects.end()) {
        error = "effect '" + settings.effect + "' is not verified for " + device.model;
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
