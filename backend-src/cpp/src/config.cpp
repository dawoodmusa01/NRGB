#include "urgb/config.hpp"
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <random>
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace urgb {
namespace fs = std::filesystem;

bool readFile(const fs::path& path, std::string& content) {
    std::error_code ec;
    // Directory/symlink-to-directory ya dev file parhna mana hai; size
    // ki hadd bhi hai taake corrupt/huge file memory na kha jaye.
    if (!fs::is_regular_file(path, ec)) return false;
    auto size = fs::file_size(path, ec);
    if (ec || size > 16u * 1024u * 1024u) return false;
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    content.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return !in.bad();
}

namespace {
// Har write ka apna temp naam: do writers ek hi .tmp par takra kar
// ek doosre ka aadha content rename nahi kar sakte, aur pehle se rakha
// hua symlink temp bhi istemal nahi hota (naam andaza nahi lagta).
fs::path uniqueTempPath(const fs::path& path) {
    static std::atomic<unsigned long long> counter{0};
    static const unsigned long long seed = [] {
        std::random_device rd;
        return ((unsigned long long)rd() << 32) ^ rd();
    }();
    char suffix[64];
    std::snprintf(suffix, sizeof suffix, ".tmp-%llx-%llu",
                  (unsigned long long)seed,
                  (unsigned long long)++counter);
    fs::path tmp = path;
    tmp += suffix;
    return tmp;
}

bool writeAndSync(const fs::path& tmp, const std::string& content, std::string& error) {
#if defined(_WIN32)
    HANDLE h = CreateFileW(tmp.wstring().c_str(), GENERIC_WRITE, 0, nullptr,
                           CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        error = "cannot create temp file, Win32 error " +
                std::to_string(GetLastError());
        return false;
    }
    size_t written = 0;
    while (written < content.size()) {
        DWORD chunk = 0;
        DWORD want = (DWORD)std::min<size_t>(content.size() - written, 1u << 20);
        if (!WriteFile(h, content.data() + written, want, &chunk, nullptr) ||
            chunk == 0) {
            error = "write failed, Win32 error " + std::to_string(GetLastError());
            CloseHandle(h);
            return false;
        }
        written += chunk;
    }
    // FlushFileBuffers: rename se pehle content disk par pakka ho,
    // warna power jaane par khaali/aadhi file reh sakti hai.
    if (!FlushFileBuffers(h)) {
        error = "flush failed, Win32 error " + std::to_string(GetLastError());
        CloseHandle(h);
        return false;
    }
    CloseHandle(h);
    return true;
#else
    int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
    if (fd < 0) { error = "cannot create temp file"; return false; }
    size_t written = 0;
    while (written < content.size()) {
        ssize_t n = ::write(fd, content.data() + written, content.size() - written);
        if (n <= 0) { error = "write failed"; ::close(fd); return false; }
        written += (size_t)n;
    }
    if (::fsync(fd) != 0) { error = "fsync failed"; ::close(fd); return false; }
    ::close(fd);
    return true;
#endif
}

bool renameOver(const fs::path& tmp, const fs::path& path, std::string& error) {
#if defined(_WIN32)
    // MoveFileEx REPLACE_EXISTING atomic hai; purana remove+rename
    // raasta crash par file ghayab kar sakta tha, woh hata diya.
    if (!MoveFileExW(tmp.wstring().c_str(), path.wstring().c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        error = "rename failed, Win32 error " + std::to_string(GetLastError());
        return false;
    }
    return true;
#else
    std::error_code ec;
    fs::rename(tmp, path, ec);
    if (ec) { error = "rename failed: " + ec.message(); return false; }
    return true;
#endif
}
} // namespace

bool atomicWriteFile(const fs::path& path, const std::string& content,
                     std::string& error) {
    return atomicWriteFile(path, content, error, true);
}

bool atomicWriteFile(const fs::path& path, const std::string& content,
                     std::string& error, bool updateBackup) {
    std::error_code ec;
    if (path.empty()) { error = "empty path"; return false; }
    if (path.has_parent_path()) {
        fs::create_directories(path.parent_path(), ec);
        if (ec && !fs::is_directory(path.parent_path(), ec)) {
            error = "cannot create directory: " + ec.message();
            return false;
        }
    }
    // Target symlink ho to us ke peeche likhna mana hai (path traversal
    // / link attack): link hata kar asal file ki jagah nahi lete.
    if (fs::is_symlink(path, ec)) {
        error = "target is a symlink; refusing to write through it";
        return false;
    }
    fs::path tmp = uniqueTempPath(path);
    if (!writeAndSync(tmp, content, error)) {
        fs::remove(tmp, ec);
        return false;
    }
    // Keep previous content as .bak before replacing. Backup fail ho
    // to save bhi fail: chup chaap bina backup aage nahi barhte.
    if (updateBackup && fs::exists(path, ec) && !fs::is_symlink(path, ec)) {
        fs::path bak = path; bak += ".bak";
        if (fs::is_symlink(bak, ec)) {
            error = "backup path is a symlink; refusing";
            fs::remove(tmp, ec);
            return false;
        }
        fs::copy_file(path, bak, fs::copy_options::overwrite_existing, ec);
        if (ec) {
            error = "backup failed: " + ec.message();
            fs::remove(tmp, ec);
            return false;
        }
    }
    if (!renameOver(tmp, path, error)) {
        fs::remove(tmp, ec);
        return false;
    }
    return true;
}

// Profile naam file naam banta hai. Sirf wohi naam qabool hai jo
// safeName se badle baghair file bane, warna do alag naam ("a.b" aur
// "a_b") ek hi file par takra kar ek doosre ko overwrite kar dete.
// Windows reserved naam (CON/PRN/AUX/NUL/COM1../LPT1..) bhi mana hain.
static bool validProfileName(const std::string& name, std::string& error) {
    if (name.empty() || name.size() > 64) {
        error = "profile name empty or too long"; return false;
    }
    if (name.front() == ' ' || name.back() == ' ' || name.back() == '.') {
        error = "profile name may not start/end with space or end with dot";
        return false;
    }
    for (char c : name) {
        unsigned char u = (unsigned char)c;
        if (!(std::isalnum(u) || c == '-' || c == '_' || c == ' ')) {
            error = "profile name has a character that cannot be a file name";
            return false;
        }
    }
    std::string upper;
    for (char c : name) upper += (char)std::toupper((unsigned char)c);
    static const char* reserved[] = {"CON","PRN","AUX","NUL",
        "COM1","COM2","COM3","COM4","COM5","COM6","COM7","COM8","COM9",
        "LPT1","LPT2","LPT3","LPT4","LPT5","LPT6","LPT7","LPT8","LPT9"};
    for (const char* r : reserved)
        if (upper == r) { error = "profile name is reserved by Windows"; return false; }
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
    if (!validProfileName(profile.name, error)) return false;
    if (profile.schemaVersion != 1) { error = "unsupported schema version"; return false; }
    for (const auto& [id, entry] : profile.devices) {
        if (id.empty() || id.size() > 128) { error = "bad device id"; return false; }
        for (char c : id)
            if ((unsigned char)c < 0x20) { error = "bad device id"; return false; }
        if (entry.settings.effect.empty() || entry.settings.effect.size() > 64) {
            error = "bad effect for " + id; return false;
        }
        if (entry.settings.direction != "forward" &&
            entry.settings.direction != "reverse" &&
            entry.settings.direction != "alternate") {
            error = "unknown direction for " + id; return false;
        }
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

namespace {
// Sakht type jaanch: ghalat type wali value chup chaap default nahi
// banti (masalan brightness:"abc" pehle 100 ban jata tha).
bool jsonInt(const Json* v, int& out) {
    if (!v || v->type() != Json::Type::Number) return false;
    double d = v->asNumber();
    if (d != std::floor(d) || d < -1000000 || d > 1000000) return false;
    out = (int)d;
    return true;
}
bool jsonBool(const Json* v, bool& out) {
    if (!v || v->type() != Json::Type::Bool) return false;
    out = v->asBool();
    return true;
}
bool jsonString(const Json* v, std::string& out) {
    if (!v || v->type() != Json::Type::String) return false;
    out = v->asString();
    return true;
}
} // namespace

bool ProfileManager::fromJson(const Json& json, Profile& out, std::string& error) {
    if (!json.isObject()) { error = "profile is not an object"; return false; }
    Profile p;
    if (const Json* v = json.find("schemaVersion")) {
        if (!jsonInt(v, p.schemaVersion)) { error = "schemaVersion is not an integer"; return false; }
    }
    if (const Json* v = json.find("name")) {
        if (!jsonString(v, p.name)) { error = "name is not a string"; return false; }
    }
    if (const Json* devs = json.find("devices")) {
        if (!devs->isObject()) { error = "devices is not an object"; return false; }
        for (const auto& [id, e] : devs->asObject()) {
            if (!e.isObject()) { error = "device entry is not an object: " + id; return false; }
            DeviceProfileEntry entry;
            if (const Json* v = e.find("selected"))
                if (!jsonBool(v, entry.selected)) { error = "selected is not a bool: " + id; return false; }
            if (const Json* v = e.find("effect"))
                if (!jsonString(v, entry.settings.effect)) { error = "effect is not a string: " + id; return false; }
            if (const Json* v = e.find("brightness"))
                if (!jsonInt(v, entry.settings.brightness)) { error = "brightness is not an integer: " + id; return false; }
            if (const Json* v = e.find("speed"))
                if (!jsonInt(v, entry.settings.speed)) { error = "speed is not an integer: " + id; return false; }
            if (const Json* v = e.find("direction"))
                if (!jsonString(v, entry.settings.direction)) { error = "direction is not a string: " + id; return false; }
            if (const Json* v = e.find("color")) {
                if (!v->isArray() || v->asArray().size() != 3) {
                    error = "color is not [r,g,b]: " + id; return false;
                }
                int rgb[3];
                for (int i = 0; i < 3; ++i)
                    if (!jsonInt(&v->asArray()[i], rgb[i]) || rgb[i] < 0 || rgb[i] > 255) {
                        error = "color channel out of range: " + id; return false;
                    }
                entry.settings.color = {(uint8_t)rgb[0], (uint8_t)rgb[1], (uint8_t)rgb[2]};
            }
            p.devices[id] = entry;
        }
    }
    out = std::move(p);
    return true;
}

bool ProfileManager::save(const Profile& profile, std::string& error) {
    if (!validate(profile, error)) return false;
    fs::path file = fileFor(profile.name);
    // Maujooda main file corrupt ho to usay .bak par copy karna achhi
    // recovery ko khatam kar dega; us surat mein .bak mehfooz rakho.
    bool updateBackup = true;
    std::string existing;
    if (readFile(file, existing)) {
        Json json; std::string parseError; Profile old; std::string oldError;
        updateBackup = Json::parse(existing, json, parseError) &&
                       fromJson(json, old, oldError) && validate(old, oldError);
    }
    return atomicWriteFile(file, toJson(profile).dump(2), error, updateBackup);
}

bool ProfileManager::load(const std::string& name, Profile& out, std::string& error, bool& recovered) {
    recovered = false;
    if (!validProfileName(name, error)) return false;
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
        if (p.name != name) {
            error = "profile file contains a different profile name";
            return false;
        }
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
    if (c.schemaVersion != 1) { error = "unsupported config schema"; return false; }
    if (!validProfileName(c.activeProfile, error)) return false;
    if (c.logLevel != "debug" && c.logLevel != "info" &&
        c.logLevel != "warning" && c.logLevel != "warn" &&
        c.logLevel != "error") {
        error = "unknown log level: " + c.logLevel; return false;
    }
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
        if (!json.isObject()) { error = "config is not an object"; return false; }
        AppConfig c;
        auto getBool = [&](const char* key, bool& dst) {
            const Json* v = json.find(key);
            if (!v) return true;
            if (!jsonBool(v, dst)) { error = std::string(key) + " is not a bool"; return false; }
            return true;
        };
        if (const Json* v = json.find("schemaVersion"))
            if (!jsonInt(v, c.schemaVersion)) { error = "schemaVersion is not an integer"; return false; }
        if (c.schemaVersion != 1) { error = "unsupported config schema"; return false; }
        if (!getBool("startWithWindows", c.startWithWindows) ||
            !getBool("minimizeToTray", c.minimizeToTray) ||
            !getBool("startMinimized", c.startMinimized) ||
            !getBool("automaticDetection", c.automaticDetection) ||
            !getBool("automaticProfileLoading", c.automaticProfileLoading))
            return false;
        if (const Json* v = json.find("activeProfile"))
            if (!jsonString(v, c.activeProfile)) { error = "activeProfile is not a string"; return false; }
        if (const Json* v = json.find("logLevel"))
            if (!jsonString(v, c.logLevel)) { error = "logLevel is not a string"; return false; }
        if (!validProfileName(c.activeProfile, error)) return false;
        out = c;
        return true;
    };
    if (tryLoad(file_)) return true;
    fs::path bak = file_; bak += ".bak";
    if (tryLoad(bak)) { recovered = true; return true; }
    return false;
}
} // namespace urgb
