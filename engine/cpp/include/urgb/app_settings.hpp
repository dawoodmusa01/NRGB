#pragma once
#include "urgb/config.hpp"
#include "urgb/logger.hpp"
#include <chrono>
#include <filesystem>
#include <functional>
#include <map>
#include <string>

namespace urgb {

// Stage 6 (Settings) + Stage 8 (halka resource istemal).
//
// Existing AppConfig/ConfigManager (config.hpp) ke fields yahan shamil
// hain taake purani config file parhi ja sakay; naye fields (background
// mode, polling, FPS cap, event-driven) isi file mein schemaVersion 1
// ke saath rehte hain, purana reader inhein ignore kar deta hai.
//
// Dawood ka order (2026-12-12 correction): startup/tray OPTIONAL hai.
// Install honay se kuch khud on nahi hoga — startWithWindows,
// startMinimized, minimizeToTray aur backgroundMode sab default OFF
// hain. Jo chahiye, user Settings mein khud tick kare; tick hatane
// par wo cheez band ho jati hai (registry entry bhi hat jati hai).
//
// Resource policy ka usool: event-driven pehle, polling sirf fallback
// aur us ki bhi minimum hadd hai; animation timer FPS cap se bandha
// hai; window chhupa ho ya animation na chal rahi ho to timer band.
// Koi RAM/CPU target claim nahi — benchmark helper sirf naapta hai.

struct AppSettings {
    int schemaVersion = 1;
    bool startWithWindows = false;        // optional: sirf user tick kare to ON
    bool minimizeToTray = false;          // optional: sirf user tick kare to tray
    bool startMinimized = false;          // optional: sirf user tick kare to minimized
    bool automaticDetection = true;
    bool automaticProfileLoading = true;
    bool backgroundMode = false;          // optional: X par tray, sirf tick par
    std::string activeProfile = "Default";
    std::string logLevel = "info";        // debug / info / warning / error
    int pollingIntervalMs = 2000;         // fallback polling, minimum hadd ke saath
    int animationFpsCap = 30;             // animation timer ki zyada se zyada raftaar
    bool eventDriven = true;              // hot-plug events pehle, polling fallback
    // Per-ARGB-header LED counts ("argb1" -> 60). Added 2026-12-14:
    // the Win32 app used to merge these into the settings file as a
    // side key because the struct had no field; the JSON key stays
    // "headerLedCounts" so existing settings files load unchanged.
    std::map<std::string, int> headerLedCounts;
    // Sleep behaviour (2026-12-14): streaming always pauses on
    // suspend; turning lights off is opt-in only, default OFF.
    bool sleepTurnOff = false;
    // Auto-profile switching (2026-12-14): optional foreground-app
    // watcher, OFF by default. Mapping is process image name ->
    // profile/preset name, configured by the user in settings JSON.
    bool autoProfileSwitching = false;
    std::map<std::string, std::string> autoProfileMap;
};

inline constexpr int kDefaultHeaderLedCount = 60;
inline constexpr int kMinHeaderLedCount = 1;
inline constexpr int kMaxHeaderLedCount = 120;
// Stored count for a header, defaulted and clamped to 1..120.
int headerLedCountFor(const AppSettings& settings, const std::string& key);

AppSettings defaultAppSettings();
// Hadd se bahar values ko durust hadd par lao (polling minimum, FPS cap,
// log level, background mode par tray lazmi). Wapas batata hai ke kuch
// badla ya nahi.
bool normalizeAppSettings(AppSettings& settings);
// Sakht jaanch: normalize ke baghair values durust hain ya nahi.
bool validateAppSettings(const AppSettings& settings, std::string& error);

AppConfig toAppConfig(const AppSettings& settings);
AppSettings fromAppConfig(const AppConfig& config);

bool parseLogLevel(const std::string& text, LogLevel& out);
const char* toString(LogLevel level);

// Resource haddain (Stage 8).
inline constexpr int kMinPollingIntervalMs = 500;
inline constexpr int kMaxPollingIntervalMs = 60000;
inline constexpr int kMinAnimationFps = 1;
inline constexpr int kMaxAnimationFps = 60;
// Window chhupa/background ho to polling itni sust ho jati hai.
inline constexpr int kBackgroundPollingIntervalMs = 10000;

class AppSettingsManager {
public:
    explicit AppSettingsManager(std::filesystem::path file);
    // Atomic write (temp + rename) + .bak backup, config.cpp wala raasta.
    bool save(const AppSettings& settings, std::string& error);
    // Corrupt main file par .bak se recovery (recovered=true). File hi na
    // ho to defaults milte hain, usedDefaults=true, aur ye fail nahi hai.
    // Dono corrupt hon to bhi defaults (usedDefaults=true) lekin error
    // mein wajah rehti hai taake UI sach bata sakay.
    bool load(AppSettings& out, std::string& error, bool& recovered,
              bool& usedDefaults);
    // Settings defaults par wapas (atomic write; purani file .bak mein
    // rehti hai, is liye reset ulta bhi ho sakta hai).
    bool reset(AppSettings& out, std::string& error);
    const std::filesystem::path& file() const { return file_; }

private:
    std::filesystem::path file_;
};

// Start-with-Windows ka plan: Windows layer isay registry par lagaye gi
// (HKCU Run key, value naam "N/RGB"). Yahan sirf faisla hota hai.
struct StartWithWindowsPlan {
    bool shouldRegister = false;   // flag ON hai to register, warna hatao
    std::string registryKey =
        "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run";
    std::string valueName = "N/RGB";
    // Executable ka path caller deta hai; khaali ho to plan adhoora hai.
    std::string command;
    bool complete() const { return !shouldRegister || !command.empty(); }
};
StartWithWindowsPlan planStartWithWindows(const AppSettings& settings,
                                          const std::string& executablePath);

// Shuru mein window kaisi khule: normal / minimized / seedha tray.
enum class StartupWindowMode { Normal, Minimized, HiddenToTray };
StartupWindowMode startupWindowMode(const AppSettings& settings);

// --- Resource policy ----------------------------------------------------
struct ResourcePolicy {
    bool eventDriven = true;
    // Asal polling interval jo timer par lagega. Event-driven ho to ye
    // sirf fallback hai aur background hadd se sust rehta hai.
    int pollingIntervalMs = kBackgroundPollingIntervalMs;
    bool pollingEnabled = false;      // automatic detection band ho to false
    int animationFpsCap = 0;          // 0 = animation timer band
    int animationFrameIntervalMs = 0; // 0 = timer band
};

// windowVisible=false (tray/background) ya animationActive=false ho to
// animation timer band aur polling sust. Koi target claim nahi, sirf
// timer ki haddain.
ResourcePolicy resourcePolicy(const AppSettings& settings, bool windowVisible,
                              bool animationActive);

// FPS cap se frame interval (ceil, taake cap se zyada tez kabhi na ho).
int animationFrameIntervalMs(int fpsCap);

// --- Adaptive polling / event debounce (Phase 2) --------------------
// Event-driven pehle: hot-plug event par ek hi re-check, musalsal
// scanning kabhi nahi. Do hisse hain:
// 1) Fallback polling interval adaptive hai: scan mein kuch na
//    badle to interval dugna hota jata hai (max hadd tak), badlaav
//    ya user activity par base par wapas. Window chhupa ho to
//    background hadd se sust kabhi nahi hota... matlab susti ki
//    kam-az-kam hadd background wali hai.
// 2) Device-change events ka burst coalesce hota hai: pehle event
//    par chhota settle, baar baar events aayen to deadline pehle
//    event se maxSettleMs se aage nahi jaati (scan hamesha ke liye
//    talta nahi), aur khamoshi ke baad burst reset ho jata hai.
class AdaptivePollPolicy {
public:
    AdaptivePollPolicy(int baseIntervalMs = 2000, int maxIntervalMs = 60000);
    // Scan ka nateeja batao: changed=true par interval base par.
    void onScanResult(bool changed);
    // User ne khud kuch kiya (Check Again, window khula): base par.
    void onUserActivity();
    // Agla fallback interval. automaticDetection band ho to 0
    // (koi polling nahi). eventDriven ya chhupi window par kam az
    // kam background hadd.
    int nextIntervalMs(bool automaticDetection, bool eventDriven,
                       bool windowVisible) const;
    int currentIntervalMs() const { return currentMs_; }
    int unchangedStreak() const { return unchangedStreak_; }

    // Device-change event aaya (nowMs monotonic). Wapas: kitni der
    // baad ek re-check chalaya jaye. Burst ke andar deadline pehle
    // event + maxSettleMs se aage nahi badhti.
    int onDeviceEvent(int64_t nowMs, int settleMs = 250,
                      int maxSettleMs = 2000);
    // Re-check chal gaya / burst khatam: agli dafa naya burst.
    void onDeviceCheckDone();
    bool deviceBurstPending() const { return burstStartMs_ >= 0; }

private:
    int baseMs_;
    int maxMs_;
    int currentMs_;
    int unchangedStreak_ = 0;
    int64_t burstStartMs_ = -1;
    int burstEvents_ = 0;
};

// --- Idle benchmark helper ----------------------------------------------
// Frame generation (ya koi bhi idle kaam) ka waqt chrono se naapo.
// Sirf measured numbers wapas aate hain; "itni RAM/CPU lagegi" jaisa
// koi dawa is struct mein hai hi nahi.
struct IdleBenchmarkResult {
    int iterations = 0;
    double totalMs = 0;
    double averageMs = 0;
    double minMs = 0;
    double maxMs = 0;
    // Measured average se hisaab ki hui raftaar, target nahi.
    double measuredFramesPerSecond = 0;
    std::string note =
        "sirf naapa gaya waqt hai, RAM/CPU target ka dawa nahi";
};

// work(i) har iteration mein ek frame/idle step kare. iterations < 1 ho
// to 1 kar diya jata hai.
IdleBenchmarkResult benchmarkIdleWork(int iterations,
                                      const std::function<void(int)>& work);

} // namespace urgb
