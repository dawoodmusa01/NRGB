#include "urgb/app_settings.hpp"
#include <algorithm>
#include <cctype>

namespace urgb {
namespace fs = std::filesystem;

AppSettings defaultAppSettings() { return AppSettings{}; }

bool parseLogLevel(const std::string& text, LogLevel& out) {
    std::string t;
    for (char c : text) t += (char)std::tolower((unsigned char)c);
    if (t == "debug") out = LogLevel::Debug;
    else if (t == "info") out = LogLevel::Info;
    else if (t == "warning" || t == "warn") out = LogLevel::Warning;
    else if (t == "error") out = LogLevel::Error;
    else return false;
    return true;
}

const char* toString(LogLevel level) {
    switch (level) {
        case LogLevel::Debug: return "debug";
        case LogLevel::Info: return "info";
        case LogLevel::Warning: return "warning";
        case LogLevel::Error: return "error";
    }
    return "info";
}

bool normalizeAppSettings(AppSettings& s) {
    AppSettings before = s;
    s.pollingIntervalMs =
        std::clamp(s.pollingIntervalMs, kMinPollingIntervalMs, kMaxPollingIntervalMs);
    s.animationFpsCap =
        std::clamp(s.animationFpsCap, kMinAnimationFps, kMaxAnimationFps);
    LogLevel level;
    if (!parseLogLevel(s.logLevel, level)) s.logLevel = "info";
    else s.logLevel = toString(level);
    if (s.activeProfile.empty()) s.activeProfile = "Default";
    // Background mode (X par tray) minimize-to-tray ke baghair nahi
    // chal sakta, lekin tray user par zabardasti ON nahi karna
    // (Dawood ka order): minimizeToTray off ho to backgroundMode
    // khud off ho jata hai, ulta nahi.
    if (!s.minimizeToTray) s.backgroundMode = false;
    for (auto& [key, count] : s.headerLedCounts)
        count = std::clamp(count, kMinHeaderLedCount, kMaxHeaderLedCount);
    return !(s.schemaVersion == before.schemaVersion &&
             s.startWithWindows == before.startWithWindows &&
             s.minimizeToTray == before.minimizeToTray &&
             s.startMinimized == before.startMinimized &&
             s.automaticDetection == before.automaticDetection &&
             s.automaticProfileLoading == before.automaticProfileLoading &&
             s.backgroundMode == before.backgroundMode &&
             s.activeProfile == before.activeProfile &&
             s.logLevel == before.logLevel &&
             s.pollingIntervalMs == before.pollingIntervalMs &&
             s.animationFpsCap == before.animationFpsCap &&
             s.eventDriven == before.eventDriven &&
             s.headerLedCounts == before.headerLedCounts &&
             s.sleepTurnOff == before.sleepTurnOff &&
             s.autoProfileSwitching == before.autoProfileSwitching &&
             s.autoProfileMap == before.autoProfileMap);
}

int headerLedCountFor(const AppSettings& settings, const std::string& key) {
    auto it = settings.headerLedCounts.find(key);
    int v = it == settings.headerLedCounts.end()
                ? kDefaultHeaderLedCount
                : it->second;
    return std::clamp(v, kMinHeaderLedCount, kMaxHeaderLedCount);
}

bool validateAppSettings(const AppSettings& s, std::string& error) {
    if (s.schemaVersion != 1) { error = "unsupported settings schema"; return false; }
    if (s.pollingIntervalMs < kMinPollingIntervalMs ||
        s.pollingIntervalMs > kMaxPollingIntervalMs) {
        error = "polling interval is out of range";
        return false;
    }
    if (s.animationFpsCap < kMinAnimationFps || s.animationFpsCap > kMaxAnimationFps) {
        error = "animation FPS cap is out of range";
        return false;
    }
    LogLevel level;
    if (!parseLogLevel(s.logLevel, level)) {
        error = "unknown log level: " + s.logLevel;
        return false;
    }
    if (s.activeProfile.empty() || s.activeProfile.size() > 64 ||
        s.activeProfile.find_first_of("/\\:*?\"<>|") != std::string::npos) {
        error = "active profile name is not valid"; return false;
    }
    for (const auto& [key, count] : s.headerLedCounts) {
        if (key.empty() || key.size() > 32 ||
            count < kMinHeaderLedCount || count > kMaxHeaderLedCount) {
            error = "header LED count is out of range";
            return false;
        }
    }
    if (s.autoProfileMap.size() > 64) {
        error = "too many auto-profile mappings";
        return false;
    }
    for (const auto& [process, profile] : s.autoProfileMap) {
        if (process.empty() || process.size() > 128 || profile.empty() ||
            profile.size() > 64 ||
            profile.find_first_of("/\\:*?\"<>|") != std::string::npos) {
            error = "auto-profile mapping is not valid";
            return false;
        }
    }
    if (s.backgroundMode && !s.minimizeToTray) {
        error = "background mode requires minimize-to-tray";
        return false;
    }
    return true;
}

AppConfig toAppConfig(const AppSettings& s) {
    AppConfig c;
    c.schemaVersion = s.schemaVersion;
    c.startWithWindows = s.startWithWindows;
    c.minimizeToTray = s.minimizeToTray;
    c.startMinimized = s.startMinimized;
    c.automaticDetection = s.automaticDetection;
    c.automaticProfileLoading = s.automaticProfileLoading;
    c.activeProfile = s.activeProfile;
    c.logLevel = s.logLevel;
    return c;
}

AppSettings fromAppConfig(const AppConfig& c) {
    AppSettings s;
    s.schemaVersion = c.schemaVersion;
    s.startWithWindows = c.startWithWindows;
    s.minimizeToTray = c.minimizeToTray;
    s.startMinimized = c.startMinimized;
    s.automaticDetection = c.automaticDetection;
    s.automaticProfileLoading = c.automaticProfileLoading;
    s.activeProfile = c.activeProfile;
    s.logLevel = c.logLevel;
    return s;
}

namespace {

Json settingsToJson(const AppSettings& s) {
    Json::Object counts;
    for (const auto& [key, count] : s.headerLedCounts)
        counts[key] = Json(count);
    Json::Object autoMap;
    for (const auto& [process, profile] : s.autoProfileMap)
        autoMap[process] = Json(profile);
    return Json(Json::Object{
        {"schemaVersion", Json(s.schemaVersion)},
        {"startWithWindows", Json(s.startWithWindows)},
        {"minimizeToTray", Json(s.minimizeToTray)},
        {"startMinimized", Json(s.startMinimized)},
        {"automaticDetection", Json(s.automaticDetection)},
        {"automaticProfileLoading", Json(s.automaticProfileLoading)},
        {"backgroundMode", Json(s.backgroundMode)},
        {"activeProfile", Json(s.activeProfile)},
        {"logLevel", Json(s.logLevel)},
        {"pollingIntervalMs", Json(s.pollingIntervalMs)},
        {"animationFpsCap", Json(s.animationFpsCap)},
        {"eventDriven", Json(s.eventDriven)},
        {"headerLedCounts", Json(counts)},
        {"sleepTurnOff", Json(s.sleepTurnOff)},
        {"autoProfileSwitching", Json(s.autoProfileSwitching)},
        {"autoProfileMap", Json(autoMap)},
    });
}

bool settingsFromJson(const Json& json, AppSettings& out, std::string& error) {
    if (!json.isObject()) { error = "settings file is not an object"; return false; }
    AppSettings s;
    // Sakht type jaanch: ghalat type chup chaap default nahi banta.
    auto getBool = [&](const char* key, bool& dst) {
        const Json* v = json.find(key);
        if (!v) return true;
        if (v->type() != Json::Type::Bool) {
            error = std::string(key) + " must be a boolean"; return false;
        }
        dst = v->asBool();
        return true;
    };
    auto getInt = [&](const char* key, int& dst) {
        const Json* v = json.find(key);
        if (!v) return true;
        if (v->type() != Json::Type::Number ||
            v->asNumber() != (int)v->asNumber()) {
            error = std::string(key) + " must be an integer"; return false;
        }
        dst = (int)v->asNumber();
        return true;
    };
    auto getString = [&](const char* key, std::string& dst) {
        const Json* v = json.find(key);
        if (!v) return true;
        if (v->type() != Json::Type::String) {
            error = std::string(key) + " must be a string"; return false;
        }
        dst = v->asString();
        return true;
    };
    if (!getInt("schemaVersion", s.schemaVersion)) return false;
    if (s.schemaVersion != 1) { error = "unsupported settings schema"; return false; }
    if (!getBool("startWithWindows", s.startWithWindows) ||
        !getBool("minimizeToTray", s.minimizeToTray) ||
        !getBool("startMinimized", s.startMinimized) ||
        !getBool("automaticDetection", s.automaticDetection) ||
        !getBool("automaticProfileLoading", s.automaticProfileLoading) ||
        !getBool("backgroundMode", s.backgroundMode) ||
        !getBool("eventDriven", s.eventDriven) ||
        !getBool("sleepTurnOff", s.sleepTurnOff) ||
        !getBool("autoProfileSwitching", s.autoProfileSwitching) ||
        !getString("activeProfile", s.activeProfile) ||
        !getString("logLevel", s.logLevel) ||
        !getInt("pollingIntervalMs", s.pollingIntervalMs) ||
        !getInt("animationFpsCap", s.animationFpsCap))
        return false;
    if (const Json* counts = json.find("headerLedCounts")) {
        if (!counts->isObject()) {
            error = "headerLedCounts must be an object";
            return false;
        }
        for (const auto& [key, value] : counts->asObject()) {
            if (value.type() != Json::Type::Number ||
                value.asNumber() != (int)value.asNumber()) {
                error = "headerLedCounts values must be integers";
                return false;
            }
            s.headerLedCounts[key] = (int)value.asNumber();
        }
    }
    if (const Json* autoMap = json.find("autoProfileMap")) {
        if (!autoMap->isObject()) {
            error = "autoProfileMap must be an object";
            return false;
        }
        for (const auto& [process, profile] : autoMap->asObject()) {
            if (profile.type() != Json::Type::String) {
                error = "autoProfileMap values must be strings";
                return false;
            }
            s.autoProfileMap[process] = profile.asString();
        }
    }
    normalizeAppSettings(s);
    if (!validateAppSettings(s, error)) return false;
    out = s;
    return true;
}

} // namespace

AppSettingsManager::AppSettingsManager(fs::path file) : file_(std::move(file)) {}

bool AppSettingsManager::save(const AppSettings& settings, std::string& error) {
    // Hadd se bahar value chup chaap clamp karke "save ho gaya" nahi
    // kehte: caller ko saaf error milta hai taake UI sach dikhaye.
    // (Normalize sirf load par purani file ke liye hai.)
    if (!validateAppSettings(settings, error)) return false;
    AppSettings normalized = settings;
    normalizeAppSettings(normalized);  // sirf log-level canonical form
    return atomicWriteFile(file_, settingsToJson(normalized).dump(2), error);
}

bool AppSettingsManager::load(AppSettings& out, std::string& error, bool& recovered,
                              bool& usedDefaults) {
    recovered = false;
    usedDefaults = false;
    error.clear();
    auto tryLoad = [&](const fs::path& f) {
        std::string text, parseError;
        if (!readFile(f, text)) return false;
        Json json;
        if (!Json::parse(text, json, parseError)) { error = parseError; return false; }
        return settingsFromJson(json, out, error);
    };
    if (tryLoad(file_)) return true;
    fs::path bak = file_;
    bak += ".bak";
    if (tryLoad(bak)) { recovered = true; error.clear(); return true; }
    // File hi nahi (pehli dafa) ya dono corrupt: defaults, sach ke saath.
    out = defaultAppSettings();
    usedDefaults = true;
    std::error_code ec;
    if (!fs::exists(file_, ec) && !fs::exists(bak, ec)) error.clear();
    return true;
}

bool AppSettingsManager::reset(AppSettings& out, std::string& error) {
    AppSettings defaults = defaultAppSettings();
    if (!save(defaults, error)) return false;  // out purana hi rehta hai
    out = defaults;
    return true;
}

StartWithWindowsPlan planStartWithWindows(const AppSettings& settings,
                                          const std::string& executablePath) {
    StartWithWindowsPlan plan;
    plan.shouldRegister = settings.startWithWindows;
    // Path mein quote ho to registry command injection ho sakta hai:
    // aisa plan adhoora rehta hai, command nahi banta.
    if (plan.shouldRegister && !executablePath.empty() &&
        executablePath.find('"') == std::string::npos &&
        executablePath.find('\n') == std::string::npos &&
        executablePath.find('\r') == std::string::npos)
        plan.command = "\"" + executablePath + "\"" +
                       (settings.startMinimized ? " --minimized" : "");
    return plan;
}

StartupWindowMode startupWindowMode(const AppSettings& s) {
    if (s.startMinimized && s.minimizeToTray) return StartupWindowMode::HiddenToTray;
    if (s.startMinimized) return StartupWindowMode::Minimized;
    return StartupWindowMode::Normal;
}

int animationFrameIntervalMs(int fpsCap) {
    int fps = std::clamp(fpsCap, kMinAnimationFps, kMaxAnimationFps);
    return (1000 + fps - 1) / fps;  // ceil: cap se tez kabhi nahi
}

ResourcePolicy resourcePolicy(const AppSettings& settings, bool windowVisible,
                              bool animationActive) {
    // Policy ko sirf clamped polling/FPS aur flags chahiye; poori
    // settings copy + normalize (string allocations samet) har query
    // par fazool hai. Nateeja normalize walay raastay se bilkul wahi:
    // normalize ke baaki fields (log level, profile, background mode)
    // policy mein istemal hi nahi hote.
    ResourcePolicy policy;
    policy.eventDriven = settings.eventDriven;
    policy.pollingEnabled = settings.automaticDetection;
    int interval = std::clamp(settings.pollingIntervalMs,
                              kMinPollingIntervalMs, kMaxPollingIntervalMs);
    if (settings.eventDriven)
        interval = std::max(interval, kBackgroundPollingIntervalMs);
    // backgroundMode sirf pasand hai (close par tray); asal halka-pan
    // window ke chhupe honay se aata hai, khuli window par animation chalti hai.
    if (!windowVisible)
        interval = std::max(interval, kBackgroundPollingIntervalMs);
    policy.pollingIntervalMs = interval;
    if (windowVisible && animationActive) {
        policy.animationFpsCap = std::clamp(settings.animationFpsCap,
                                            kMinAnimationFps, kMaxAnimationFps);
        policy.animationFrameIntervalMs =
            animationFrameIntervalMs(policy.animationFpsCap);
    } else {
        policy.animationFpsCap = 0;
        policy.animationFrameIntervalMs = 0;
    }
    return policy;
}

AdaptivePollPolicy::AdaptivePollPolicy(int baseIntervalMs, int maxIntervalMs)
    : baseMs_(std::clamp(baseIntervalMs, kMinPollingIntervalMs,
                         kMaxPollingIntervalMs)),
      maxMs_(std::clamp(maxIntervalMs, baseMs_, kMaxPollingIntervalMs)),
      currentMs_(baseMs_) {}

void AdaptivePollPolicy::onScanResult(bool changed) {
    if (changed) {
        currentMs_ = baseMs_;
        unchangedStreak_ = 0;
        return;
    }
    ++unchangedStreak_;
    // Dugna, lekin max hadd se aage kabhi nahi (overflow bhi nahi).
    currentMs_ = std::min(maxMs_, currentMs_ * 2);
}

void AdaptivePollPolicy::onUserActivity() {
    currentMs_ = baseMs_;
    unchangedStreak_ = 0;
}

int AdaptivePollPolicy::nextIntervalMs(bool automaticDetection,
                                       bool eventDriven,
                                       bool windowVisible) const {
    if (!automaticDetection) return 0;  // polling bilkul band
    int interval = currentMs_;
    if (eventDriven || !windowVisible)
        interval = std::max(interval, kBackgroundPollingIntervalMs);
    return interval;
}

int AdaptivePollPolicy::onDeviceEvent(int64_t nowMs, int settleMs,
                                      int maxSettleMs) {
    settleMs = std::clamp(settleMs, 0, 10000);
    maxSettleMs = std::clamp(maxSettleMs, settleMs, 30000);
    if (burstStartMs_ < 0 || nowMs < burstStartMs_) {
        burstStartMs_ = nowMs;
        burstEvents_ = 0;
    }
    ++burstEvents_;
    // Deadline pehle event se bandhi hai: events aate rahen to bhi
    // re-check maxSettleMs ke andar chalega, hamesha nahi talega.
    int64_t deadline = burstStartMs_ + maxSettleMs;
    int64_t want = nowMs + settleMs;
    int64_t at = std::min(want, deadline);
    return (int)std::max<int64_t>(0, at - nowMs);
}

void AdaptivePollPolicy::onDeviceCheckDone() {
    burstStartMs_ = -1;
    burstEvents_ = 0;
}

IdleBenchmarkResult benchmarkIdleWork(int iterations,
                                      const std::function<void(int)>& work) {
    IdleBenchmarkResult result;
    result.iterations = std::clamp(iterations, 1, 1000000);
    double total = 0;
    double minMs = -1, maxMs = 0;
    for (int i = 0; i < result.iterations; ++i) {
        auto start = std::chrono::steady_clock::now();
        if (work) work(i);
        auto end = std::chrono::steady_clock::now();
        double ms = std::chrono::duration<double, std::milli>(end - start).count();
        total += ms;
        if (minMs < 0 || ms < minMs) minMs = ms;
        if (ms > maxMs) maxMs = ms;
    }
    result.totalMs = total;
    result.averageMs = total / result.iterations;
    result.minMs = minMs < 0 ? 0 : minMs;
    result.maxMs = maxMs;
    result.measuredFramesPerSecond =
        result.averageMs > 0 ? 1000.0 / result.averageMs : 0;
    return result;
}

} // namespace urgb
