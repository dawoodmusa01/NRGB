#pragma once
#include "urgb/json.hpp"
#include "urgb/types.hpp"
#include <filesystem>
#include <map>
#include <string>

namespace urgb {

// Atomic JSON file: write temp, fsync-ish flush, rename over target.
// Keeps one .bak of the previous valid content for recovery.
bool atomicWriteFile(const std::filesystem::path& path, const std::string& content, std::string& error);
// updateBackup=false: maujooda .bak ko haath nahi lagta. Corrupt main
// file ke upar save/repair karte waqt lazmi hai, warna atomic write
// corrupt content ko achhi .bak par copy karke recovery khatam kar dega.
bool atomicWriteFile(const std::filesystem::path& path, const std::string& content,
                     std::string& error, bool updateBackup);
bool readFile(const std::filesystem::path& path, std::string& content);

struct DeviceProfileEntry {
    bool selected = false;
    EffectSettings settings;
};

struct Profile {
    std::string name = "Default";
    int schemaVersion = 1;
    std::map<std::string, DeviceProfileEntry> devices;
};

class ProfileManager {
public:
    explicit ProfileManager(std::filesystem::path directory);
    bool save(const Profile& profile, std::string& error);
    // Corrupt main file falls back to .bak; recovered flag says so.
    bool load(const std::string& name, Profile& out, std::string& error, bool& recovered);
    bool validate(const Profile& profile, std::string& error) const;
    static Json toJson(const Profile& profile);
    static bool fromJson(const Json& json, Profile& out, std::string& error);
private:
    std::filesystem::path directory_;
    std::filesystem::path fileFor(const std::string& name) const;
};

struct AppConfig {
    int schemaVersion = 1;
    bool startWithWindows = false;  // optional, default OFF (Dawood ka order)
    bool minimizeToTray = false;
    bool startMinimized = false;
    bool automaticDetection = true;
    bool automaticProfileLoading = true;
    std::string activeProfile = "Default";
    std::string logLevel = "info";
};

class ConfigManager {
public:
    explicit ConfigManager(std::filesystem::path file);
    bool save(const AppConfig& config, std::string& error);
    bool load(AppConfig& out, std::string& error, bool& recovered);
private:
    std::filesystem::path file_;
};

} // namespace urgb
