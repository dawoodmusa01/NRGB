#pragma once
// Host bridge validation shared by the WebView2 shell.
//
// This is the C++ counterpart of the Electron shell's validation
// layer (electron/nrgb-core.js + the IPC handlers in main.js): the
// renderer is not trusted with hardware commands, so every payload
// is checked here and only a freshly built, whitelisted backend
// command ever reaches the Neuro Engine process. Result shaping
// mirrors the Electron shell exactly: ok:true alone is never
// success, the backend must confirm at least one requested channel
// (or the exact driver id for driver-apply).
//
// Pure logic over urgb::Json so it is unit-testable on any platform.
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

#include "urgb/json.hpp"

namespace urgb::hostbridge {

struct Settings {
    bool startup = false;
    bool restore = false;
    bool sleep = false;
    bool lowcpu = false;
};

inline Json settingsToJson(const Settings& s) {
    return Json(Json::Object{{"startup", Json(s.startup)},
                             {"restore", Json(s.restore)},
                             {"sleep", Json(s.sleep)},
                             {"lowcpu", Json(s.lowcpu)}});
}

inline Settings normalizeSettings(const Json& raw) {
    Settings s;
    if (!raw.isObject()) return s;
    auto take = [&raw](const char* key, bool& field) {
        if (const Json* v = raw.find(key); v && v->type() == Json::Type::Bool)
            field = v->asBool();
    };
    take("startup", s.startup);
    take("restore", s.restore);
    take("sleep", s.sleep);
    take("lowcpu", s.lowcpu);
    return s;
}

// Validate a (possibly partial) settings patch. Only known keys,
// only real booleans. Returns false with an English error.
inline bool validateSettingsPatch(const Json& payload, Settings& next,
                                  std::string& error) {
    if (!payload.isObject()) {
        error = "Invalid settings request";
        return false;
    }
    bool any = false;
    for (const auto& [key, value] : payload.asObject()) {
        bool* field = nullptr;
        if (key == "startup") field = &next.startup;
        else if (key == "restore") field = &next.restore;
        else if (key == "sleep") field = &next.sleep;
        else if (key == "lowcpu") field = &next.lowcpu;
        else {
            error = "Unknown setting: " + key;
            return false;
        }
        if (value.type() != Json::Type::Bool) {
            error = "Setting \"" + key + "\" must be true or false";
            return false;
        }
        *field = value.asBool();
        any = true;
    }
    if (!any) {
        error = "No settings to update";
        return false;
    }
    return true;
}

inline bool isChannelName(const std::string& v) {
    if (v.empty() || v.size() > 32) return false;
    return std::all_of(v.begin(), v.end(), [](char c) {
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
               (c >= '0' && c <= '9') || c == '_' || c == '-';
    });
}

// 1-16 unique channel names, or empty on invalid input.
inline std::vector<std::string> validChannels(const Json* value) {
    std::vector<std::string> out;
    if (!value || !value->isArray()) return out;
    const auto& arr = value->asArray();
    if (arr.empty() || arr.size() > 16) return {};
    for (const Json& entry : arr) {
        if (entry.type() != Json::Type::String || !isChannelName(entry.asString()))
            return {};
        if (std::find(out.begin(), out.end(), entry.asString()) == out.end())
            out.push_back(entry.asString());
    }
    return out;
}

inline bool clampRange(const Json* value, int lo, int hi, int& out) {
    if (!value) return false;
    double number = 0;
    if (value->type() == Json::Type::Number) {
        number = value->asNumber();
    } else if (value->type() == Json::Type::String) {
        // Number("...") parity with the Electron shell, strictly:
        // the whole string must be a finite number.
        const std::string& text = value->asString();
        if (text.empty()) return false;
        char* end = nullptr;
        number = std::strtod(text.c_str(), &end);
        if (end != text.c_str() + text.size()) return false;
    } else {
        return false;
    }
    if (!std::isfinite(number)) return false;
    out = std::min(hi, std::max(lo, static_cast<int>(std::llround(number))));
    return true;
}

inline bool clampPercent(const Json* value, int& out) {
    return clampRange(value, 0, 100, out);
}

inline std::string validEffect(const Json* value) {
    if (!value || value->type() != Json::Type::String) return {};
    const std::string& v = value->asString();
    if (v.empty() || v.size() > 64) return {};
    for (char c : v) {
        const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                        (c >= '0' && c <= '9') || c == ' ' || c == '_' || c == '-';
        if (!ok) return {};
    }
    return v;
}

inline std::string validColor(const Json* value) {
    if (!value || value->type() != Json::Type::String) return {};
    const std::string& v = value->asString();
    if (v.size() != 7 || v[0] != '#') return {};
    std::string out = "#";
    for (size_t i = 1; i < v.size(); ++i) {
        char c = v[i];
        const bool hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
                         (c >= 'A' && c <= 'F');
        if (!hex) return {};
        out += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return out;
}

inline std::vector<std::string> validColors(const Json* value) {
    std::vector<std::string> out;
    if (!value || !value->isArray()) return out;
    const auto& arr = value->asArray();
    if (arr.size() < 2 || arr.size() > 8) return {};
    for (const Json& entry : arr) {
        std::string color = validColor(&entry);
        if (color.empty()) return {};
        out.push_back(color);
    }
    return out;
}

inline std::string validProfileName(const Json* value) {
    if (!value || value->type() != Json::Type::String) return {};
    std::string name = value->asString();
    const size_t first = name.find_first_not_of(" \t\r\n");
    const size_t last = name.find_last_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    name = name.substr(first, last - first + 1);
    if (name.empty() || name.size() > 64) return {};
    auto alnum = [](char c) {
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
               (c >= '0' && c <= '9');
    };
    if (!alnum(name[0])) return {};
    for (char c : name) {
        if (!alnum(c) && c != ' ' && c != '_' && c != '.' && c != '-')
            return {};
    }
    if (name.find("..") != std::string::npos) return {};
    return name;
}

inline Json channelsJson(const std::vector<std::string>& channels) {
    Json::Array arr;
    for (const std::string& c : channels) arr.push_back(Json(c));
    return Json(std::move(arr));
}

inline Json colorsJson(const std::vector<std::string>& colors) {
    return channelsJson(colors);
}

// Advanced Colour Engine fields: validated ranges, forwarded only
// when present. Old saturation/illumination stay ignored.
inline std::string addColourEngine(Json::Object& command, const Json& body) {
    struct Field { const char* key; int lo; int hi; };
    static const Field fields[] = {{"hueShift", 0, 360},
                                   {"colourSaturation", 0, 100},
                                   {"colourLightness", 0, 100},
                                   {"gamma", 50, 150},
                                   {"redGain", 50, 150},
                                   {"greenGain", 50, 150},
                                   {"blueGain", 50, 150}};
    for (const Field& field : fields) {
        const Json* value = body.find(field.key);
        if (!value) continue;
        int clamped = 0;
        if (!clampRange(value, field.lo, field.hi, clamped))
            return std::string("Invalid ") + field.key;
        command[field.key] = Json(clamped);
    }
    return {};
}

inline bool isPayloadFreeKind(const std::string& kind) {
    static const char* kinds[] = {"stream-stop",     "profile-list",
                                  "getCapabilities", "getDevices",
                                  "getEffects",      "getStatus",
                                  "getConflicts",    "releaseOwnership"};
    for (const char* k : kinds)
        if (kind == k) return true;
    return false;
}

// Build the backend command for a bridge kind, mirroring
// buildBackendCommand in the Electron shell. False + error on
// invalid input; nothing unvalidated ever rides along.
inline bool buildBackendCommand(const std::string& kind, const Json& payload,
                                Json& command, std::string& error) {
    if (isPayloadFreeKind(kind)) {
        command = Json(Json::Object{{"cmd", Json(kind)}});
        return true;
    }
    if (!payload.isObject()) {
        error = "Invalid request";
        return false;
    }

    if (kind == "profile-load" || kind == "profile-apply" ||
        kind == "profile-delete") {
        std::string name = validProfileName(payload.find("name"));
        if (name.empty()) {
            error = "Invalid profile name";
            return false;
        }
        command = Json(Json::Object{{"cmd", Json(kind)}, {"name", Json(name)}});
        return true;
    }

    if (kind == "profile-save") {
        std::string name = validProfileName(payload.find("name"));
        if (name.empty()) {
            error = "Invalid profile name";
            return false;
        }
        const Json* nested = payload.find("profile");
        const Json& body = (nested && nested->isObject()) ? *nested : payload;
        auto channels = validChannels(body.find("channels"));
        if (channels.empty()) {
            error = "No valid channels selected";
            return false;
        }
        int brightness = 0;
        if (!clampPercent(body.find("brightness"), brightness)) {
            error = "Invalid brightness";
            return false;
        }
        Json::Object cmd{{"cmd", Json("profile-save")},
                         {"name", Json(name)},
                         {"channels", channelsJson(channels)},
                         {"brightness", Json(brightness)}};
        if (const Json* effect = body.find("effect")) {
            std::string value = validEffect(effect);
            if (value.empty()) {
                error = "Invalid effect";
                return false;
            }
            cmd["effect"] = Json(value);
        }
        if (const Json* color = body.find("color")) {
            std::string value = validColor(color);
            if (value.empty()) {
                error = "Invalid colour";
                return false;
            }
            cmd["color"] = Json(value);
        }
        if (const Json* colors = body.find("colors")) {
            auto values = validColors(colors);
            if (values.empty()) {
                error = "Invalid colours (need 2-8 hex colours)";
                return false;
            }
            cmd["colors"] = colorsJson(values);
        }
        if (!cmd.count("effect") && !cmd.count("colors")) {
            error = "Profile needs an effect or custom colours";
            return false;
        }
        if (const Json* speed = body.find("speed")) {
            int value = 0;
            if (!clampPercent(speed, value)) {
                error = "Invalid speed";
                return false;
            }
            cmd["speed"] = Json(value);
        }
        std::string engineError = addColourEngine(cmd, body);
        if (!engineError.empty()) {
            error = engineError;
            return false;
        }
        command = Json(std::move(cmd));
        return true;
    }

    if (kind == "custom-apply") {
        auto channels = validChannels(payload.find("channels"));
        if (channels.empty()) {
            error = "No valid channels selected";
            return false;
        }
        auto colors = validColors(payload.find("colors"));
        if (colors.empty()) {
            error = "Invalid colours (need 2-8 hex colours)";
            return false;
        }
        int brightness = 0;
        if (!clampPercent(payload.find("brightness"), brightness)) {
            error = "Invalid brightness";
            return false;
        }
        Json::Object cmd{{"cmd", Json("custom-apply")},
                         {"channels", channelsJson(channels)},
                         {"colors", colorsJson(colors)},
                         {"brightness", Json(brightness)}};
        if (const Json* effect = payload.find("effect")) {
            std::string value = validEffect(effect);
            static const char* allowed[] = {"custom",   "custom-rainbow",
                                            "multi-colour", "multi-color",
                                            "gradient", "per-led"};
            bool ok = false;
            for (const char* a : allowed) ok = ok || value == a;
            if (!ok) {
                error = "Invalid gradient effect";
                return false;
            }
            cmd["effect"] = Json(value);
        }
        if (const Json* speed = payload.find("speed")) {
            int value = 0;
            if (!clampPercent(speed, value)) {
                error = "Invalid speed";
                return false;
            }
            cmd["speed"] = Json(value);
        }
        std::string engineError = addColourEngine(cmd, payload);
        if (!engineError.empty()) {
            error = engineError;
            return false;
        }
        command = Json(std::move(cmd));
        return true;
    }

    if (kind == "set-led-count") {
        auto channels = validChannels(payload.find("channels"));
        if (channels.size() != 1) {
            error = "Pick exactly one header";
            return false;
        }
        int count = 0;
        if (!clampRange(payload.find("count"), 1, 120, count)) {
            error = "Invalid LED count";
            return false;
        }
        command = Json(Json::Object{{"cmd", Json("set-led-count")},
                                    {"channels", channelsJson(channels)},
                                    {"count", Json(count)}});
        return true;
    }

    if (kind == "peripheral-apply") {
        const Json* category = payload.find("category");
        const std::string cat =
            category && category->type() == Json::Type::String
                ? category->asString()
                : "";
        if (cat != "keyboard" && cat != "mouse" && cat != "headset" &&
            cat != "mousepad") {
            error = "Invalid peripheral category";
            return false;
        }
        const Json* effect = payload.find("effect");
        const std::string eff =
            effect && effect->type() == Json::Type::String ? effect->asString()
                                                           : "";
        if (eff != "static" && eff != "off") {
            error = "Peripheral SDK apply supports static/off only";
            return false;
        }
        std::string color = validColor(payload.find("color"));
        if (color.empty()) {
            error = "Invalid colour";
            return false;
        }
        int brightness = 0;
        if (!clampPercent(payload.find("brightness"), brightness)) {
            error = "Invalid brightness";
            return false;
        }
        command = Json(Json::Object{{"cmd", Json("peripheral-apply")},
                                    {"category", Json(cat)},
                                    {"effect", Json(eff)},
                                    {"color", Json(color)},
                                    {"brightness", Json(brightness)}});
        return true;
    }

    if (kind == "driver-apply") {
        // EXPERIMENTAL driver activation: exact driver/zone ids,
        // real booleans for owner-present + opt-in. The backend
        // re-checks every gate; this layer only refuses malformed
        // requests.
        auto idOk = [](const std::string& v) {
            if (v.empty() || v.size() > 64) return false;
            auto lower = [](char c) {
                return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
            };
            if (!lower(v[0])) return false;
            for (char c : v)
                if (!lower(c) && c != '-') return false;
            return true;
        };
        const Json* driverId = payload.find("driverId");
        if (!driverId || driverId->type() != Json::Type::String ||
            !idOk(driverId->asString())) {
            error = "Invalid driver id";
            return false;
        }
        std::string zoneId;
        if (const Json* zone = payload.find("zoneId")) {
            if (zone->type() != Json::Type::String ||
                (!zone->asString().empty() && !idOk(zone->asString()))) {
                error = "Invalid zone id";
                return false;
            }
            zoneId = zone->asString();
        }
        std::string effect = validEffect(payload.find("effect"));
        if (effect.empty()) {
            error = "Invalid effect";
            return false;
        }
        std::string color = validColor(payload.find("color"));
        if (color.empty() && effect != "off") {
            error = "Invalid colour";
            return false;
        }
        int brightness = 0, speed = 0, ledCount = 0;
        if (!clampPercent(payload.find("brightness"), brightness)) {
            error = "Invalid brightness";
            return false;
        }
        if (!clampPercent(payload.find("speed"), speed)) {
            error = "Invalid speed";
            return false;
        }
        const Json* led = payload.find("ledCount");
        Json zero(0);
        if (!clampRange(led ? led : &zero, 0, 1024, ledCount)) {
            error = "Invalid LED count";
            return false;
        }
        const Json* owner = payload.find("ownerPresentConfirmed");
        const Json* optIn = payload.find("experimentalOptIn");
        if (!owner || owner->type() != Json::Type::Bool || !optIn ||
            optIn->type() != Json::Type::Bool) {
            error = "Owner confirmation must be true or false";
            return false;
        }
        command = Json(Json::Object{
            {"cmd", Json("driver-apply")},
            {"driverId", Json(driverId->asString())},
            {"zoneId", Json(zoneId)},
            {"effect", Json(effect)},
            {"color", Json(color.empty() ? "#000000" : color)},
            {"brightness", Json(brightness)},
            {"speed", Json(speed)},
            {"ledCount", Json(ledCount)},
            {"ownerPresentConfirmed", Json(owner->asBool())},
            {"experimentalOptIn", Json(optIn->asBool())}});
        return true;
    }

    error = "Unknown command: " + kind;
    return false;
}

// Build the apply command (Electron nrgb:apply handler).
inline bool buildApplyCommand(const Json& payload, Json& command,
                              std::vector<std::string>& channels,
                              std::string& error) {
    if (!payload.isObject()) {
        error = "Invalid apply request";
        return false;
    }
    channels = validChannels(payload.find("channels"));
    if (channels.empty()) {
        error = "No valid channels selected";
        return false;
    }
    std::string effect = validEffect(payload.find("effect"));
    if (effect.empty()) {
        error = "Invalid effect";
        return false;
    }
    std::string color = validColor(payload.find("color"));
    if (color.empty()) {
        error = "Invalid colour";
        return false;
    }
    int brightness = 0, speed = 0;
    if (!clampPercent(payload.find("brightness"), brightness) ||
        !clampPercent(payload.find("speed"), speed)) {
        error = "Invalid brightness/speed";
        return false;
    }
    Json::Object cmd{{"cmd", Json("apply")},
                     {"channels", channelsJson(channels)},
                     {"effect", Json(effect)},
                     {"color", Json(color)},
                     {"brightness", Json(brightness)},
                     {"speed", Json(speed)}};
    std::string engineError = addColourEngine(cmd, payload);
    if (!engineError.empty()) {
        error = engineError;
        return false;
    }
    command = Json(std::move(cmd));
    return true;
}

// Keep only channel names the caller actually asked about, once.
inline std::vector<std::string> filterChannels(
    const Json* value, const std::vector<std::string>& allowed) {
    std::vector<std::string> out;
    if (!value || !value->isArray()) return out;
    for (const Json& entry : value->asArray()) {
        if (entry.type() != Json::Type::String) continue;
        const std::string& name = entry.asString();
        if (std::find(allowed.begin(), allowed.end(), name) == allowed.end())
            continue;
        if (std::find(out.begin(), out.end(), name) == out.end())
            out.push_back(name);
    }
    return out;
}

inline std::string responseError(const Json& response) {
    const Json* error = response.find("error");
    return error && error->type() == Json::Type::String ? error->asString()
                                                        : "";
}

// Shape an apply response exactly like the Electron shell: success
// needs ok:true AND at least one confirmed requested channel.
inline Json shapeApplyResult(const Json& response,
                             const std::vector<std::string>& channels,
                             std::vector<std::string>& appliedOut) {
    appliedOut = filterChannels(response.find("appliedChannels"), channels);
    const Json* okField = response.find("ok");
    const bool backendOk = okField && okField->type() == Json::Type::Bool &&
                           okField->asBool();
    const bool confirmed = backendOk && !appliedOut.empty();
    std::string error = responseError(response);
    if (!confirmed && error.empty()) {
        error = backendOk ? "Neuro Engine reported success but did not "
                            "confirm any applied channel"
                          : "Neuro Engine did not confirm the lighting change";
    }
    auto flag = [&response](const char* key) {
        const Json* v = response.find(key);
        return v && v->type() == Json::Type::Bool && v->asBool();
    };
    Json::Object result{{"ok", Json(confirmed)},
                        {"appliedChannels", channelsJson(appliedOut)},
                        {"skippedChannels",
                         channelsJson(filterChannels(
                             response.find("skippedChannels"), channels))},
                        {"safeMode", Json(flag("safeMode"))},
                        {"halted", Json(flag("halted"))}};
    result["error"] = error.empty() && confirmed ? Json() : Json(error);
    return Json(std::move(result));
}

inline Json shapeRestoreResult(const Json& response,
                               const std::vector<std::string>& channels,
                               std::vector<std::string>& restoredOut) {
    const Json* restored = response.find("restoredChannels");
    if (restored && restored->isArray()) {
        restoredOut = filterChannels(restored, channels);
    } else {
        restoredOut = filterChannels(response.find("appliedChannels"), channels);
    }
    const Json* okField = response.find("ok");
    const bool backendOk = okField && okField->type() == Json::Type::Bool &&
                           okField->asBool();
    const bool confirmed = backendOk && !restoredOut.empty();
    std::string error = responseError(response);
    if (!confirmed && error.empty()) {
        error = backendOk ? "Neuro Engine reported success but did not "
                            "confirm any restored channel"
                          : "Neuro Engine did not confirm lighting restoration";
    }
    auto flag = [&response](const char* key) {
        const Json* v = response.find(key);
        return v && v->type() == Json::Type::Bool && v->asBool();
    };
    Json::Object result{{"ok", Json(confirmed)},
                        {"restoredChannels", channelsJson(restoredOut)},
                        {"skippedChannels",
                         channelsJson(filterChannels(
                             response.find("skippedChannels"), channels))},
                        {"safeMode", Json(flag("safeMode"))},
                        {"halted", Json(flag("halted"))}};
    result["error"] = error.empty() && confirmed ? Json() : Json(error);
    return Json(std::move(result));
}

// Shape a pass-through response (profiles, custom, peripheral,
// driver, read-only views): filter channel lists to what was
// asked, and hold lighting kinds to the confirmation rule.
inline Json shapePassThroughResult(const std::string& kind,
                                   const Json& command, const Json& response,
                                   std::vector<std::string>& appliedOut) {
    Json::Object result = response.isObject() ? response.asObject()
                                              : Json::Object{};
    const Json* okField = response.find("ok");
    bool ok = okField && okField->type() == Json::Type::Bool && okField->asBool();
    std::string error = responseError(response);

    std::vector<std::string> asked;
    bool hasAsked = false;
    if (const Json* channels = command.find("channels")) {
        hasAsked = true;
        for (const Json& entry : channels->asArray())
            if (entry.type() == Json::Type::String)
                asked.push_back(entry.asString());
    }

    appliedOut.clear();
    if (const Json* applied = response.find("appliedChannels");
        applied && applied->isArray()) {
        if (hasAsked) {
            appliedOut = filterChannels(applied, asked);
        } else if (kind == "peripheral-apply") {
            const Json* category = command.find("category");
            const std::string want =
                "peripheral-" +
                (category ? category->asString() : std::string());
            for (const Json& entry : applied->asArray())
                if (entry.type() == Json::Type::String &&
                    entry.asString() == want)
                    appliedOut.push_back(want);
        } else {
            for (const Json& entry : applied->asArray())
                if (entry.type() == Json::Type::String)
                    appliedOut.push_back(entry.asString());
        }
        result["appliedChannels"] = channelsJson(appliedOut);
    }
    if (const Json* skipped = response.find("skippedChannels");
        skipped && skipped->isArray()) {
        std::vector<std::string> filtered;
        if (hasAsked) {
            filtered = filterChannels(skipped, asked);
        } else {
            for (const Json& entry : skipped->asArray())
                if (entry.type() == Json::Type::String)
                    filtered.push_back(entry.asString());
        }
        result["skippedChannels"] = channelsJson(filtered);
    }

    if (kind == "driver-apply" && ok) {
        const Json* driverId = command.find("driverId");
        const Json* applied = response.find("applied");
        bool confirmed = false;
        if (applied && applied->isArray() && driverId) {
            for (const Json& entry : applied->asArray())
                if (entry.type() == Json::Type::String &&
                    entry.asString() == driverId->asString())
                    confirmed = true;
        }
        if (!confirmed) {
            ok = false;
            if (error.empty())
                error = "Neuro Engine reported success but did not confirm "
                        "the driver applied";
        }
    }
    if ((kind == "custom-apply" || kind == "profile-apply" ||
         kind == "peripheral-apply") &&
        ok && appliedOut.empty()) {
        ok = false;
        result["appliedChannels"] = channelsJson({});
        if (error.empty())
            error = "Neuro Engine reported success but did not confirm any "
                    "applied channel";
    }
    result["ok"] = Json(ok);
    result["error"] = error.empty() ? Json() : Json(error);
    return Json(std::move(result));
}

inline bool isSafeExternalUrl(const std::string& url) {
    return url.rfind("http://", 0) == 0 || url.rfind("https://", 0) == 0;
}

}  // namespace urgb::hostbridge
