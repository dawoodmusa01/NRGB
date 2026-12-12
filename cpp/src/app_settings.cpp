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
             s.eventDriven == before.eventDriven);
}

bool validateAppSettings(const AppSettings& s, std::string& error) {
    if (s.schemaVersion != 1) { error = "unsupported settings schema"; return false; }
    if (s.pollingIntervalMs < kMinPollingIntervalMs ||
        s.pollingIntervalMs > kMaxPollingIntervalMs) {
        error = "polling interval hadd se bahar hai";
        return false;
    }
    if (s.animationFpsCap < kMinAnimationFps || s.animationFpsCap > kMaxAnimationFps) {
        error = "animation FPS cap hadd se bahar hai";
        return false;
    }
    LogLevel level;
    if (!parseLogLevel(s.logLevel, level)) {
        error = "unknown log level: " + s.logLevel;
        return false;
    }
    if (s.activeProfile.empty()) { error = "active profile empty hai"; return false; }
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
    });
}

bool settingsFromJson(const Json& json, AppSettings& out, std::string& error) {
    if (!json.isObject()) { error = "settings object nahi hai"; return false; }
    AppSettings s;
    if (auto* v = json.find("schemaVersion")) s.schemaVersion = (int)v->asNumber(1);
    if (s.schemaVersion != 1) { error = "unsupported settings schema"; return false; }
    if (auto* v = json.find("startWithWindows")) s.startWithWindows = v->asBool(false);
    if (auto* v = json.find("minimizeToTray")) s.minimizeToTray = v->asBool(false);
    if (auto* v = json.find("startMinimized")) s.startMinimized = v->asBool(false);
    if (auto* v = json.find("automaticDetection")) s.automaticDetection = v->asBool(true);
    if (auto* v = json.find("automaticProfileLoading"))
        s.automaticProfileLoading = v->asBool(true);
    if (auto* v = json.find("backgroundMode")) s.backgroundMode = v->asBool(false);
    if (auto* v = json.find("activeProfile")) s.activeProfile = v->asString();
    if (auto* v = json.find("logLevel")) s.logLevel = v->asString();
    if (auto* v = json.find("pollingIntervalMs"))
        s.pollingIntervalMs = (int)v->asNumber(s.pollingIntervalMs);
    if (auto* v = json.find("animationFpsCap"))
        s.animationFpsCap = (int)v->asNumber(s.animationFpsCap);
    if (auto* v = json.find("eventDriven")) s.eventDriven = v->asBool(true);
    normalizeAppSettings(s);
    out = s;
    return true;
}

} // namespace

AppSettingsManager::AppSettingsManager(fs::path file) : file_(std::move(file)) {}

bool AppSettingsManager::save(const AppSettings& settings, std::string& error) {
    AppSettings normalized = settings;
    normalizeAppSettings(normalized);
    if (!validateAppSettings(normalized, error)) return false;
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
    out = defaultAppSettings();
    return save(out, error);
}

StartWithWindowsPlan planStartWithWindows(const AppSettings& settings,
                                          const std::string& executablePath) {
    StartWithWindowsPlan plan;
    plan.shouldRegister = settings.startWithWindows;
    if (plan.shouldRegister && !executablePath.empty())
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

IdleBenchmarkResult benchmarkIdleWork(int iterations,
                                      const std::function<void(int)>& work) {
    IdleBenchmarkResult result;
    result.iterations = std::max(1, iterations);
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
