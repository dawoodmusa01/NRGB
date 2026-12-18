#include "urgb/profiles.hpp"
#include "urgb/board_lighting_driver.hpp"
#include "urgb/effects.hpp"
#include <algorithm>
#include <cctype>

namespace urgb {
namespace fs = std::filesystem;

namespace {

// config.cpp ke safeName jaisa hi mapping, taake ProfileManager ki file
// aur yahan ki file hamesha ek hi ho.
std::string safeName(const std::string& name) {
    std::string out;
    for (char c : name)
        out += (std::isalnum((unsigned char)c) || c == '-' || c == '_' || c == ' ')
                   ? c
                   : '_';
    return out.empty() ? "Default" : out;
}

std::string trimmed(const std::string& s) {
    size_t b = 0, e = s.size();
    while (b < e && std::isspace((unsigned char)s[b])) ++b;
    while (e > b && std::isspace((unsigned char)s[e - 1])) --e;
    return s.substr(b, e - b);
}

bool knownEffect(const std::string& effect) {
    const auto& catalogue = effectCatalogue();
    if (std::find(catalogue.begin(), catalogue.end(), effect) != catalogue.end())
        return true;
    // Dashboard (ui_model) ke naam jo catalogue se alag hain; profile mein
    // ye bhi aa sakte hain, inhein reject karna purana profile tor dega.
    static const char* dashboard[] = {"spectrum-cycle", "flashing", "chase"};
    for (const char* e : dashboard)
        if (effect == e) return true;
    // motherboard lighting controller ke asal mode naam bhi profile mein aa sakte hain.
    return findBoardLightingEffect(effect) != nullptr;
}

bool knownDirection(const std::string& d) {
    // Safety layer se bilkul wohi fehrist: profile pass ho kar apply
    // par refuse hona (aur device trip hona) durust nahi tha.
    return d == "forward" || d == "reverse" || d == "alternate";
}

} // namespace

bool validateProfileName(const std::string& name, std::string& error) {
    std::string t = trimmed(name);
    if (t.empty()) { error = "profile name empty hai"; return false; }
    if (t != name) { error = "profile name must not start or end with a space"; return false; }
    if (name.size() > 64) { error = "profile name 64 characters se lamba hai"; return false; }
    if (name.back() == '.') { error = "profile name must not end with a dot"; return false; }
    // Sirf wohi characters jo file naam mein baghair badle jaate hain:
    // warna "a.b" aur "a_b" ek hi file par takra kar overwrite karte.
    for (char c : name) {
        unsigned char u = (unsigned char)c;
        if (!(std::isalnum(u) || c == '-' || c == '_' || c == ' ')) {
            error = "profile name contains a character that is not allowed: ";
            error += c;
            return false;
        }
    }
    std::string upper;
    for (char c : name) upper += (char)std::toupper((unsigned char)c);
    static const char* reserved[] = {"CON","PRN","AUX","NUL",
        "COM1","COM2","COM3","COM4","COM5","COM6","COM7","COM8","COM9",
        "LPT1","LPT2","LPT3","LPT4","LPT5","LPT6","LPT7","LPT8","LPT9"};
    for (const char* r : reserved)
        if (upper == r) { error = "ye naam Windows reserved hai"; return false; }
    return true;
}

bool validateProfileStrict(const Profile& profile, std::string& error) {
    if (!validateProfileName(profile.name, error)) return false;
    if (profile.schemaVersion != 1) {
        error = "unsupported profile schema version";
        return false;
    }
    for (const auto& [id, entry] : profile.devices) {
        if (id.empty() || id.size() > 128) { error = "bad device id"; return false; }
        for (char ch : id)
            if ((unsigned char)ch < 0x20) { error = "bad device id"; return false; }
        const EffectSettings& s = entry.settings;
        if (!knownEffect(s.effect)) {
            error = "unknown effect '" + s.effect + "' for " + id;
            return false;
        }
        if (s.brightness < 0 || s.brightness > 100) {
            error = "brightness out of range for " + id;
            return false;
        }
        if (s.speed < 0 || s.speed > 100) {
            error = "speed out of range for " + id;
            return false;
        }
        if (!knownDirection(s.direction)) {
            error = "unknown direction '" + s.direction + "' for " + id;
            return false;
        }
    }
    return true;
}

ProfileStore::ProfileStore(fs::path directory)
    : directory_(std::move(directory)), manager_(directory_) {}

fs::path ProfileStore::fileFor(const std::string& name) const {
    return directory_ / (safeName(name) + ".json");
}

fs::path ProfileStore::defaultMarkerFile() const {
    return directory_ / "default-profile.txt";
}

bool ProfileStore::exists(const std::string& name) const {
    std::error_code ec;
    return fs::exists(fileFor(name), ec);
}

bool ProfileStore::list(std::vector<ProfileInfo>& out,
                        std::vector<std::string>& warnings,
                        const std::string& activeProfile) const {
    out.clear();
    warnings.clear();
    std::error_code ec;
    fs::create_directories(directory_, ec);
    if (ec && !fs::is_directory(directory_, ec)) {
        warnings.push_back("profile directory nahi ban saka: " + ec.message());
        return false;
    }
    std::string def = defaultProfile();
    for (const auto& entry : fs::directory_iterator(directory_, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        fs::path path = entry.path();
        if (path.extension() != ".json") continue;  // .bak/.tmp/marker skip
        std::string stem = path.stem().string();
        Profile profile;
        std::string error;
        bool recovered = false;
        if (!manager_.load(stem, profile, error, recovered)) {
            warnings.push_back(stem + ": " + error);
            continue;
        }
        bool duplicate = false;
        for (const auto& prev : out)
            if (prev.name == profile.name) duplicate = true;
        if (duplicate) {
            warnings.push_back(stem + ": duplicate profile name '" +
                               profile.name + "', skip");
            continue;
        }
        ProfileInfo info;
        info.name = profile.name;
        info.isDefault = profile.name == def;
        info.isActive = !activeProfile.empty() && profile.name == activeProfile;
        info.deviceCount = (int)profile.devices.size();
        info.selectedCount = 0;
        for (const auto& [id, e] : profile.devices)
            if (e.selected) ++info.selectedCount;
        info.recoveredFromBackup = recovered;
        out.push_back(std::move(info));
    }
    std::sort(out.begin(), out.end(),
              [](const ProfileInfo& a, const ProfileInfo& b) { return a.name < b.name; });
    return true;
}

bool ProfileStore::create(const std::string& name, std::string& error) {
    Profile profile;
    profile.name = name;
    return createFrom(name, profile, error);
}

bool ProfileStore::createFrom(const std::string& name, const Profile& profile,
                              std::string& error) {
    if (!validateProfileName(name, error)) return false;
    if (exists(name)) { error = "a profile with that name already exists: " + name; return false; }
    Profile copy = profile;
    copy.name = name;
    if (!validateProfileStrict(copy, error)) return false;
    return manager_.save(copy, error);
}

bool ProfileStore::save(const Profile& profile, std::string& error) {
    if (!validateProfileStrict(profile, error)) return false;
    return manager_.save(profile, error);
}

bool ProfileStore::load(const std::string& name, Profile& out, std::string& error,
                        bool& recovered) const {
    if (!manager_.load(name, out, error, recovered)) return false;
    // .bak se recover hua ho tab bhi sakht validation lazmi hai.
    if (!validateProfileStrict(out, error)) return false;
    return true;
}

bool ProfileStore::rename(const std::string& oldName, const std::string& newName,
                          std::string& error) {
    if (!validateProfileName(newName, error)) return false;
    if (oldName == newName) { error = "naya naam purana wala hi hai"; return false; }
    if (!exists(oldName)) { error = "profile not found: " + oldName; return false; }
    if (exists(newName)) { error = "a profile with that name already exists: " + newName; return false; }
    Profile profile;
    bool recovered = false;
    if (!load(oldName, profile, error, recovered)) return false;
    bool wasDefault = defaultProfile() == oldName;
    profile.name = newName;
    // Pehle naya naam atomic save, phir default marker, aakhir mein
    // purani file. Koi kadam fail ho to purana profile mehfooz hai
    // aur error saaf batata hai ke kya hua.
    if (!manager_.save(profile, error)) return false;
    if (wasDefault) {
        std::string markerError;
        if (!setDefault(newName, markerError)) {
            error = "naya profile save ho gaya lekin default marker update "
                    "nahi hua, purana profile bhi maujood hai: " + markerError;
            return false;
        }
    }
    std::error_code ec;
    if (!fs::remove(fileFor(oldName), ec)) {
        error = "the new profile was saved but the old file could not be "
                "deleted (both exist): " + ec.message();
        return false;
    }
    fs::path oldBak = fileFor(oldName);
    oldBak += ".bak";
    fs::remove(oldBak, ec);
    return true;
}

bool ProfileStore::duplicate(const std::string& source, const std::string& newName,
                             std::string& error) {
    Profile profile;
    bool recovered = false;
    if (!load(source, profile, error, recovered)) return false;
    return createFrom(newName, profile, error);
}

bool ProfileStore::remove(const std::string& name, std::string& error) {
    if (!validateProfileName(name, error)) return false;
    if (!exists(name)) { error = "profile not found: " + name; return false; }
    if (defaultProfile() == name) {
        error = "the default profile cannot be deleted; make another profile the default first";
        return false;
    }
    std::error_code ec;
    if (!fs::remove(fileFor(name), ec)) {
        error = "profile file could not be deleted: " + ec.message();
        return false;
    }
    fs::path bak = fileFor(name);
    bak += ".bak";
    fs::remove(bak, ec);
    return true;
}

bool ProfileStore::importProfile(const fs::path& sourceFile, bool overwrite,
                                 std::string& importedName, std::string& error) {
    std::string text;
    if (!readFile(sourceFile, text)) {
        error = "import file could not be read: " + sourceFile.string();
        return false;
    }
    Json json;
    if (!Json::parse(text, json, error)) {
        error = "import file is not valid JSON: " + error;
        return false;
    }
    Profile profile;
    if (!ProfileManager::fromJson(json, profile, error)) return false;
    if (!validateProfileStrict(profile, error)) return false;
    if (!overwrite && exists(profile.name)) {
        error = "a profile with that name already exists: " + profile.name;
        return false;
    }
    if (!manager_.save(profile, error)) return false;
    importedName = profile.name;
    return true;
}

bool ProfileStore::exportProfile(const std::string& name,
                                 const fs::path& destinationFile,
                                 std::string& error) const {
    Profile profile;
    bool recovered = false;
    if (!load(name, profile, error, recovered)) return false;
    // Export apni hi profile directory ke andar kisi profile/marker
    // file par nahi hoga, warna export doosra profile kha jayega.
    std::error_code ec;
    fs::path destAbs = fs::absolute(destinationFile, ec);
    fs::path dirAbs = fs::absolute(directory_, ec);
    if (!ec && destAbs.parent_path() == dirAbs) {
        error = "export destination must not be inside the profile directory";
        return false;
    }
    return atomicWriteFile(destinationFile,
                           ProfileManager::toJson(profile).dump(2), error);
}

bool ProfileStore::setDefault(const std::string& name, std::string& error) {
    if (!validateProfileName(name, error)) return false;
    if (!exists(name)) { error = "profile not found: " + name; return false; }
    return atomicWriteFile(defaultMarkerFile(), name + "\n", error);
}

std::string ProfileStore::defaultProfile() const {
    std::string text;
    if (readFile(defaultMarkerFile(), text)) {
        std::string name = trimmed(text);
        if (!name.empty() && exists(name)) return name;
    }
    if (exists("Default")) return "Default";
    return "";
}

bool ProfileStore::ensureDefault(std::string& error) {
    std::string def = defaultProfile();
    if (!def.empty()) return true;
    if (!exists("Default") && !create("Default", error)) return false;
    return setDefault("Default", error);
}

bool ProfileStore::backup(const std::string& name, std::string& error) const {
    fs::path file = fileFor(name);
    if (!exists(name)) { error = "profile not found: " + name; return false; }
    // Backup sirf valid profile ka banta hai, corrupt file .bak ko
    // kharab nahi kar sakti.
    Profile profile;
    bool recovered = false;
    if (!load(name, profile, error, recovered)) return false;
    fs::path bak = file;
    bak += ".bak";
    if (recovered) {
        // Main file corrupt hai aur profile .bak se aaya hai: corrupt
        // main ko .bak par copy karna recovery khatam kar dega.
        // Recovered profile ko hi backup mein likho, .bak ki .bak
        // bhi nahi banegi.
        return atomicWriteFile(bak, ProfileManager::toJson(profile).dump(2),
                               error, false);
    }
    std::string content;
    if (!readFile(file, content)) { error = "profile file could not be read"; return false; }
    return atomicWriteFile(bak, content, error, false);
}

bool ProfileStore::repairFromBackup(const std::string& name, bool& repaired,
                                    std::string& error) const {
    repaired = false;
    Profile profile;
    bool recovered = false;
    if (!load(name, profile, error, recovered)) return false;
    if (!recovered) return true;  // main file theek hai
    // Recovered profile ko atomic write se main file mein wapas likho.
    if (!manager_.save(profile, error)) return false;
    repaired = true;
    return true;
}

// --- Shutdown ----------------------------------------------------------

const char* toString(ShutdownStep step) {
    switch (step) {
        case ShutdownStep::CancelQueuedWrites: return "cancel-queued-writes";
        case ShutdownStep::SaveActiveProfile: return "save-active-profile";
        case ShutdownStep::SaveAppConfig: return "save-app-config";
        case ShutdownStep::ReleaseOwnership: return "release-ownership";
        case ShutdownStep::FlushLog: return "flush-log";
    }
    return "unknown";
}

ShutdownSavePlan makeShutdownSavePlan(const std::string& activeProfile,
                                      bool profileDirty) {
    ShutdownSavePlan plan;
    plan.activeProfile = activeProfile;
    plan.profileDirty = profileDirty;
    plan.steps = {ShutdownStep::CancelQueuedWrites, ShutdownStep::SaveActiveProfile,
                  ShutdownStep::SaveAppConfig, ShutdownStep::ReleaseOwnership,
                  ShutdownStep::FlushLog};
    return plan;
}

ShutdownReport executeShutdownSave(const ShutdownSavePlan& plan, ProfileStore& store,
                                   const Profile* profile,
                                   ConfigManager* configManager,
                                   const AppConfig* config,
                                   const ShutdownCallbacks& callbacks) {
    ShutdownReport report;
    for (ShutdownStep step : plan.steps) {
        std::string error;
        bool attempted = true;
        bool ok = true;
        try {
        switch (step) {
            case ShutdownStep::CancelQueuedWrites:
                if (callbacks.cancelQueuedWrites) callbacks.cancelQueuedWrites();
                else attempted = false;
                break;
            case ShutdownStep::SaveActiveProfile:
                if (profile) ok = store.save(*profile, error);
                else attempted = false;
                break;
            case ShutdownStep::SaveAppConfig:
                if (configManager && config) ok = configManager->save(*config, error);
                else attempted = false;
                break;
            case ShutdownStep::ReleaseOwnership:
                if (callbacks.releaseOwnership) callbacks.releaseOwnership();
                else attempted = false;
                break;
            case ShutdownStep::FlushLog:
                if (callbacks.flushLog) callbacks.flushLog();
                else attempted = false;
                break;
        }
        } catch (const std::exception& e) {
            // Ek step ka exception baaki steps (ownership release
            // samet) nahi rokega.
            ok = false;
            error = std::string("exception: ") + e.what();
        } catch (...) {
            ok = false;
            error = "unknown exception";
        }
        if (!attempted) continue;
        if (ok) report.done.push_back(toString(step));
        else report.errors.push_back(std::string(toString(step)) + ": " + error);
    }
    return report;
}

// --- Restart restore ----------------------------------------------------

const char* toString(RestoreAction action) {
    switch (action) {
        case RestoreAction::Apply: return "APPLY";
        case RestoreAction::SkipNotSelected: return "SKIP NOT SELECTED";
        case RestoreAction::SkipNotPresent: return "SKIP NOT PRESENT";
        case RestoreAction::SkipNotSelectable: return "SKIP NOT SELECTABLE";
        case RestoreAction::SkipOwnership: return "SKIP OWNERSHIP";
    }
    return "SKIP";
}

const char* toString(RestoreStep step) {
    switch (step) {
        case RestoreStep::Detect: return "detect";
        case RestoreStep::LoadProfile: return "load-profile";
        case RestoreStep::ValidateProfile: return "validate-profile";
        case RestoreStep::RestoreSelection: return "restore-selection";
        case RestoreStep::OwnershipCheck: return "ownership-check";
        case RestoreStep::Apply: return "apply";
    }
    return "unknown";
}

int RestartRestorePlan::applyCount() const {
    int n = 0;
    for (const auto& d : decisions)
        if (d.action == RestoreAction::Apply) ++n;
    return n;
}

namespace {
bool ownershipAllowsApply(OwnershipEvidence e) {
    // Vendor app sirf chal raha hona conflict nahi hai.
    return e == OwnershipEvidence::VerifiedFree ||
           e == OwnershipEvidence::VendorAppRunningOnly;
}
} // namespace

RestartRestorePlan buildRestartRestorePlan(
    const Profile& profile, const std::vector<DetectedDeviceSnapshot>& detected,
    bool autoLoadEnabled) {
    RestartRestorePlan plan;
    plan.steps = {RestoreStep::Detect, RestoreStep::LoadProfile,
                  RestoreStep::ValidateProfile, RestoreStep::RestoreSelection,
                  RestoreStep::OwnershipCheck, RestoreStep::Apply};
    plan.profileName = profile.name;
    plan.autoLoadEnabled = autoLoadEnabled;
    plan.profileValid = validateProfileStrict(profile, plan.validationError);

    std::vector<std::string> seenIds;
    for (const auto& dev : detected) {
        // Ek hi device do dafa detect ho to apply bhi do dafa nahi hoga.
        bool duplicate = false;
        for (const auto& id : seenIds) if (id == dev.deviceId) duplicate = true;
        if (duplicate) continue;
        seenIds.push_back(dev.deviceId);
        DeviceRestoreDecision decision;
        decision.deviceId = dev.deviceId;
        decision.category = dev.category;
        auto it = profile.devices.find(dev.deviceId);
        bool selected = it != profile.devices.end() && it->second.selected;
        if (it != profile.devices.end()) decision.settings = it->second.settings;

        if (!plan.profileValid) {
            decision.action = RestoreAction::SkipNotSelectable;
            decision.reason = "profile validation fail: " + plan.validationError;
        } else if (!autoLoadEnabled) {
            decision.action = RestoreAction::SkipNotSelected;
            decision.reason = "automatic profile loading band hai";
        } else if (!selected) {
            decision.action = RestoreAction::SkipNotSelected;
            decision.reason = "profile mein selected nahi tha";
        } else if (dev.category == "ram" || dev.category == "RAM" ||
                   dev.connection == "smbus" || dev.connection == "SMBus") {
            // RAM gate: Dawood ke kehne tak select/apply kabhi nahi,
            // profile mein tick ho tab bhi nahi.
            decision.action = RestoreAction::SkipNotSelectable;
            decision.reason = "RAM test/select band hai";
        } else if (!mayReceiveCommands(dev.status)) {
            decision.action = RestoreAction::SkipNotSelectable;
            decision.reason = std::string(toString(dev.status)) +
                              " device ko command nahi jata";
        } else if (!dev.present) {
            decision.action = RestoreAction::SkipNotPresent;
            decision.reason = "device laga nahi hai, pending rahega";
        } else if (!ownershipAllowsApply(dev.ownership)) {
            decision.action = RestoreAction::SkipOwnership;
            decision.reason = std::string("ownership: ") + toString(dev.ownership);
        } else {
            decision.action = RestoreAction::Apply;
            decision.reason = "validation aur ownership check pass";
        }
        plan.decisions.push_back(std::move(decision));
    }
    return plan;
}

RestoreReport executeRestartRestore(const RestartRestorePlan& plan,
                                    const RestoreCallbacks& callbacks) {
    RestoreReport report;
    if (!plan.mayApply()) {
        for (const auto& d : plan.decisions)
            report.skipped.push_back(d.deviceId + ": " + d.reason);
        return report;
    }
    for (const auto& d : plan.decisions) {
        if (d.action != RestoreAction::Apply) {
            report.skipped.push_back(d.deviceId + ": " + d.reason);
            continue;
        }
        bool selected = false;
        try {
            // Ownership check apply se theek pehle dobara: plan banne ke baad
            // vendor app control le sakta hai.
            if (callbacks.ownershipCheck) {
                OwnershipEvidence now = callbacks.ownershipCheck(d.deviceId);
                if (!ownershipAllowsApply(now)) {
                    report.skipped.push_back(d.deviceId + ": ownership badal gaya (" +
                                             toString(now) + ")");
                    continue;
                }
            }
            std::string error;
            if (callbacks.select && !callbacks.select(d.deviceId, error)) {
                report.errors.push_back(d.deviceId + ": select fail: " + error);
                continue;
            }
            selected = callbacks.select != nullptr;
            if (!callbacks.apply) {
                report.errors.push_back(d.deviceId + ": apply callback nahi hai");
                if (selected && callbacks.deselect) callbacks.deselect(d.deviceId);
                continue;
            }
            if (callbacks.apply(d.deviceId, d.settings, error)) {
                report.applied.push_back(d.deviceId);
            } else {
                report.errors.push_back(d.deviceId + ": apply fail: " + error);
                // Apply fail par ownership pakde nahi rakhte.
                if (selected && callbacks.deselect) callbacks.deselect(d.deviceId);
            }
        } catch (const std::exception& e) {
            report.errors.push_back(d.deviceId + ": exception: " + e.what());
            if (selected && callbacks.deselect) {
                try { callbacks.deselect(d.deviceId); } catch (...) {}
            }
        } catch (...) {
            report.errors.push_back(d.deviceId + ": unknown exception");
            if (selected && callbacks.deselect) {
                try { callbacks.deselect(d.deviceId); } catch (...) {}
            }
        }
    }
    return report;
}

} // namespace urgb
