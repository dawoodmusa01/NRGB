#include "urgb/ui_ux.hpp"
#include "urgb/board_lighting_driver.hpp"  // findBoardLightingEffect (profile effect pehchan)
#include "urgb/effects.hpp"      // effectCatalogue
#include "urgb/ui_model.hpp"     // genericDisplayName
#include <algorithm>
#include <cctype>
#include <cmath>
#include <set>

namespace urgb {
namespace {

std::string trimmed(const std::string& s) {
    size_t b = 0, e = s.size();
    while (b < e && std::isspace((unsigned char)s[b])) ++b;
    while (e > b && std::isspace((unsigned char)s[e - 1])) --e;
    return s.substr(b, e - b);
}

std::string lowered(const std::string& s) {
    std::string out = s;
    for (char& c : out) c = (char)std::tolower((unsigned char)c);
    return out;
}

bool isRam(const std::string& category, const std::string& connection) {
    // SelectionManager wala wohi gate: RAM scope se bahar hai.
    return category == "ram" || connection == "smbus";
}

int hexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// profiles.cpp ke knownEffect jaisi hi pehchan, taake preview wohi
// profile valid kahe jo asal store valid kehta hai.
bool knownProfileEffect(const std::string& effect) {
    const auto& catalogue = effectCatalogue();
    if (std::find(catalogue.begin(), catalogue.end(), effect) != catalogue.end())
        return true;
    static const char* dashboard[] = {"spectrum-cycle", "flashing", "chase"};
    for (const char* e : dashboard)
        if (effect == e) return true;
    return findBoardLightingEffect(effect) != nullptr;
}

bool knownDirection(const std::string& d) {
    return d == "forward" || d == "reverse" || d == "alternate";
}

} // namespace

bool colorsEqual(const RgbColor& a, const RgbColor& b) {
    return a.r == b.r && a.g == b.g && a.b == b.b;
}

bool parseHexColorInput(const std::string& text, RgbColor& out) {
    std::string h = trimmed(text);
    if (!h.empty() && h[0] == '#') h.erase(h.begin());
    if (h.size() != 3 && h.size() != 6) return false;
    for (char c : h)
        if (hexDigit(c) < 0) return false;
    RgbColor parsed;
    if (h.size() == 3) {
        parsed.r = (uint8_t)(hexDigit(h[0]) * 17);
        parsed.g = (uint8_t)(hexDigit(h[1]) * 17);
        parsed.b = (uint8_t)(hexDigit(h[2]) * 17);
    } else {
        auto byte = [&](size_t i) {
            return (uint8_t)(hexDigit(h[i]) * 16 + hexDigit(h[i + 1]));
        };
        parsed = {byte(0), byte(2), byte(4)};
    }
    out = parsed;
    return true;
}

bool parseRgbColorInput(const std::string& text, RgbColor& out) {
    std::string t = trimmed(text);
    std::string low = lowered(t);
    std::string body;
    if (low.rfind("rgb", 0) == 0) {
        // Sirf rgb(...) chalega; rgba(...) aur "rgb 1,2,3" reject.
        size_t open = t.find('(');
        if (open == std::string::npos || trimmed(t.substr(3, open - 3)).size() != 0)
            return false;
        if (t.empty() || t.back() != ')') return false;
        body = t.substr(open + 1, t.size() - open - 2);
    } else {
        body = t;
    }
    // Teen hisay, har hissa 0..255 ki saaf integer (sign/float nahi).
    std::vector<std::string> parts;
    size_t start = 0;
    while (true) {
        size_t comma = body.find(',', start);
        parts.push_back(trimmed(body.substr(
            start, comma == std::string::npos ? std::string::npos : comma - start)));
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    if (parts.size() != 3) return false;
    int values[3];
    for (int i = 0; i < 3; ++i) {
        const std::string& p = parts[(size_t)i];
        if (p.empty() || p.size() > 3) return false;
        int v = 0;
        for (char c : p) {
            if (!std::isdigit((unsigned char)c)) return false;
            v = v * 10 + (c - '0');
        }
        if (v > 255) return false;
        values[i] = v;
    }
    out = {(uint8_t)values[0], (uint8_t)values[1], (uint8_t)values[2]};
    return true;
}

bool parseColorInput(const std::string& text, RgbColor& out) {
    std::string t = trimmed(text);
    if (!t.empty() && t[0] == '#') return parseHexColorInput(t, out);
    // Baghair '#' wala 3/6 hex bhi HEX hi samjha jayega agar us mein
    // comma/parenthesis na ho; warna RGB text wala raasta.
    if (t.find(',') == std::string::npos && t.find('(') == std::string::npos)
        return parseHexColorInput(t, out);
    return parseRgbColorInput(t, out);
}

std::string formatHexColor(const RgbColor& color) {
    static const char* digits = "0123456789ABCDEF";
    std::string out = "#";
    for (uint8_t v : {color.r, color.g, color.b}) {
        out += digits[v >> 4];
        out += digits[v & 0x0F];
    }
    return out;
}

std::string formatRgbColor(const RgbColor& color) {
    return "rgb(" + std::to_string(color.r) + ", " + std::to_string(color.g) +
           ", " + std::to_string(color.b) + ")";
}

const std::vector<ColorPreset>& colorPresets() {
    static const std::vector<ColorPreset> presets = {
        {"White", {255, 255, 255}},   {"Warm White", {255, 214, 170}},
        {"Red", {255, 0, 0}},         {"Orange", {255, 128, 0}},
        {"Amber", {255, 191, 0}},     {"Yellow", {255, 255, 0}},
        {"Lime", {128, 255, 0}},      {"Green", {0, 255, 0}},
        {"Mint", {0, 255, 170}},      {"Cyan", {0, 255, 255}},
        {"Sky Blue", {0, 170, 255}},  {"Blue", {0, 0, 255}},
        {"Purple", {128, 0, 255}},    {"Magenta", {255, 0, 255}},
        {"Pink", {255, 105, 180}},    {"Maroon", {128, 0, 32}},
    };
    return presets;
}

// --- Apply plan --------------------------------------------------------------

namespace {

bool isHeaderChannel(const ApplyChannel& ch) {
    return ch.category == "argb-header" || ch.channelKey.rfind("argb", 0) == 0;
}

bool targetMatches(const ApplyTarget& target, const ApplyChannel& ch) {
    switch (target.kind) {
        case ApplyTargetKind::SingleChannel:
            return ch.deviceId == target.deviceId &&
                   ch.channelKey == target.channelKey;
        case ApplyTargetKind::Device:
            return ch.deviceId == target.deviceId;
        case ApplyTargetKind::HeadersGroup:
            return isHeaderChannel(ch);
        case ApplyTargetKind::MotherboardGroup:
            return ch.category == "motherboard";
        case ApplyTargetKind::AllSelected:
            return true;
    }
    return false;
}

// Khali string = channel write ke qabil hai; warna skip ki wajah.
std::string channelRefusal(const ApplyChannel& ch) {
    if (ch.deviceId.empty() || ch.channelKey.empty())
        return "channel pehchan adhoori hai";
    if (isRam(ch.category, ch.connection))
        return "RAM scope se bahar hai, command kabhi nahi jayega";
    if (!ch.detected) return "detect nahi hua";
    if (!ch.selected) return "selected nahi hai (tick OFF)";
    if (!mayReceiveCommands(ch.status))
        return std::string("status ") + toString(ch.status) +
               " hai, command nahi ja sakta";
    return "";
}

} // namespace

ApplyPlan buildApplyPlan(const std::vector<ApplyChannel>& channels,
                         const std::vector<ApplyTarget>& targets,
                         const EffectSettings& settings) {
    ApplyPlan plan;
    plan.settings = settings;
    if (!knownProfileEffect(settings.effect))
        plan.errors.push_back("unknown effect '" + settings.effect + "'");
    if (settings.brightness < 0 || settings.brightness > 100)
        plan.errors.push_back("brightness range se bahar hai (0..100)");
    if (settings.speed < 0 || settings.speed > 100)
        plan.errors.push_back("speed range se bahar hai (0..100)");
    if (!knownDirection(settings.direction))
        plan.errors.push_back("unknown direction '" + settings.direction + "'");
    if (!plan.errors.empty()) return plan;  // ghalat settings par zero entry

    std::set<std::string> planned;   // "deviceId\0channelKey"
    std::set<std::string> skipSeen;  // ek hi skip wajah dobara na aaye
    auto addSkip = [&](const ApplyChannel& ch, const std::string& reason) {
        std::string key = ch.deviceId + '\0' + ch.channelKey + '\0' + reason;
        if (skipSeen.insert(key).second)
            plan.skipped.push_back({ch.deviceId, ch.channelKey, reason});
    };

    for (const ApplyTarget& target : targets) {
        bool matchedAny = false;
        for (const ApplyChannel& ch : channels) {
            if (!targetMatches(target, ch)) continue;
            matchedAny = true;
            std::string refusal = channelRefusal(ch);
            if (!refusal.empty()) {
                addSkip(ch, refusal);
                continue;
            }
            std::string key = ch.deviceId + '\0' + ch.channelKey;
            if (!planned.insert(key).second) {
                addSkip(ch, "duplicate channel, ek hi dafa likha jayega");
                continue;
            }
            plan.entries.push_back({ch.deviceId, ch.channelKey, ch.category});
        }
        if (!matchedAny && target.kind == ApplyTargetKind::SingleChannel)
            plan.skipped.push_back({target.deviceId, target.channelKey,
                                    "channel detect nahi hua"});
    }
    return plan;
}

ApplyPlan buildSelectedApplyPlan(const std::vector<ApplyChannel>& channels,
                                 const EffectSettings& settings) {
    return buildApplyPlan(channels, {ApplyTarget{}}, settings);
}

// --- Profile preview -----------------------------------------------------------

ProfilePreview buildProfilePreview(const Profile& profile) {
    ProfilePreview preview;
    preview.name = profile.name;
    preview.deviceCount = (int)profile.devices.size();

    std::string error;
    if (!validateProfileName(profile.name, error))
        preview.validationErrors.push_back(error);
    if (profile.schemaVersion != 1)
        preview.validationErrors.push_back("unsupported profile schema version");

    for (const auto& [id, entry] : profile.devices) {
        if (entry.selected) {
            ++preview.selectedCount;
            preview.selectedDeviceIds.push_back(id);
        }
        const EffectSettings& s = entry.settings;
        if (std::find(preview.effects.begin(), preview.effects.end(), s.effect) ==
            preview.effects.end())
            preview.effects.push_back(s.effect);
        if (id.empty() || id.size() > 128)
            preview.validationErrors.push_back("bad device id '" + id + "'");
        if (!knownProfileEffect(s.effect))
            preview.validationErrors.push_back("unknown effect '" + s.effect +
                                               "' for " + id);
        if (s.brightness < 0 || s.brightness > 100)
            preview.validationErrors.push_back("brightness out of range for " + id);
        if (s.speed < 0 || s.speed > 100)
            preview.validationErrors.push_back("speed out of range for " + id);
        if (!knownDirection(s.direction))
            preview.validationErrors.push_back("unknown direction '" + s.direction +
                                               "' for " + id);
    }
    std::sort(preview.selectedDeviceIds.begin(), preview.selectedDeviceIds.end());
    return preview;
}

std::string ProfilePreview::summaryText() const {
    std::string out = name + " — " + std::to_string(deviceCount) +
                      (deviceCount == 1 ? " device, " : " devices, ") +
                      std::to_string(selectedCount) + " selected";
    if (!effects.empty()) {
        out += ", effects: ";
        for (size_t i = 0; i < effects.size(); ++i) {
            if (i) out += ", ";
            out += effects[i];
        }
    }
    if (!validationErrors.empty())
        out += " (" + std::to_string(validationErrors.size()) +
               " validation errors)";
    return out;
}

// --- Duplicate naam --------------------------------------------------------------

std::string suggestDuplicateProfileName(
    const std::string& name, const std::vector<std::string>& existingNames) {
    std::string base = trimmed(name);
    if (base.empty()) base = "Profile";
    // "Name copy" / "Name copy 2" se root nikalo taake "copy copy" na bane.
    std::string low = lowered(base);
    size_t copyPos = low.rfind(" copy");
    if (copyPos != std::string::npos && copyPos > 0) {
        std::string tail = base.substr(copyPos + 5);  // "" ya " 2"
        std::string tailTrim = trimmed(tail);
        bool numeric = !tailTrim.empty() &&
                       std::all_of(tailTrim.begin(), tailTrim.end(),
                                   [](char c) { return std::isdigit((unsigned char)c); });
        if (tail.empty() || numeric) base = trimmed(base.substr(0, copyPos));
    }
    if (base.empty()) base = "Profile";

    std::set<std::string> taken;
    for (const std::string& existing : existingNames)
        taken.insert(lowered(trimmed(existing)));

    for (int n = 1;; ++n) {
        std::string suffix = (n == 1) ? " copy" : " copy " + std::to_string(n);
        std::string root = base;
        // Profile naam ki 64-character hadd (validateProfileName).
        if (root.size() + suffix.size() > 64)
            root = trimmed(root.substr(0, 64 - suffix.size()));
        std::string candidate = root + suffix;
        if (taken.find(lowered(candidate)) == taken.end()) return candidate;
    }
}

// --- Delete policy -----------------------------------------------------------------

ProfileDeletePolicy evaluateProfileDelete(const std::string& name, bool isDefault,
                                          bool isActive, bool userConfirmed) {
    ProfileDeletePolicy policy;
    if (trimmed(name).empty()) {
        policy.blocked = true;
        policy.message = "Profile naam khaali hai, delete nahi ho sakta.";
        return policy;
    }
    if (isDefault) {
        policy.blocked = true;
        policy.message = "'" + name +
                         "' default profile hai, delete nahi ho sakta. "
                         "Pehle kisi aur profile ko default banao.";
        return policy;
    }
    policy.requiresConfirmation = true;
    if (!userConfirmed) {
        policy.message = isActive
            ? "'" + name + "' abhi active hai. Delete karne se pehle pakka confirm karo."
            : "'" + name + "' delete karna hai? Pakka confirm karo.";
        return policy;
    }
    policy.allowed = true;
    policy.message = "'" + name + "' delete ho sakta hai.";
    return policy;
}

// --- Compatibility Center ------------------------------------------------------------

namespace {

std::string honestNoteFor(CompatibilityStatus status) {
    switch (status) {
        case CompatibilityStatus::Verified:
            return "Lighting control verified hai.";
        case CompatibilityStatus::Compatible:
            return "Profile compatible hai, physical test verified nahi — "
                   "command nahi jayega.";
        case CompatibilityStatus::FullySupported:
            return "Lighting control verified hai.";
        case CompatibilityStatus::PartiallySupported:
            return "Kuch lighting control verified hai, sab features nahi.";
        case CompatibilityStatus::DetectedOnly:
            return "Sirf detect hua hai — lighting control abhi verified nahi, "
                   "command nahi jayega.";
        case CompatibilityStatus::Unsupported:
            return "Abhi support nahi hai — command kabhi nahi jayega.";
        case CompatibilityStatus::NotVerified:
            return "Physical test verified nahi — command nahi jayega.";
        case CompatibilityStatus::ConflictDetected:
            return "Doosri lighting software se takrao hai — control chhoda "
                   "hua hai, command nahi jayega.";
        case CompatibilityStatus::UnknownHardware:
            return "Pehchan verified nahi — command kabhi nahi jayega.";
    }
    return "Pehchan verified nahi — command kabhi nahi jayega.";
}

} // namespace

CompatibilitySummary buildCompatibilitySummary(
    const std::vector<DeviceRecord>& devices) {
    CompatibilitySummary summary;
    std::set<std::string> seen;
    for (const DeviceRecord& device : devices) {
        if (!device.present) continue;  // sirf asal detected
        if (isRam(device.category, device.connection)) continue;  // RAM bahar
        if (!device.id.empty() && !seen.insert(device.id).second) continue;

        CompatibilityCenterRow row;
        row.deviceId = device.id;
        row.displayName = genericDisplayName(device.category);  // model naam nahi
        row.category = device.category;
        row.status = device.status;
        row.statusLabel = toString(device.status);
        row.honestNote = honestNoteFor(device.status);
        row.mayCommand = mayReceiveCommands(device.status);
        summary.rows.push_back(row);

        switch (device.status) {
            case CompatibilityStatus::Verified: ++summary.fullySupported; break;
            case CompatibilityStatus::Compatible: ++summary.partiallySupported; break;
            case CompatibilityStatus::NotVerified: ++summary.unknownHardware; break;
            case CompatibilityStatus::FullySupported: ++summary.fullySupported; break;
            case CompatibilityStatus::PartiallySupported: ++summary.partiallySupported; break;
            case CompatibilityStatus::DetectedOnly: ++summary.detectedOnly; break;
            case CompatibilityStatus::Unsupported: ++summary.unsupported; break;
            case CompatibilityStatus::ConflictDetected: ++summary.conflictDetected; break;
            case CompatibilityStatus::UnknownHardware: ++summary.unknownHardware; break;
        }
        if (row.mayCommand) ++summary.commandableCount;
    }
    summary.totalDetected = (int)summary.rows.size();
    return summary;
}

// --- DPI scaling -----------------------------------------------------------------------

int clampDpiScalePercent(int percent) { return std::clamp(percent, 100, 200); }

int dpiScalePercentFromDpi(int dpi) {
    if (dpi <= 0) return 100;
    return clampDpiScalePercent((int)std::lround(dpi * 100.0 / 96.0));
}

int scaledDimension(int base, int scalePercent) {
    if (base <= 0) return 0;
    int scaled = (int)std::lround(base * clampDpiScalePercent(scalePercent) / 100.0);
    return std::max(1, scaled);
}

ScaledSize scaledSize(int width, int height, int scalePercent) {
    return {scaledDimension(width, scalePercent),
            scaledDimension(height, scalePercent)};
}

// --- Keyboard shortcuts ------------------------------------------------------------------

ShortcutResult mapKeyboardShortcut(bool ctrl, bool alt, bool shift,
                                   const std::string& key) {
    ShortcutResult result;
    if (alt || shift) return result;  // doosri shortcuts nahi chheen-ni
    std::string k = lowered(trimmed(key));
    auto set = [&](ShortcutAction action, const char* description,
                   bool confirm = false) {
        result.action = action;
        result.description = description;
        result.requiresConfirmation = confirm;
        return result;
    };
    if (ctrl) {
        if (k == "1") return set(ShortcutAction::ShowHome, "Home page");
        if (k == "2") return set(ShortcutAction::ShowSettings, "Settings page");
        if (k == "3") return set(ShortcutAction::ShowAbout, "About page");
        if (k == "s") return set(ShortcutAction::SaveProfile, "Save profile");
        if (k == "q") return set(ShortcutAction::Quit, "Close N/RGB");
        return result;
    }
    if (k == "f5")
        return set(ShortcutAction::RefreshDetection, "Check Again (re-detect)");
    if (k == "delete" || k == "del")
        return set(ShortcutAction::RequestDeleteProfile,
                   "Delete profile (confirmation lazmi)", true);
    return result;
}

// --- Performance helpers -------------------------------------------------------------------

bool shouldSkipDuplicateWrite(const ColourWriteState& last,
                              const std::string& deviceId,
                              const std::string& channelKey,
                              const EffectSettings& settings) {
    if (!last.hasValue) return false;
    if (last.deviceId != deviceId || last.channelKey != channelKey) return false;
    const EffectSettings& prev = last.settings;
    return prev.effect == settings.effect && colorsEqual(prev.color, settings.color) &&
           prev.brightness == settings.brightness && prev.speed == settings.speed &&
           prev.direction == settings.direction;
}

double frameBudgetMs(int fps) {
    int clamped = std::clamp(fps, 1, 240);
    return 1000.0 / clamped;
}

bool frameWithinBudget(double elapsedMs, int fps) {
    if (elapsedMs < 0) elapsedMs = 0;
    return elapsedMs <= frameBudgetMs(fps);
}

double remainingFrameBudgetMs(double elapsedMs, int fps) {
    if (elapsedMs < 0) elapsedMs = 0;
    return std::max(0.0, frameBudgetMs(fps) - elapsedMs);
}

} // namespace urgb
