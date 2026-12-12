#include "urgb/config.hpp"
#include <algorithm>
#include <fstream>

namespace urgb {
namespace fs = std::filesystem;

bool readFile(const fs::path& path, std::string& content) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    content.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return true;
}

bool atomicWriteFile(const fs::path& path, const std::string& content, std::string& error) {
    std::error_code ec;
    if (path.has_parent_path()) fs::create_directories(path.parent_path(), ec);
    fs::path tmp = path;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) { error = "cannot open temp file"; return false; }
        out << content;
        out.flush();
        if (!out) { error = "write failed"; return false; }
    }
    // Keep previous content as .bak before replacing.
    if (fs::exists(path)) {
        fs::path bak = path; bak += ".bak";
        fs::copy_file(path, bak, fs::copy_options::overwrite_existing, ec);
    }
    fs::rename(tmp, path, ec);
    if (ec) { // Windows rename cannot overwrite in all cases
        fs::remove(path, ec);
        ec.clear();
        fs::rename(tmp, path, ec);
        if (ec) { error = "rename failed: " + ec.message(); return false; }
    }
    return true;
}

static std::string safeName(const std::string& name) {
    std::string out;
    for (char c : name)
        out += (std::isalnum((unsigned char)c) || c == '-' || c == '_' || c == ' ') ? c : '_';
    return out.empty() ? "Default" : out;
}

ProfileManager::ProfileManager(fs::path directory) : directory_(std::move(directory)) {}
fs::path ProfileManager::fileFor(const std::string& name) const {
    return directory_ / (safeName(name) + ".json");
}

bool ProfileManager::validate(const Profile& profile, std::string& error) const {
    if (profile.name.empty()) { error = "profile name empty"; return false; }
    if (profile.schemaVersion != 1) { error = "unsupported schema version"; return false; }
    for (const auto& [id, entry] : profile.devices) {
        if (id.empty()) { error = "empty device id"; return false; }
        if (entry.settings.brightness < 0 || entry.settings.brightness > 100 ||
            entry.settings.speed < 0 || entry.settings.speed > 100) {
            error = "brightness/speed out of range for " + id;
            return false;
        }
    }
    return true;
}

Json ProfileManager::toJson(const Profile& profile) {
    Json::Object devices;
    for (const auto& [id, e] : profile.devices) {
        devices[id] = Json(Json::Object{
            {"selected", Json(e.selected)},
            {"effect", Json(e.settings.effect)},
            {"color", Json(Json::Array{Json((int)e.settings.color.r),
                                       Json((int)e.settings.color.g),
                                       Json((int)e.settings.color.b)})},
            {"brightness", Json(e.settings.brightness)},
            {"speed", Json(e.settings.speed)},
            {"direction", Json(e.settings.direction)},
        });
    }
    return Json(Json::Object{
        {"schemaVersion", Json(profile.schemaVersion)},
        {"name", Json(profile.name)},
        {"devices", Json(std::move(devices))},
    });
}

bool ProfileManager::fromJson(const Json& json, Profile& out, std::string& error) {
    if (!json.isObject()) { error = "profile is not an object"; return false; }
    Profile p;
    if (auto* v = json.find("schemaVersion")) p.schemaVersion = (int)v->asNumber(1);
    if (auto* v = json.find("name")) p.name = v->asString();
    if (auto* devs = json.find("devices"); devs && devs->isObject()) {
        for (const auto& [id, e] : devs->asObject()) {
            DeviceProfileEntry entry;
            if (auto* v = e.find("selected")) entry.selected = v->asBool();
            if (auto* v = e.find("effect")) entry.settings.effect = v->asString();
            if (auto* v = e.find("brightness")) entry.settings.brightness = (int)v->asNumber(100);
            if (auto* v = e.find("speed")) entry.settings.speed = (int)v->asNumber(50);
            if (auto* v = e.find("direction")) entry.settings.direction = v->asString();
            if (auto* v = e.find("color"); v && v->isArray() && v->asArray().size() == 3) {
                auto clamp = [](double x) { return (uint8_t)std::clamp(x, 0.0, 255.0); };
                entry.settings.color = {clamp(v->asArray()[0].asNumber()),
                                        clamp(v->asArray()[1].asNumber()),
                                        clamp(v->asArray()[2].asNumber())};
            }
            p.devices[id] = entry;
        }
    }
    out = std::move(p);
    return true;
}

bool ProfileManager::save(const Profile& profile, std::string& error) {
    if (!validate(profile, error)) return false;
    return atomicWriteFile(fileFor(profile.name), toJson(profile).dump(2), error);
}

bool ProfileManager::load(const std::string& name, Profile& out, std::string& error, bool& recovered) {
    recovered = false;
    fs::path file = fileFor(name);
    std::string content;
    auto tryLoad = [&](const fs::path& f) {
        std::string text, parseError;
        if (!readFile(f, text)) return false;
        Json json;
        if (!Json::parse(text, json, parseError)) { error = parseError; return false; }
        Profile p;
        if (!fromJson(json, p, error)) return false;
        if (!validate(p, error)) return false;
        out = std::move(p);
        return true;
    };
    if (tryLoad(file)) return true;
    fs::path bak = file; bak += ".bak";
    if (tryLoad(bak)) { recovered = true; return true; }
    if (error.empty()) error = "profile not found";
    return false;
}

ConfigManager::ConfigManager(fs::path file) : file_(std::move(file)) {}

bool ConfigManager::save(const AppConfig& c, std::string& error) {
    Json json(Json::Object{
        {"schemaVersion", Json(c.schemaVersion)},
        {"startWithWindows", Json(c.startWithWindows)},
        {"minimizeToTray", Json(c.minimizeToTray)},
        {"startMinimized", Json(c.startMinimized)},
        {"automaticDetection", Json(c.automaticDetection)},
        {"automaticProfileLoading", Json(c.automaticProfileLoading)},
        {"activeProfile", Json(c.activeProfile)},
        {"logLevel", Json(c.logLevel)},
    });
    return atomicWriteFile(file_, json.dump(2), error);
}

bool ConfigManager::load(AppConfig& out, std::string& error, bool& recovered) {
    recovered = false;
    auto tryLoad = [&](const fs::path& f) {
        std::string text, parseError;
        if (!readFile(f, text)) return false;
        Json json;
        if (!Json::parse(text, json, parseError)) { error = parseError; return false; }
        AppConfig c;
        if (auto* v = json.find("schemaVersion")) c.schemaVersion = (int)v->asNumber(1);
        if (c.schemaVersion != 1) { error = "unsupported config schema"; return false; }
        if (auto* v = json.find("startWithWindows")) c.startWithWindows = v->asBool(false);
        if (auto* v = json.find("minimizeToTray")) c.minimizeToTray = v->asBool(false);
        if (auto* v = json.find("startMinimized")) c.startMinimized = v->asBool(false);
        if (auto* v = json.find("automaticDetection")) c.automaticDetection = v->asBool(true);
        if (auto* v = json.find("automaticProfileLoading")) c.automaticProfileLoading = v->asBool(true);
        if (auto* v = json.find("activeProfile")) c.activeProfile = v->asString();
        if (auto* v = json.find("logLevel")) c.logLevel = v->asString();
        out = c;
        return true;
    };
    if (tryLoad(file_)) return true;
    fs::path bak = file_; bak += ".bak";
    if (tryLoad(bak)) { recovered = true; return true; }
    return false;
}
} // namespace urgb
