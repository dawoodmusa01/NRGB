#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace urgb {

enum class CompatibilityStatus {
    FullySupported,
    PartiallySupported,
    DetectedOnly,
    Unsupported,
    ConflictDetected,
    UnknownHardware
};

inline const char* toString(CompatibilityStatus s) {
    switch (s) {
        case CompatibilityStatus::FullySupported: return "FULLY SUPPORTED";
        case CompatibilityStatus::PartiallySupported: return "PARTIALLY SUPPORTED";
        case CompatibilityStatus::DetectedOnly: return "DETECTED ONLY";
        case CompatibilityStatus::Unsupported: return "UNSUPPORTED";
        case CompatibilityStatus::ConflictDetected: return "CONFLICT DETECTED";
        case CompatibilityStatus::UnknownHardware: return "UNKNOWN HARDWARE";
    }
    return "UNKNOWN HARDWARE";
}

inline bool statusFromString(const std::string& text, CompatibilityStatus& out) {
    if (text == "FULLY SUPPORTED") out = CompatibilityStatus::FullySupported;
    else if (text == "PARTIALLY SUPPORTED") out = CompatibilityStatus::PartiallySupported;
    else if (text == "DETECTED ONLY") out = CompatibilityStatus::DetectedOnly;
    else if (text == "UNSUPPORTED") out = CompatibilityStatus::Unsupported;
    else if (text == "CONFLICT DETECTED") out = CompatibilityStatus::ConflictDetected;
    else if (text == "UNKNOWN HARDWARE") out = CompatibilityStatus::UnknownHardware;
    else return false;
    return true;
}

// Only these statuses may ever receive hardware commands, and only after
// ownership is acquired. Unknown/unsupported/detected-only never do.
inline bool mayReceiveCommands(CompatibilityStatus s) {
    return s == CompatibilityStatus::FullySupported ||
           s == CompatibilityStatus::PartiallySupported;
}

// One lighting zone/channel of a device (e.g. onboard RGB, ARGB header 1).
// detectNote is honest wording: header occupancy cannot be detected
// electrically, so it says so instead of guessing.
struct ZoneRecord {
    std::string id;               // "onboard", "argb1", ...
    std::string label;
    int ledCount = -1;            // -1 = unknown, never guessed
    std::string detectNote;
};

struct DeviceRecord {
    std::string id;               // stable local id, e.g. "asus-aura-0b05-19af"
    std::string manufacturer;
    std::string model;
    std::string revision;
    std::string category;         // motherboard, ram, gpu, keyboard, mouse, fan...
    std::string connection;       // usb-hid, smbus, header...
    uint16_t vid = 0;
    uint16_t pid = 0;
    std::vector<std::string> effects;
    int ledCount = -1;            // -1 = unknown, never guessed
    int zoneCount = -1;
    bool brightnessSupport = false;
    bool speedSupport = false;
    bool saveRestoreSupport = false;
    std::string firmwareLimitations;
    std::string knownIssues;
    std::string driverVersion;
    CompatibilityStatus status = CompatibilityStatus::UnknownHardware;
    std::vector<ZoneRecord> zones;
    bool present = false;         // runtime detection, not stored truth
    std::string detectNote;       // honest detection wording for the UI
};

struct RgbColor { uint8_t r = 255, g = 255, b = 255; };

struct EffectSettings {
    std::string effect = "static";
    RgbColor color{};
    int brightness = 100;         // 0..100
    int speed = 50;               // 0..100
    std::string direction = "forward";
    // Custom gradient stops (effect "custom" only): 2..8 colours,
    // interpolated per LED across each selected channel. Empty for
    // every firmware effect. Last member so existing positional
    // aggregate initialisers keep their meaning.
    std::vector<RgbColor> customStops;
};

} // namespace urgb
