#include "urgb/backend_profiles.hpp"

#include "urgb/board_lighting_driver.hpp"  // findBoardLightingEffect
#include "urgb/config.hpp"       // atomicWriteFile
#include "urgb/effects.hpp"      // parseHexColor
#include "urgb/json.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>

namespace urgb {
namespace fs = std::filesystem;
namespace {

std::string trim(const std::string& s) {
    const size_t b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return "";
    const size_t e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

bool validChannelKey(const std::string& key) {
    if (key == "onboard") return true;
    if (key.rfind("argb", 0) != 0 || key.size() <= 4 || key.size() > 6)
        return false;
    if (key[4] == '0') return false;  // canonical: argb1, not argb01
    for (size_t i = 4; i < key.size(); ++i)
        if (!std::isdigit((unsigned char)key[i])) return false;
    const int n = std::stoi(key.substr(4));
    return n >= 1 && n <= 64;
}

std::string hexOf(RgbColor c) {
    char buf[8];
    std::snprintf(buf, sizeof(buf), "#%02X%02X%02X", c.r, c.g, c.b);
    return buf;
}

Json profileToJson(const BackendProfile& p) {
    Json::Object obj;
    obj["name"] = Json(p.name);
    Json::Array channels;
    for (const auto& c : p.channels) channels.push_back(Json(c));
    obj["channels"] = Json(channels);
    obj["effect"] = Json(p.effect);
    obj["color"] = Json(hexOf(p.color));
    Json::Array colors;
    for (const auto& c : p.colors) colors.push_back(Json(hexOf(c)));
    obj["colors"] = Json(colors);
    obj["brightness"] = Json(p.brightness);
    obj["speed"] = Json(p.speed);
    // Saturation/illumination removed: written as identity only
    // so older builds reading this profile stay unchanged.
    obj["saturation"] = Json(100);
    obj["illumination"] = Json(50);
    obj["hueShift"] = Json(p.hueShift);
    obj["colourSaturation"] = Json(p.colourSaturation);
    obj["colourLightness"] = Json(p.colourLightness);
    obj["gamma"] = Json(p.gamma);
    obj["redGain"] = Json(p.redGain);
    obj["greenGain"] = Json(p.greenGain);
    obj["blueGain"] = Json(p.blueGain);
    return Json(obj);
}

bool profileFromJson(const Json& value, BackendProfile& out,
                     std::string& error) {
    if (!value.isObject()) {
        error = "profile entry is not an object";
        return false;
    }
    BackendProfile p;
    const Json* name = value.find("name");
    if (!name || name->type() != Json::Type::String) {
        error = "profile entry has no name";
        return false;
    }
    p.name = name->asString();
    const Json* channels = value.find("channels");
    if (!channels || !channels->isArray()) {
        error = "profile \"" + p.name + "\" has no channel list";
        return false;
    }
    for (const auto& c : channels->asArray()) {
        if (c.type() != Json::Type::String) {
            error = "profile \"" + p.name + "\" has a bad channel";
            return false;
        }
        p.channels.push_back(c.asString());
    }
    const Json* effect = value.find("effect");
    if (!effect || effect->type() != Json::Type::String) {
        error = "profile \"" + p.name + "\" has no effect";
        return false;
    }
    p.effect = effect->asString();
    const Json* color = value.find("color");
    if (color) {
        if (color->type() != Json::Type::String ||
            !parseHexColor(color->asString(), p.color)) {
            error = "profile \"" + p.name + "\" has a bad colour";
            return false;
        }
    }
    const Json* colors = value.find("colors");
    if (colors) {
        if (!colors->isArray()) {
            error = "profile \"" + p.name + "\" has a bad colour list";
            return false;
        }
        for (const auto& c : colors->asArray()) {
            RgbColor stop;
            if (c.type() != Json::Type::String ||
                !parseHexColor(c.asString(), stop)) {
                error = "profile \"" + p.name + "\" has a bad colour stop";
                return false;
            }
            p.colors.push_back(stop);
        }
    }
    auto percent = [&](const char* key, int fallback, int& target,
                       int lo = 0, int hi = 100) {
        const Json* v = value.find(key);
        if (!v) { target = fallback; return true; }
        if (v->type() != Json::Type::Number ||
            !std::isfinite(v->asNumber()) || v->asNumber() < lo ||
            v->asNumber() > hi ||
            std::floor(v->asNumber()) != v->asNumber()) {
            error = "profile \"" + p.name + "\" has a bad " + key;
            return false;
        }
        target = (int)v->asNumber();
        return true;
    };
    if (!percent("brightness", 100, p.brightness) ||
        !percent("speed", 50, p.speed) ||
        !percent("hueShift", 0, p.hueShift, 0, 360) ||
        !percent("colourSaturation", 50, p.colourSaturation) ||
        !percent("colourLightness", 50, p.colourLightness) ||
        !percent("gamma", 100, p.gamma, 50, 150) ||
        !percent("redGain", 100, p.redGain, 50, 150) ||
        !percent("greenGain", 100, p.greenGain, 50, 150) ||
        !percent("blueGain", 100, p.blueGain, 50, 150))
        return false;
    // Old profiles may carry saturation/illumination: ignored,
    // whatever their value, pinned to identity.
    p.saturation = 100;
    p.illumination = 50;
    if (!validateBackendProfile(p, error)) return false;
    out = std::move(p);
    return true;
}

}  // namespace

bool validateBackendProfileName(const std::string& name,
                                std::string& error) {
    const std::string trimmed = trim(name);
    if (trimmed.empty() || trimmed.size() > 80) {
        error = "Profile name must be 1 to 80 characters.";
        return false;
    }
    if (trimmed != name) {
        error = "Profile name must not start or end with spaces.";
        return false;
    }
    for (unsigned char c : name) {
        if (c < 0x20 || c == 0x7F || c == '/' || c == '\\' || c == ':') {
            error = "Profile name contains a character that is not "
                    "allowed (no path separators).";
            return false;
        }
    }
    if (name == "." || name == ".." ||
        name.find("..") != std::string::npos) {
        error = "Profile name must not contain \"..\".";
        return false;
    }
    return true;
}

bool validateBackendProfile(const BackendProfile& profile,
                            std::string& error) {
    if (!validateBackendProfileName(profile.name, error)) return false;
    if (profile.channels.empty()) {
        error = "Profile \"" + profile.name + "\" selects no channel.";
        return false;
    }
    std::set<std::string> seen;
    for (const auto& key : profile.channels) {
        if (!validChannelKey(key)) {
            error = "Profile \"" + profile.name +
                    "\" has an unknown channel \"" + key + "\".";
            return false;
        }
        if (!seen.insert(key).second) {
            error = "Profile \"" + profile.name +
                    "\" lists channel \"" + key + "\" twice.";
            return false;
        }
    }
    if (profile.effect != "custom" &&
        profile.effect != "custom-rainbow" &&
        profile.effect != "multi-colour" &&
        profile.effect != "gradient" &&
        profile.effect != "per-led" &&
        profile.effect != "comet" &&
        profile.effect != "color-cycle" &&
        profile.effect != "aurora-drift" &&
        profile.effect != "meteor-rain" &&
        profile.effect != "ocean-pulse" &&
        profile.effect != "aurora" &&
        profile.effect != "plasma" &&
        profile.effect != "fire" &&
        profile.effect != "ocean" &&
        profile.effect != "nebula" &&
        profile.effect != "comet-tail" &&
        profile.effect != "ember-glow" &&
        profile.effect != "crystal-rain" &&
        profile.effect != "solar-flare" &&
        profile.effect != "forest-mist" &&
        profile.effect != "velvet-night" &&
        !findBoardLightingEffect(profile.effect)) {
        error = "Profile \"" + profile.name + "\" has an unknown "
                "effect \"" + profile.effect + "\".";
        return false;
    }
    if ((profile.effect == "custom" ||
         profile.effect == "custom-rainbow" ||
         profile.effect == "multi-colour" ||
         profile.effect == "gradient" ||
         profile.effect == "per-led") &&
        (profile.colors.size() < 2 || profile.colors.size() > 8)) {
        error = "Custom profile \"" + profile.name +
                "\" needs 2 to 8 colour stops.";
        return false;
    }
    if (profile.brightness < 0 || profile.brightness > 100 ||
        profile.speed < 0 || profile.speed > 100 ||
        profile.hueShift < 0 || profile.hueShift > 360 ||
        profile.colourSaturation < 0 || profile.colourSaturation > 100 ||
        profile.colourLightness < 0 || profile.colourLightness > 100 ||
        profile.gamma < 50 || profile.gamma > 150 ||
        profile.redGain < 50 || profile.redGain > 150 ||
        profile.greenGain < 50 || profile.greenGain > 150 ||
        profile.blueGain < 50 || profile.blueGain > 150) {
        error = "Profile \"" + profile.name +
                "\" brightness/speed must be 0 to 100.";
        return false;
    }
    return true;
}

bool BackendProfileStore::readAll(std::vector<BackendProfile>& out,
                                  std::string& error) const {
    out.clear();
    std::error_code ec;
    const fs::path file = filePath();
    if (!fs::exists(file, ec)) return true;  // no profiles yet: honest empty
    // Bounded read: a profile file is a few hundred bytes per
    // profile; anything past 1 MiB / 512 profiles is corrupt or
    // hostile, and must not be loaded into memory unbounded.
    const auto fileSize = fs::file_size(file, ec);
    if (!ec && fileSize > 1024 * 1024) {
        error = "Profile file is too large (" + file.string() +
                "); nothing was loaded or changed.";
        return false;
    }
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        error = "Profile file could not be read: " + file.string();
        return false;
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    Json root;
    std::string parseError;
    if (!Json::parse(buffer.str(), root, parseError) || !root.isObject()) {
        error = "Profile file is corrupt (" + file.string() +
                "); nothing was loaded or changed.";
        return false;
    }
    const Json* profiles = root.find("profiles");
    if (!profiles || !profiles->isArray()) {
        error = "Profile file is corrupt (" + file.string() +
                "): no profile list; nothing was loaded or changed.";
        return false;
    }
    if (profiles->asArray().size() > 512) {
        error = "Profile file has too many profiles (" +
                file.string() + "); nothing was loaded or changed.";
        return false;
    }
    std::set<std::string> names;
    for (const auto& entry : profiles->asArray()) {
        BackendProfile profile;
        std::string entryError;
        if (!profileFromJson(entry, profile, entryError)) {
            error = "Profile file is corrupt (" + file.string() +
                    "): " + entryError +
                    "; nothing was loaded or changed.";
            out.clear();
            return false;
        }
        if (!names.insert(profile.name).second) {
            error = "Profile file is corrupt (" + file.string() +
                    "): duplicate profile \"" + profile.name +
                    "\"; nothing was loaded or changed.";
            out.clear();
            return false;
        }
        out.push_back(std::move(profile));
    }
    std::sort(out.begin(), out.end(),
              [](const BackendProfile& a, const BackendProfile& b) {
                  return a.name < b.name;
              });
    return true;
}

bool BackendProfileStore::writeAll(
    const std::vector<BackendProfile>& profiles, std::string& error) {
    Json::Array array;
    for (const auto& p : profiles) array.push_back(profileToJson(p));
    Json::Object root;
    root["profiles"] = Json(array);
    // Atomic temp+rename; a failed write leaves the old file intact.
    if (!atomicWriteFile(filePath(), Json(root).dump(2) + "\n", error)) {
        error = "Profile file could not be saved: " + error;
        return false;
    }
    return true;
}

bool BackendProfileStore::list(std::vector<BackendProfile>& out,
                               std::string& error) const {
    return readAll(out, error);
}

bool BackendProfileStore::load(const std::string& name,
                               BackendProfile& out,
                               std::string& error) const {
    if (!validateBackendProfileName(name, error)) return false;
    std::vector<BackendProfile> profiles;
    if (!readAll(profiles, error)) return false;
    for (const auto& p : profiles)
        if (p.name == name) { out = p; return true; }
    error = "Profile \"" + name + "\" was not found.";
    return false;
}

bool BackendProfileStore::save(const BackendProfile& profile,
                               std::string& error) {
    if (!validateBackendProfile(profile, error)) return false;
    std::vector<BackendProfile> profiles;
    if (!readAll(profiles, error)) return false;  // corrupt: change nothing
    bool replaced = false;
    for (auto& p : profiles)
        if (p.name == profile.name) { p = profile; replaced = true; }
    if (!replaced && profiles.size() >= 512) {
        error = "Profile limit reached (512); delete a profile "
                "first. Nothing was changed.";
        return false;
    }
    if (!replaced) profiles.push_back(profile);
    std::sort(profiles.begin(), profiles.end(),
              [](const BackendProfile& a, const BackendProfile& b) {
                  return a.name < b.name;
              });
    return writeAll(profiles, error);
}

bool BackendProfileStore::remove(const std::string& name,
                                 std::string& error) {
    if (!validateBackendProfileName(name, error)) return false;
    std::vector<BackendProfile> profiles;
    if (!readAll(profiles, error)) return false;
    const size_t before = profiles.size();
    profiles.erase(std::remove_if(profiles.begin(), profiles.end(),
                                  [&](const BackendProfile& p) {
                                      return p.name == name;
                                  }),
                   profiles.end());
    if (profiles.size() == before) {
        error = "Profile \"" + name + "\" was not found.";
        return false;
    }
    return writeAll(profiles, error);
}

}  // namespace urgb
