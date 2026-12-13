// N/RGB - Windows app. UI written fresh from Dawood's design
// (index.html): sidebar Home / Sync Center / Lighting Studio /
// Compatibility / Settings / About, Dashboard with Lighting enabled pill,
// animated 36-LED live preview strip, four device cards
// (Motherboard, ARGB Headers, RAM, Peripherals), Lighting Studio
// with effect/colour/brightness/speed/zones/Apply. The old UI is
// gone; nothing of its layout remains.
//
// Honest behaviour: only the verified ASUS Aura controller can
// receive commands, through the core safety/ownership gate.
// Unsupported devices (RAM, peripherals) are greyed out with
// disabled toggles - no fake control, no SMBus writes. ASUS
// motherboards only for now; other motherboards coming soon.
// RAM is detection/status only: control pending verification.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <commdlg.h>

#include "urgb/app_settings.hpp"
#include "urgb/backend_registry.hpp"
#include "urgb/aura_driver.hpp"
#include "urgb/conflict.hpp"
#include "urgb/detection.hpp"
#include "urgb/device_database.hpp"
#include "urgb/driver.hpp"
#include "urgb/hid_transport.hpp"
#include "urgb/json.hpp"
#include "urgb/logger.hpp"
#include "urgb/ownership.hpp"
#include "urgb/profiles.hpp"
#include "urgb/ram_backend.hpp"
#include "urgb/selection.hpp"
#include "urgb/tray.hpp"
#include "urgb/ui_model.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <ctime>
#include <fstream>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using namespace urgb;
namespace fs = std::filesystem;

namespace {

const char* kVersion = "Version 1.0.0";
// Design tokens (index.html :root).
const COLORREF BG      = RGB(10, 15, 31);    // #0A0F1F
const COLORREF CARD    = RGB(17, 24, 52);    // #111834
const COLORREF BORDER  = RGB(42, 47, 90);    // #2A2F5A
const COLORREF TEXT    = RGB(231, 233, 244); // #E7E9F4
const COLORREF MUTED   = RGB(136, 144, 176); // #8890B0
const COLORREF PURPLE  = RGB(139, 92, 246);  // #8B5CF6
const COLORREF GREEN   = RGB(52, 211, 153);
const COLORREF AMBER   = RGB(245, 176, 65);
const COLORREF REDC    = RGB(248, 113, 113);
const COLORREF GREY    = RGB(90, 98, 128);

const int DW = 1280, DH = 720;  // design canvas
const UINT WM_TRAY = WM_APP + 1;
const int TIMER_APPLY = 1;
const int TIMER_ANIM = 3;
const int TIMER_TOAST = 4;
const int TIMER_DEVICE = 5;
bool g_toastOn = false;
DWORD g_toastStart = 0;

struct Core {
    Logger logger;
    DeviceDatabase database;
    std::shared_ptr<IHidTransport> transport = createPlatformHidTransport();
    std::shared_ptr<AuraDriver> aura = std::make_shared<AuraDriver>(transport);
    OwnershipManager ownership;
    DriverManager drivers{ownership, logger};
    SelectionManager selection{ownership, drivers, logger};
    // Vendor conflict record (UI/log ke liye). Faisla core karta hai;
    // ye app sirf asal process/probe facts deti hai.
    ConflictManager conflicts;
};
std::unique_ptr<Core> g_core;
Core& core() { return *g_core; }

// ---- app state ----
HWND g_hwnd = nullptr;
int g_page = 0;  // 0 Home 1 Sync 2 Studio 3 Compat 4 Settings 5 About
std::string g_exePath;
fs::path g_exeDir;
std::unique_ptr<AppSettingsManager> g_settingsManager;
AppSettings g_settings;                 // all four toggles default OFF
bool g_settingsUsedDefaults = false;
bool g_databaseFromFile = false;
std::string g_moboId = "asus-aura-0b05-19af";
AuraProbeResult g_probe;
bool g_probeOk = false;                 // config table parsed: headers known
bool g_controllerPresent = false;       // detection or probe saw it
// Last ownership probe ke asal facts (process scan + HID probe).
// Check Again / Reset yehi facts core ko dete hain; UI kabhi
// UnknownOwnership hardcode nahi karti aur kabhi verified-free ka
// jhoota dawa nahi karti.
OwnershipProbeFacts g_lastFacts;
OwnershipEvidence g_lastEvidence = OwnershipEvidence::UnknownOwnership;
std::string g_vendorAppRunning;   // pehla RGB vendor app jo chal raha hai
bool g_processScanComplete = false;
std::set<std::string> g_selectedChannels;   // "onboard", "argb1", ...
std::set<std::string> g_appliedChannels;    // sent at least once since ticked
bool g_controlActive = false;           // a real write succeeded
bool g_effectsEnabled = true;           // tray Effects on/off
std::string g_effect = "rainbow";
RgbColor g_color{139, 92, 246};
int g_brightness = 80;
int g_speed = 50;
std::map<std::string, int> g_ledCounts; // per header, default 60
std::string g_status;
std::string g_settingsStatus =
    "Automatic detection is on. Only detected devices are shown. "
    "Settings save to nrgb-settings.json beside the app.";
int g_drag = 0;                         // 1 brightness, 2 speed, 3 colour
bool g_applyDirty = false;
bool g_applyTimerRunning = false;
std::string g_lastAppliedSig;
NOTIFYICONDATAA g_tray{};
bool g_trayAvailable = false;
bool g_quitting = false;
bool g_effectOpen = false;              // dark in-window effect picker
POINT g_hover{-1000, -1000};            // design-space mouse position
bool g_trackingMouse = false;
UINT g_taskbarCreatedMsg = 0;
// Profiles (core ProfileStore beside the EXE, in profiles\).
std::unique_ptr<ProfileStore> g_profileStore;
std::string g_activeProfile = "Default";
std::vector<ProfileInfo> g_profileList;
std::vector<std::string> g_profileWarnings;
std::string g_profilePreview;  // cached saved-profile preview text
// Check Again / loading, device-list scroll, toast + activity log.
bool g_checking = false;
std::string g_toast;
bool g_toastError = false;
struct LogEntry { std::string time, level, message; };
std::deque<LogEntry> g_log;
HANDLE g_singleInstanceMutex = nullptr;
// Adaptive device-event debounce + fallback interval policy. Koi
// musalsal scanning nahi: sirf hot-plug event ya user ka Check
// Again scan chalata hai, burst coalesce ho jata hai.
AdaptivePollPolicy g_pollPolicy;

struct Row {
    std::string key;        // device id or header key ("argb1")
    std::string name;       // generic display name only
    std::string subtitle;   // English, honest status
    std::string category;   // motherboard / argb-header / keyboard / mouse
    int icon = 0;           // 0 chip, 1 header, 2 keyboard, 3 mouse
    bool toggleOn = false;
    bool toggleEnabled = false;
    COLORREF dot = AMBER;
    bool isHeader = false;
};
std::vector<Row> g_rows;

void rebuildRows();
bool applyCurrent();
void cancelPendingApply();
void refreshProfileList();
void updateTrayTooltip();
void invalidate() {
    if (g_hwnd) InvalidateRect(g_hwnd, nullptr, FALSE);
}
std::string nowStamp() {
    std::time_t t = std::time(nullptr);
    std::tm tm = *std::localtime(&t);
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &tm);
    return buf;
}
// Every user-visible event lands in the activity log (Settings page)
// and in nrgb.log beside the EXE. Errors also raise a toast banner so
// a failure is never only a quiet status-line change.
void addLog(const std::string& level, const std::string& message) {
    g_log.push_back({nowStamp(), level, message});
    while (g_log.size() > 200) g_log.pop_front();
    // File likhai core ke async bounded logger se: har entry par
    // file kholna aur be-hadd barhti nrgb.log dono khatam. Rotation
    // hadd core logger ki hai (5 MB + ek .1), error sync flush hota
    // hai, baaki worker thread par jata hai, UI nahi rukti.
    if (g_core) {
        if (level == "ERROR") core().logger.error("ui", message);
        else if (level == "WARN") core().logger.warn("ui", message);
        else core().logger.info("ui", message);
    }
}
void showToast(const std::string& message, bool error) {
    g_toast = message;
    g_toastError = error;
    g_toastOn = true;
    g_toastStart = GetTickCount();
    invalidate();
}
void notifyError(const std::string& message) {
    addLog("ERROR", message);
    showToast(message, true);
}
bool halted() { return g_core && core().selection.controlHalted(); }
bool safeMode() {
    return g_core && core().selection.safeMode(g_moboId) != nullptr;
}
bool controllerUsable() {
    // Commands may only flow when the probe verified the controller
    // AND detection agrees the motherboard device is present.
    if (!g_probeOk || !g_core) return false;
    return core().selection.view(g_moboId).present;
}

std::string lowerOf(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    return s;
}
bool contains(const std::string& hay, const char* needle) {
    return hay.find(needle) != std::string::npos;
}

// Core error strings are partly Roman Urdu; the screen is English
// only, so map the known failure shapes to an honest English reason.
// Unknown plain-English errors pass through; anything else becomes a
// clear generic sentence rather than untranslated text.
std::string englishReason(const std::string& rawError) {
    std::string e = lowerOf(rawError);
    std::string msg;
    if (contains(e, "nahi mila") || contains(e, "not found") ||
        contains(e, "no hid transport"))
        msg = "The motherboard RGB controller was not found.";
    else if (contains(e, "pehchan") || contains(e, "identity"))
        msg = "The controller identity could not be verified, so no "
              "command was sent.";
    else if (contains(e, "conflict") || contains(e, "ownership") ||
             contains(e, "vendor") || contains(e, "exclusive"))
        msg = "Another program may be controlling the lighting "
              "(ownership conflict). N/RGB will not fight it for control.";
    else if (contains(e, "timeout") || contains(e, "timed out") ||
             contains(e, "jawab nahi"))
        msg = "The controller did not reply in time.";
    else if (contains(e, "ajeeb") || contains(e, "unexpected"))
        msg = "The controller gave an unexpected reply, so its identity "
              "is not certain.";
    else if (contains(e, "verified nahi") || contains(e, "not verified") ||
             contains(e, "catalogue"))
        msg = "That effect is not verified for this controller, so "
              "nothing was sent.";
    else if (contains(e, "select nahi") || contains(e, "koi channel") ||
             contains(e, "no channel"))
        msg = "No lighting channel is selected, so nothing was sent.";
    else if (contains(e, "detect nahi") || contains(e, "not detected") ||
             contains(e, "laga hua nahi") || contains(e, "device laga"))
        msg = "That device or header was not detected, so nothing was sent.";
    else if (contains(e, "win32 error")) {
        size_t pos = e.find("win32 error");
        std::string code;
        for (size_t i = pos + 11; i < e.size() && code.size() < 12; ++i)
            if (std::isdigit((unsigned char)e[i])) code += e[i];
            else if (!code.empty()) break;
        msg = "Windows reported an error while talking to the controller" +
              (code.empty() ? std::string(".") : " (error " + code + ").");
    } else if (contains(e, "safe mode"))
        msg = "This device is in safe mode and paused.";
    else if (contains(e, "band hai") || contains(e, "halt") ||
             contains(e, "stopped"))
        msg = "Control has stopped for motherboard safety.";
    else {
        static const char* urduMarkers[] = {
            " nahi", " hai", " karo", " gaya", " hua", " mein", " ke ",
            " ka ", " ki ", " par ", " aur ", " bhi", "dobara", "koshish"};
        bool urdu = false;
        for (const char* m : urduMarkers)
            if (contains(e, m)) { urdu = true; break; }
        if (!urdu && !rawError.empty()) {
            // Plain English from the core: show the first sentence part.
            msg = rawError.substr(0, rawError.find('|'));
            while (!msg.empty() && (msg.back() == ' ' || msg.back() == '\t'))
                msg.pop_back();
            if (!msg.empty() && msg.back() != '.') msg += '.';
        } else {
            msg = "The controller command failed.";
        }
    }
    if (contains(e, "restoration: confirmed"))
        msg += " RGB restoration: Confirmed.";
    else if (contains(e, "restoration: unconfirmed"))
        msg += " RGB restoration: Unconfirmed - the lighting was left "
               "as it is, not reset.";
    else if (contains(e, "restoration: unsupported"))
        msg += " RGB restoration: Unsupported on this device.";
    return msg;
}

RgbColor currentColor() { return g_color; }

EffectSettings currentSettings() {
    EffectSettings s;
    s.effect = g_effect;
    s.color = currentColor();
    s.brightness = g_brightness;
    s.speed = g_speed;
    s.direction = "forward";
    return s;
}

std::string effectLabel(const std::string& name) {
    if (name == "off") return "Off";
    if (name == "direct") return "Direct";
    std::string out;
    bool cap = true;
    for (char c : name) {
        if (c == '-') { out += ' '; cap = true; }
        else {
            out += cap ? (char)std::toupper((unsigned char)c) : c;
            cap = false;
        }
    }
    return out;
}

int directFps() { return 1 + g_speed * 59 / 100; }  // speed 0..100 -> 1..60

int ledCountFor(const std::string& key) {
    auto it = g_ledCounts.find(key);
    int v = it == g_ledCounts.end() ? 60 : it->second;
    return std::clamp(v, 1, 120);
}

// ---- settings file (AppSettingsManager + LED counts in same file) ----
// AppSettings has no LED-count fields and the core is not ours to
// change, so the counts live as one extra key in nrgb-settings.json,
// merged back in after every manager save (the manager rewrites the
// whole file from its struct and would otherwise drop the key).
bool mergeLedCountsIntoSettingsFile(std::string& error) {
    fs::path file = g_settingsManager->file();
    std::string text;
    Json json;
    std::string parseError;
    if (!readFile(file, text) || !Json::parse(text, json, parseError) ||
        !json.isObject()) {
        error = "settings file could not be read back";
        return false;
    }
    Json::Object root = json.asObject();
    Json::Object counts;
    for (const auto& [key, value] : g_ledCounts)
        counts[key] = Json(std::clamp(value, 1, 120));
    root["headerLedCounts"] = Json(counts);
    return atomicWriteFile(file, Json(root).dump(2), error);
}

bool saveSettings(std::string& englishError) {
    std::string error;
    normalizeAppSettings(g_settings);
    if (!g_settingsManager->save(g_settings, error) ||
        !mergeLedCountsIntoSettingsFile(error)) {
        englishError =
            "Settings could not be saved to nrgb-settings.json beside "
            "the app. Check that the folder is writable.";
        return false;
    }
    return true;
}

void loadSettingsAndLedCounts() {
    g_settingsManager = std::make_unique<AppSettingsManager>(
        g_exeDir / "nrgb-settings.json");
    std::string error;
    bool recovered = false;
    bool loadOk = g_settingsManager->load(g_settings, error, recovered,
                                         g_settingsUsedDefaults);
    normalizeAppSettings(g_settings);
    // A settings persistence problem is shown, never swallowed:
    // recovered-from-backup and corrupt-both-copies both reach the
    // Settings status line and the activity log.
    if (recovered) {
        g_settingsStatus =
            "Settings were recovered from the backup file because "
            "nrgb-settings.json was damaged. Check the toggles below.";
        addLog("WARN", g_settingsStatus);
    } else if (!loadOk || (!error.empty() && g_settingsUsedDefaults)) {
        g_settingsStatus =
            "Settings could not be read, so safe defaults are in use "
            "(startup and tray options off). Saving a toggle below "
            "will write a fresh settings file.";
        addLog("ERROR", g_settingsStatus);
    }
    // LED counts from the same file; default 60, clamped 1..120.
    std::string text;
    Json json;
    std::string parseError;
    if (readFile(g_settingsManager->file(), text) &&
        Json::parse(text, json, parseError) && json.isObject()) {
        if (const Json* counts = json.find("headerLedCounts");
            counts && counts->isObject()) {
            for (const auto& [key, value] : counts->asObject())
                g_ledCounts[key] =
                    std::clamp((int)value.asNumber(60), 1, 120);
        }
    }
}

// Built-in copies of the verified records, used only when
// device-database.json is not beside the EXE (the shipped portable
// EXE must still work on its own). Values match data/device-database
// .json; RAM control is absent; detection/status only.
DeviceRecord embeddedMotherboard() {
    DeviceRecord d;
    d.id = "asus-aura-0b05-19af";
    d.manufacturer = "ASUS";
    d.model = "TUF GAMING B850M-E WIFI AURA LED Controller";
    d.category = "motherboard";
    d.connection = "usb-hid";
    d.vid = AuraDriver::kVid;
    d.pid = AuraDriver::kPid;
    for (const auto& e : auraEffects()) d.effects.push_back(e.name);
    d.zoneCount = 4;
    d.brightnessSupport = true;
    d.speedSupport = true;
    d.saveRestoreSupport = true;
    d.driverVersion = "stage2-1";
    d.status = CompatibilityStatus::PartiallySupported;
    return d;
}
DeviceRecord embeddedMouse() {
    DeviceRecord d;
    d.id = "glorious-model-o-258a-0036";
    d.manufacturer = "Glorious";
    d.model = "Model O (wired)";
    d.category = "mouse";
    d.connection = "usb-hid";
    d.vid = 0x258A;
    d.pid = 0x0036;
    d.driverVersion = "stage2-1 (read-only)";
    d.status = CompatibilityStatus::DetectedOnly;
    return d;
}
DeviceRecord embeddedKeyboard() {
    DeviceRecord d;
    d.id = "bloody-ms68-1956-ba11";
    d.manufacturer = "Bloody";
    d.model = "MS68";
    d.category = "keyboard";
    d.connection = "usb-hid";
    d.vid = 0x1956;
    d.pid = 0xBA11;
    d.driverVersion = "none (unsupported)";
    d.status = CompatibilityStatus::Unsupported;
    return d;
}

void loadDatabase() {
    std::vector<fs::path> candidates = {
        g_exeDir / "data" / "device-database.json",
        g_exeDir / "device-database.json",
        g_exeDir / ".." / "data" / "device-database.json",
        fs::path("data") / "device-database.json",
        fs::path("..") / "data" / "device-database.json",
        fs::path("device-database.json"),
    };
    std::string error;
    for (const auto& path : candidates) {
        if (core().database.load(path, error)) {
            g_databaseFromFile = true;
            break;
        }
    }
    // Guarantee the verified records exist even if the file is missing
    // or incomplete, so detection stays honest either way.
    auto hasCategory = [](const char* category) {
        for (const auto& d : core().database.devices())
            if (d.category == category) return true;
        return false;
    };
    if (!hasCategory("motherboard")) core().database.add(embeddedMotherboard());
    if (!hasCategory("mouse")) core().database.add(embeddedMouse());
    if (!hasCategory("keyboard")) core().database.add(embeddedKeyboard());
    for (const auto& d : core().database.devices())
        if (d.category == "motherboard") { g_moboId = d.id; break; }
    // The database effect list omits "direct", but AuraDriver does
    // implement it (mode 0xFF + EC40 frames, packet-tested). Through
    // the safety gate an unlisted effect is refused AND trips the
    // motherboard halt, so listing Direct in the UI without this
    // would be a trap. Add exactly the driver-implemented names that
    // are missing, nothing invented.
    for (const auto& d : core().database.devices()) {
        if (d.category != "motherboard") continue;
        std::vector<std::string> missing;
        for (const auto& e : auraEffects())
            if (std::find(d.effects.begin(), d.effects.end(), e.name) ==
                d.effects.end())
                missing.push_back(e.name);
        if (!missing.empty()) {
            DeviceRecord amended = d;
            for (const auto& name : missing) amended.effects.push_back(name);
            // SelectionManager keys devices by id, so the amended copy
            // (added last) is the record detection/selection will use.
            core().database.add(amended);
        }
        break;
    }
}

// Chal rahe process naamon ki asal list (Toolhelp32 snapshot).
// Sirf naam parhe jate hain: koi process khola, roka ya band nahi
// kiya jata — vendor app ko terminate karne ka raasta is app mein
// hai hi nahi. Enumeration adhoori rahe to complete=false, aur
// ownership phir UnknownOwnership hi rahegi (verified-free ka dawa
// adhoori list par kabhi nahi).
struct ProcessScan {
    bool complete = false;
    std::vector<std::string> names;
};
ProcessScan enumerateProcessNames() {
    ProcessScan scan;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return scan;
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    if (!Process32FirstW(snapshot, &entry)) {
        CloseHandle(snapshot);
        return scan;
    }
    for (;;) {
        int n = WideCharToMultiByte(CP_UTF8, 0, entry.szExeFile, -1,
                                    nullptr, 0, nullptr, nullptr);
        if (n > 1) {
            std::string name((size_t)n - 1, '\0');
            WideCharToMultiByte(CP_UTF8, 0, entry.szExeFile, -1,
                                name.data(), n, nullptr, nullptr);
            // Sirf catalogue walay naam rakho: sainkadon aam process
            // naam store/match karna fazool tha. complete flag poori
            // enumeration ka sach rehta hai, is liye verified-free
            // ka faisla bilkul waisa hi hai.
            if (isVendorProcessName(name))
                scan.names.push_back(std::move(name));
        }
        if (!Process32NextW(snapshot, &entry)) {
            // ERROR_NO_MORE_FILES = list mukammal parhi gayi.
            scan.complete = GetLastError() == ERROR_NO_MORE_FILES;
            break;
        }
    }
    CloseHandle(snapshot);
    return scan;
}

// One detection pass: database scan + read-only controller probe +
// vendor-process scan. Startup and the user's Check Again button
// share this exact path, so a re-check can never behave differently
// from first detection. It never sends a lighting command and never
// clears a halt or safe mode on its own: ownership ke asal facts
// core ko jate hain (assessOwnershipWithFacts + ConflictManager),
// sirf vendor app chal raha hona conflict nahi banta, aur safe mode
// sirf Check Again par verified-free saboot se khulta hai, device
// deselected rehta hai (explicit select lazmi, auto-resume nahi).
void scanAndProbe() {
    // Ek hi HID enumeration poore check pass ke liye: detection aur
    // controller probe wahi list istemal karte hain. Pehle teen
    // enumerations hoti theen (scan, probe, phir dobara scan), aur
    // har enumeration har HID interface kholti hai.
    DetectionEngine detection(core().database, core().transport);
    std::vector<HidDeviceInfo> enumerated;
    bool enumerationOk = false;
    if (core().transport) {
        try {
            enumerated = core().transport->enumerate();
            enumerationOk = true;
        } catch (...) {
            enumerationOk = false;  // sachhai: presence pata nahi
        }
    }
    if (enumerationOk)
        core().selection.refresh(detection.scan(enumerated));
    else
        core().selection.refresh(detection.scan());
    std::string error;
    bool ok = core().aura->probeHardware(
        g_probe, error, enumerationOk ? &enumerated : nullptr);
    g_probeOk = ok && g_probe.discovered;
    if (g_probeOk) {
        for (int i = 1; i <= g_probe.argbChannels; ++i) {
            std::string key = "argb" + std::to_string(i);
            int count = ledCountFor(key);
            g_ledCounts[key] = count;
            core().aura->setHeaderLedCount(key, count);
        }
    }
    g_controllerPresent =
        g_probe.present || core().selection.view(g_moboId).present;
    if (!g_controllerPresent) {
        g_status =
            "Motherboard RGB controller not detected. ARGB headers are "
            "hidden and no commands will be sent.";
    } else if (!g_probeOk) {
        g_status =
            "The controller was found, but its reply could not be "
            "verified. ARGB headers are hidden and no commands will "
            "be sent.";
    } else {
        g_status = "Controller detected with " +
                   std::to_string(g_probe.argbChannels) +
                   (g_probe.argbChannels == 1 ? " ARGB header. "
                                               : " ARGB headers. ") +
                   "Tick a device, then choose an effect.";
    }
    // Ownership ke asal facts: chal rahe vendor process (catalogue
    // matching core mein), HID open ka exclusive-access saboot, aur
    // probe mukammal hua ya nahi. Sirf vendor app chal raha hona
    // conflict NAHI hai; exclusive/unknown par device safe mode mein
    // jata hai aur write band rehta hai. Controller laga hi na ho to
    // ownership ka sawal hi nahi — safe mode nahi lagaya jata, lekin
    // facts phir bhi sachhe rehte hain (probe adhoora = unknown).
    {
        ProcessScan scan = enumerateProcessNames();
        bool exclusive = !ok && isExclusiveAccessErrorText(error);
        OwnershipProbeInputs inputs;
        inputs.processScanComplete = scan.complete;
        inputs.runningProcesses = std::move(scan.names);
        inputs.exclusiveAccessError = exclusive;
        inputs.identityProbeResponded = g_probeOk;
        inputs.probeComplete = scan.complete && (g_probeOk || exclusive);
        OwnershipProbeAssessment assessed = assessOwnershipProbe(inputs);
        g_lastFacts = assessed.facts;
        g_lastEvidence = assessed.evidence;
        g_vendorAppRunning = assessed.primaryApplication;
        g_processScanComplete = scan.complete;
        if (g_controllerPresent || exclusive) {
            ConflictObservation obs;
            obs.application = assessed.primaryApplication;
            obs.processOrService = assessed.primaryProcess;
            obs.deviceId = g_moboId;
            obs.evidence = assessed.evidence;
            obs.detail = exclusive ? error : std::string();
            core().conflicts.observe(obs);
            core().selection.assessOwnershipWithFacts(
                g_moboId, assessed.facts,
                assessed.primaryApplication.empty()
                    ? "Unknown ownership"
                    : assessed.primaryApplication);
        }
        if (safeMode()) {
            // Core ne ownership chhod di hai; UI ticks bhi sachhe
            // rakho — deselected, koi auto-resume nahi.
            cancelPendingApply();
            g_selectedChannels.clear();
            g_appliedChannels.clear();
            g_controlActive = false;
            g_status =
                "Safe mode: " +
                (g_lastEvidence ==
                         OwnershipEvidence::ExclusiveAccessConflict
                     ? std::string("another program holds the controller "
                                   "exclusively")
                     : std::string("controller ownership could not be "
                                   "verified")) +
                (g_vendorAppRunning.empty()
                     ? std::string()
                     : " (" + g_vendorAppRunning + " is running)") +
                ", so N/RGB will not send commands. Close the other "
                "RGB program, then press Check again. N/RGB never "
                "closes another program for you.";
        } else if (!g_vendorAppRunning.empty() && g_probeOk) {
            // Chal raha hona conflict nahi hai — saaf batao, roko mat.
            g_status += " " + g_vendorAppRunning +
                        " is running; that alone is not a conflict, "
                        "so control stays available.";
        }
    }
    // Prune ticks for channels that no longer exist after a re-check
    // (for example a header count that changed), so Select All and
    // the selected count can never claim a vanished channel.
    std::set<std::string> valid{"onboard"};
    if (g_probeOk)
        for (int i = 1; i <= g_probe.argbChannels; ++i)
            valid.insert("argb" + std::to_string(i));
    for (auto it = g_selectedChannels.begin();
         it != g_selectedChannels.end();) {
        if (!valid.count(*it)) {
            g_appliedChannels.erase(*it);
            it = g_selectedChannels.erase(it);
        } else ++it;
    }
    if (g_selectedChannels.empty()) g_controlActive = false;
    rebuildRows();
}

void initCore() {
    if (!g_core) {
        g_core = std::make_unique<Core>();
        core().drivers.addDriver(core().aura);
        if (!g_exeDir.empty()) {
            std::string logError;
            core().logger.setPath((g_exeDir / "nrgb.log").string(),
                                  logError);
        }
    }
    loadDatabase();
    if (g_settings.automaticDetection) {
        scanAndProbe();
    } else {
        g_status =
            "Automatic detection is off, so no devices were checked "
            "yet. Press Check again to detect devices now.";
        rebuildRows();
    }
    // Nothing is pre-ticked: the user chooses what gets commands.
    core().aura->setSelectedChannels({});
    g_selectedChannels.clear();
    g_appliedChannels.clear();
    g_controlActive = false;
    rebuildRows();
    addLog(g_controllerPresent ? "INFO" : "WARN", g_status);
}

// "Check Again": re-run detection, the read-only probe and the
// vendor-process scan, then give the core the real facts
// (checkAgainWithFacts). Safe mode clears only on verified-free
// evidence — no RGB vendor app/service running and the controller
// identity probe answering — and the device stays deselected until
// the user ticks it again. A vendor app merely running is not a
// conflict, but it is also not proof of release, so safe mode stays
// until it is closed; N/RGB never closes it for the user. An
// incomplete probe stays UnknownOwnership and nothing is sent.
void checkAgain() {
    if (g_checking) return;
    g_pollPolicy.onUserActivity();
    g_pollPolicy.onDeviceCheckDone();
    bool wasPresent = g_controllerPresent;
    bool wasProbeOk = g_probeOk;
    int wasHeaders = g_probe.argbChannels;
    g_checking = true;
    g_status = "Checking connected devices again...";
    invalidate();
    if (g_hwnd) UpdateWindow(g_hwnd);  // loading state actually paints
    scanAndProbe();
    g_checking = false;
    g_pollPolicy.onScanResult(wasPresent != g_controllerPresent ||
                              wasProbeOk != g_probeOk ||
                              wasHeaders != g_probe.argbChannels);
    if (halted()) {
        g_status =
            "Checked again. Control is still stopped for motherboard "
            "safety; press Reset control when the issue is fixed. "
            "Nothing was sent.";
        addLog("WARN", g_status);
    } else if (safeMode() || core().ownership.hasConflict(g_moboId)) {
        bool cleared =
            core().selection.checkAgainWithFacts(g_moboId, g_lastFacts);
        if (cleared) {
            core().conflicts.clear(g_moboId);
            g_selectedChannels.clear();
            g_appliedChannels.clear();
            g_controlActive = false;
            g_status = "Checked again. Ownership is verified free and "
                       "safe mode is cleared; the device stays "
                       "deselected until you tick it yourself.";
            addLog("INFO", g_status);
        } else {
            std::string why;
            if (g_lastEvidence ==
                OwnershipEvidence::ExclusiveAccessConflict)
                why = "another program still holds the controller "
                      "exclusively";
            else if (g_lastEvidence ==
                     OwnershipEvidence::VendorAppRunningOnly)
                why = g_vendorAppRunning +
                      " is still running, so release of the device "
                      "cannot be verified yet";
            else if (!g_controllerPresent)
                why = "the controller was not detected, so ownership "
                      "cannot be verified";
            else
                why = "ownership still could not be verified";
            g_status = "Checked again. This device stays in safe mode "
                       "because " +
                       why +
                       ", so N/RGB will not send it commands. Close "
                       "the other RGB program yourself, then check "
                       "again.";
            addLog("WARN", g_status);
            showToast("Still in safe mode - no commands sent.", true);
        }
    } else {
        addLog("INFO", "Check again: " + g_status);
    }
    rebuildRows();
    invalidate();
}

// ---- profiles (core ProfileStore; UI only) ----
// A profile snapshot stores the motherboard entry plus one entry
// per channel ("onboard", "argb1", ...) so the exact ticked
// channels come back. Only detected, selectable channels are ever
// restored; keyboard/mouse/RAM entries in an imported profile are
// ignored on load and reported, never commanded.
void refreshProfileList() {
    g_profileList.clear();
    g_profileWarnings.clear();
    g_profilePreview.clear();
    if (!g_profileStore) return;
    g_profileStore->list(g_profileList, g_profileWarnings, g_activeProfile);
    // Cache the active profile's saved look for the panel preview.
    // Paint never does file IO; this refresh is the one place that
    // reads it, so the preview always shows what is actually saved.
    Profile saved;
    std::string error;
    bool recovered = false;
    if (!g_profileStore->load(g_activeProfile, saved, error, recovered)) {
        g_profilePreview = "Preview unavailable for \"" + g_activeProfile +
                           "\" - the saved profile could not be read.";
        return;
    }
    auto it = saved.devices.find(g_moboId);
    if (it == saved.devices.end() && !saved.devices.empty())
        it = saved.devices.begin();
    if (it == saved.devices.end()) {
        g_profilePreview = "Preview: \"" + g_activeProfile +
                           "\" has no saved lighting settings yet.";
        return;
    }
    const EffectSettings& st = it->second.settings;
    char hex[16];
    std::snprintf(hex, sizeof(hex), "#%02X%02X%02X", st.color.r,
                  st.color.g, st.color.b);
    int selected = 0;
    for (const auto& [id, entry] : saved.devices)
        if (entry.selected && id != g_moboId) selected++;
    g_profilePreview =
        "Preview: " + effectLabel(st.effect) + " - " + hex +
        " - Brightness " + std::to_string(st.brightness) +
        "% - Speed " + std::to_string(st.speed) + "% - " +
        std::to_string(selected) +
        " selected channel(s)/device(s) saved" +
        (recovered ? " (recovered from backup)" : "") + ".";
}

void initProfiles() {
    g_profileStore = std::make_unique<ProfileStore>(g_exeDir / "profiles");
    std::string error;
    if (!g_profileStore->ensureDefault(error)) {
        std::string msg =
            "Profiles could not be prepared beside the app. Check "
            "that the folder is writable.";
        addLog("ERROR", msg);
        g_settingsStatus = msg;
    }
    std::string wanted = g_settings.activeProfile;
    if (!wanted.empty() && g_profileStore->exists(wanted))
        g_activeProfile = wanted;
    else {
        std::string def = g_profileStore->defaultProfile();
        g_activeProfile = def.empty() ? "Default" : def;
    }
    refreshProfileList();
    for (const auto& w : g_profileWarnings)
        addLog("WARN", "Profile file skipped: " + w);
    // Restore the saved look (effect/colour/brightness/speed) from
    // the active profile when automatic profile loading is on.
    // Selection is NOT auto-ticked and nothing is sent: the user
    // still chooses what receives commands.
    if (g_settings.automaticProfileLoading) {
        Profile profile;
        bool recovered = false;
        if (g_profileStore->load(g_activeProfile, profile, error,
                                 recovered)) {
            auto it = profile.devices.find(g_moboId);
            if (it == profile.devices.end() && !profile.devices.empty())
                it = profile.devices.begin();
            if (it != profile.devices.end()) {
                const EffectSettings& st = it->second.settings;
                if (findAuraEffect(st.effect)) g_effect = st.effect;
                g_brightness = std::clamp(st.brightness, 0, 100);
                g_speed = std::clamp(st.speed, 0, 100);
                g_color = st.color;
            }
            if (recovered)
                addLog("WARN", "Profile \"" + g_activeProfile +
                                   "\" was recovered from its backup.");
        }
    }
}

// ---- device rows: only what detection/probe actually found ----
void rebuildRows() {
    g_rows.clear();
    if (!g_core) return;
    NrgbDashboard dash = buildNrgbDashboard(
        core().selection, core().aura->channels(), g_probeOk,
        g_selectedChannels, "Default", currentSettings());
    bool moboShown = false;
    for (const auto& r : dash.devices) {
        Row row;
        row.key = r.key;
        row.name = r.displayName;
        row.category = r.category;
        if (r.category == "motherboard") {
            moboShown = true;
            row.icon = 0;
            row.toggleOn = g_selectedChannels.count("onboard") != 0;
            row.toggleEnabled = controllerUsable() &&
                                g_probe.mainboardLeds > 0 && !halted() &&
                                !safeMode();
            if (halted() || safeMode()) {
                row.subtitle = "Onboard RGB - Control stopped for safety";
                row.dot = REDC;
            } else if (!g_probeOk) {
                row.subtitle =
                    "Onboard RGB - Controller reply could not be verified";
                row.dot = AMBER;
            } else if (g_probe.mainboardLeds <= 0) {
                row.subtitle = "Onboard RGB - No onboard lights detected";
                row.dot = GREY;
            } else if (g_controlActive && row.toggleOn) {
                row.subtitle = "Onboard RGB - RGB ON";
                row.dot = GREEN;
            } else {
                row.subtitle =
                    "Onboard RGB - Partially supported, detected";
                row.dot = AMBER;
            }
        } else if (r.category == "argb-header") {
            row.icon = 1;
            row.isHeader = true;
            row.toggleOn = g_selectedChannels.count(r.key) != 0;
            row.toggleEnabled =
                controllerUsable() && !halted() && !safeMode();
            if (halted() || safeMode()) {
                row.subtitle = "5V ARGB - Control stopped for safety";
                row.dot = REDC;
            } else if (g_controlActive && row.toggleOn) {
                row.subtitle = "5V ARGB - RGB ON";
                row.dot = GREEN;
            } else {
                // Occupancy cannot be detected electrically; the
                // footer spells this out, the row stays short enough
                // to never run under the LED stepper.
                row.subtitle = "5V ARGB - Fan or strip unknown";
                row.dot = AMBER;
            }
        } else if (r.category == "keyboard") {
            row.icon = 2;
            row.toggleOn = false;
            row.toggleEnabled = false;
            row.subtitle = "USB - Unsupported, no commands are sent";
            row.dot = REDC;
        } else if (r.category == "mouse") {
            row.icon = 3;
            row.toggleOn = false;
            row.toggleEnabled = false;
            row.subtitle = "USB - Detected only, lighting test pending";
            row.dot = AMBER;
        } else {
            continue;  // unknown categories never reach the screen
        }
        g_rows.push_back(std::move(row));
    }
    if (!moboShown) {
        // Controller not found: no header rows at all, just one honest
        // Motherboard row (plus Keyboard/Mouse above if detected).
        Row row;
        row.key = g_moboId;
        row.name = "Motherboard";
        row.category = "motherboard";
        row.icon = 0;
        row.toggleOn = false;
        row.toggleEnabled = false;
        row.subtitle = g_controllerPresent
                           ? "Onboard RGB - Controller reply could not be verified"
                           : "Onboard RGB - Controller not detected";
        row.dot = g_controllerPresent ? AMBER : GREY;
        g_rows.insert(g_rows.begin(), std::move(row));
    }
    // RGB RAM (v0.13.0): real SMBIOS detection, honest status.
    // Toggle stays disabled until a verified control path passes a
    // physical test; no SMBus write exists in this build.
    static std::vector<RamModuleInfo> ramModules;
    static bool ramScanned = false;
    if (!ramScanned) {
        ramScanned = true;
        ramModules = detectRamModulesWindows();
    }
    for (const auto& m : ramModules) {
        Row row;
        row.key = "ram-" + m.locator;
        row.name = "RAM " + (m.locator.empty() ? std::string("DIMM") : m.locator);
        row.category = "ram";
        row.icon = 0;
        row.toggleOn = false;
        row.toggleEnabled = false;
        std::string gb = m.capacityMb
            ? std::to_string(m.capacityMb / 1024) + " GB - " : "";
        row.subtitle = gb + toString(m.brand) +
                       (m.rgbCapable ? " RGB - " : " - ") +
                       toString(m.status) +
                       (m.rgbCapable ? ", control pending verification"
                                     : ", no RGB identified");
        row.dot = m.rgbCapable ? AMBER : GREY;
        g_rows.push_back(std::move(row));
    }
}

// ---- drawing helpers ----
// Fonts cached hain (sizes ginay-chunay hain). Brush/pen ke liye
// stock DC_BRUSH/DC_PEN + rang set karna hai: pehle har naye rang
// ka brush/pen cache mein hamesha ke liye jama hota tha (colour bar
// ke sainkadon rang, toggle animation ke har frame ka blend), yani
// GDI objects session bhar barhte rehte thay. Ab growth band hai;
// sirf chaudi pen (width>1) chhote bounded cache mein hai.

std::string applySignature() {
    RgbColor c = currentColor();
    std::string sig = g_effect + "|" + std::to_string(c.r) + "," +
                      std::to_string(c.g) + "," + std::to_string(c.b) +
                      "|" + std::to_string(g_brightness) + "|" +
                      std::to_string(g_speed) + "|";
    for (const auto& key : g_selectedChannels) sig += key + ";";
    return sig;
}
void cancelPendingApply() {
    g_applyDirty = false;
    if (g_hwnd && g_applyTimerRunning) KillTimer(g_hwnd, TIMER_APPLY);
    g_applyTimerRunning = false;
}
// After a failed write the core has already stopped control (safe
// mode / motherboard halt). Mirror that honestly: ticks off, no
// automatic retry, English reason in the status line.
void noteApplyFailure(const std::string& error) {
    g_controlActive = false;
    g_lastAppliedSig.clear();
    g_status = englishReason(error);
    if (halted() || safeMode()) {
        g_selectedChannels.clear();
        g_appliedChannels.clear();
        g_status +=
            " All control has stopped and nothing will be sent again "
            "until you press Reset control.";
    }
    updateTrayTooltip();
    notifyError(g_status);
    rebuildRows();
    invalidate();
}

bool applyCurrent() {
    cancelPendingApply();
    if (!g_effectsEnabled) {
        g_status =
            "Effects are paused, so nothing was sent. Turn Effects "
            "back on in the tray menu to apply changes.";
        rebuildRows();
        invalidate();
        return false;
    }
    if (g_selectedChannels.empty()) {
        g_status = "Tick a device first - changes apply only to "
                   "selected channels.";
        rebuildRows();
        invalidate();
        return false;
    }
    if (halted() || safeMode()) {
        g_status =
            "Control has stopped for motherboard safety. Nothing will "
            "be sent until you press Reset control.";
        rebuildRows();
        invalidate();
        return false;
    }
    if (!controllerUsable()) {
        g_status = g_controllerPresent
                       ? "The controller reply could not be verified, so "
                         "no command was sent."
                       : "The motherboard RGB controller was not found, "
                         "so no command was sent.";
        rebuildRows();
        invalidate();
        return false;
    }
    // Conflict re-check on every apply (ASUS universal phase): a
    // vendor RGB app (Armoury Crate/Aura, MSI Center, ...) that
    // started AFTER the last scan must not be fought over the same
    // controller. A vendor app that was already running at scan
    // time is not by itself a conflict; a newly appeared one pauses
    // control into safe behaviour until the user presses Check
    // again and re-ticks. N/RGB never closes the other program.
    {
        ProcessScan scan = enumerateProcessNames();
        if (scan.complete) {
            OwnershipProbeInputs inputs;
            inputs.processScanComplete = true;
            inputs.runningProcesses = scan.names;
            inputs.identityProbeResponded = g_probeOk;
            inputs.probeComplete = g_probeOk;
            OwnershipProbeAssessment assessed =
                assessOwnershipProbe(inputs);
            if (!assessed.primaryApplication.empty() &&
                assessed.primaryApplication != g_vendorAppRunning) {
                g_vendorAppRunning = assessed.primaryApplication;
                g_selectedChannels.clear();
                g_appliedChannels.clear();
                g_controlActive = false;
                g_lastAppliedSig.clear();
                core().aura->setSelectedChannels({});
                g_status = assessed.primaryApplication +
                           " started after the last check, so N/RGB "
                           "paused control instead of fighting over "
                           "the controller. Close it or press Check "
                           "again, then tick a device yourself. "
                           "Nothing was sent.";
                addLog("WARN", g_status);
                rebuildRows();
                invalidate();
                return false;
            }
        }
    }
    std::string sig = applySignature();
    if (sig == g_lastAppliedSig && g_controlActive) return true;
    if (!core().selection.isActive(g_moboId)) {
        std::string reason;
        if (!core().selection.select(g_moboId, reason)) {
            g_status = englishReason(reason) + " Nothing was sent.";
            rebuildRows();
            invalidate();
            return false;
        }
    }
    for (const auto& key : g_selectedChannels)
        if (key != "onboard")
            core().aura->setHeaderLedCount(key, ledCountFor(key));
    core().aura->setSelectedChannels(g_selectedChannels);
    std::string error;
    if (!core().selection.applyEffect(g_moboId, currentSettings(), error)) {
        noteApplyFailure(error);
        return false;
    }
    for (const auto& key : g_selectedChannels) g_appliedChannels.insert(key);
    g_controlActive = true;
    g_lastAppliedSig = sig;
    int n = (int)g_selectedChannels.size();
    if (g_effect == "off")
        g_status = "Lights turned off on " + std::to_string(n) +
                   (n == 1 ? " selected channel." : " selected channels.");
    else if (g_effect == "direct")
        g_status =
            "Direct frame sent to " + std::to_string(n) +
            (n == 1 ? " selected channel" : " selected channels") +
            " using each header's LED count.";
    else
        g_status = "Applied " + effectLabel(g_effect) + " to " +
                   std::to_string(n) +
                   (n == 1 ? " selected channel." : " selected channels.");
    updateTrayTooltip();
    rebuildRows();
    invalidate();
    return true;
}

// Throttled apply while dragging sliders/colour, so a drag does not
// flood the controller with writes. Direct mode's frame rate is the
// cap; firmware effects use a fixed gentle interval.
void scheduleApply() {
    g_applyDirty = true;
    if (!g_hwnd || g_applyTimerRunning) return;
    int interval = g_effect == "direct"
                       ? std::clamp(1000 / std::max(1, directFps()), 16, 1000)
                       : 160;
    SetTimer(g_hwnd, TIMER_APPLY, (UINT)interval, nullptr);
    g_applyTimerRunning = true;
}

// Restore the default rainbow on exactly the given channels (never
// AuraDriver::restore, which would touch every header). Firmware
// note: all ARGB headers share one controller effect mode, so when
// other headers stay selected the caller re-applies their effect
// afterwards and says so in the status line.
bool restoreChannels(const std::set<std::string>& channels,
                     const std::string& label) {
    if (channels.empty()) return true;
    core().aura->setSelectedChannels(channels);
    EffectSettings rainbow;
    rainbow.effect = "rainbow";
    rainbow.color = {255, 255, 255};
    rainbow.brightness = 100;
    rainbow.speed = 50;
    std::string error;
    if (!core().selection.applyEffect(g_moboId, rainbow, error)) {
        noteApplyFailure(error);
        return false;
    }
    for (const auto& key : channels) g_appliedChannels.erase(key);
    g_lastAppliedSig.clear();
    g_status = label + " - default rainbow restored there.";
    rebuildRows();
    invalidate();
    return true;
}

void toggleChannel(const Row& row) {
    if (!row.toggleEnabled) return;
    std::string key = row.category == "motherboard" ? "onboard" : row.key;
    if (!g_selectedChannels.count(key)) {
        g_selectedChannels.insert(key);
        if (!g_effectsEnabled) {
            g_status = row.name +
                       " selected. Effects are paused, so nothing was "
                       "sent yet.";
            rebuildRows();
            invalidate();
        } else {
            applyCurrent();
        }
        return;
    }
    g_selectedChannels.erase(key);
    bool wasApplied = g_appliedChannels.count(key) != 0;
    bool canRestore = wasApplied && core().selection.isActive(g_moboId) &&
                      controllerUsable() && !halted() && !safeMode();
    if (!canRestore) {
        g_status = row.name +
                   " deselected. Nothing had been sent to it, so no "
                   "restore was needed.";
        if (g_selectedChannels.empty()) g_controlActive = false;
        rebuildRows();
        invalidate();
        return;
    }
    if (!restoreChannels({key}, row.name + " deselected")) return;
    if (g_selectedChannels.empty()) {
        g_controlActive = false;
        rebuildRows();
        invalidate();
        return;
    }
    if (g_effectsEnabled) {
        std::string restored = g_status;
        if (applyCurrent()) {
            g_status = restored + " " + g_status;
            bool headerShared = row.isHeader;
            if (headerShared) {
                for (const auto& k : g_selectedChannels)
                    if (k != "onboard") {
                        g_status +=
                            " Headers share one controller effect mode, "
                            "so your selected headers were re-applied.";
                        break;
                    }
            }
            rebuildRows();
            invalidate();
        }
    } else {
        g_status +=
            " Effects are paused, so the remaining channels were not "
            "re-applied.";
        rebuildRows();
        invalidate();
    }
}


// ---- profile actions (dropdown panel) ----

void resetControl() {
    // The click itself is the user's explicit reset. Fresh real
    // facts first (detection + identity probe + vendor-process
    // scan): reset goes ahead only on verified-free evidence, or
    // when a vendor app is merely running with no conflict on
    // record (running alone is not a conflict). Unknown ownership
    // or an exclusive-access conflict refuses the reset — the core
    // decides from evidenceFromFacts, never a hardcoded unknown,
    // and nothing auto-resumes afterwards.
    scanAndProbe();
    OwnershipEvidence evidence = evidenceFromFacts(g_lastFacts);
    bool mayReset =
        evidence == OwnershipEvidence::VerifiedFree ||
        (evidence == OwnershipEvidence::VendorAppRunningOnly &&
         !core().ownership.hasConflict(g_moboId) &&
         !core().conflicts.hasConflict(g_moboId));
    if (mayReset &&
        core().selection.resetSafety(g_moboId, true, evidence)) {
        core().conflicts.clear(g_moboId);
        g_selectedChannels.clear();
        g_appliedChannels.clear();
        g_controlActive = false;
        g_lastAppliedSig.clear();
        g_status =
            "Control reset. Nothing is selected - tick a device to "
            "start again.";
    } else {
        std::string why;
        if (evidence ==
            OwnershipEvidence::ExclusiveAccessConflict)
            why = "another program holds the controller exclusively";
        else if (evidence == OwnershipEvidence::VendorAppRunningOnly)
            why = g_vendorAppRunning +
                  " is still running and a conflict is on record";
        else if (!g_controllerPresent)
            why = "the controller was not detected";
        else
            why = "ownership could not be verified";
        g_status = "Control could not be reset yet because " + why +
                   ". Close the other RGB program yourself, then "
                   "press Check again or Reset control. Nothing "
                   "was sent.";
        addLog("WARN", g_status);
        showToast("Reset refused - no commands sent.", true);
    }
    updateTrayTooltip();
    rebuildRows();
    invalidate();
}


// ---- settings toggles ----
void toggleSetting(int index) {
    bool* fields[7] = {&g_settings.startWithWindows,
                       &g_settings.startMinimized,
                       &g_settings.minimizeToTray,
                       &g_settings.backgroundMode,
                       &g_settings.automaticDetection,
                       &g_settings.automaticProfileLoading,
                       &g_settings.eventDriven};
    static const char* labels[7] = {
        "Start with Windows", "Start minimized", "Minimize to tray",
        "Background mode", "Automatic detection",
        "Automatic profile loading", "Event-driven detection"};
    bool before[7];
    for (int i = 0; i < 7; i++) before[i] = *fields[i];
    auto restore = [&] {
        for (int i = 0; i < 7; i++) *fields[i] = before[i];
    };
    *fields[index] = !*fields[index];
    bool turnedOn = *fields[index];
    normalizeAppSettings(g_settings);
    // Background mode needs Minimize to tray; the core turns it back
    // off rather than forcing the tray on. Say so plainly.
    if (index == 3 && turnedOn && !g_settings.backgroundMode) {
        g_settingsStatus =
            "Background mode needs Minimize to tray, so it stayed off. "
            "Turn on Minimize to tray first.";
        addLog("WARN", g_settingsStatus);
        invalidate();
        return;
    }
    std::string error;
    if (!saveSettings(error)) {
        restore();
        g_settingsStatus = error;
        notifyError(error);
        invalidate();
        return;
    }
    // Registry only ever changes on the user's own tick (or when the
    // minimized flag inside the registered command changes).
    bool registryRelevant =
        index == 0 || (index == 1 && g_settings.startWithWindows);
    if (registryRelevant) {
        std::string regError;
        if (!applyStartWithWindowsPlan(
                planStartWithWindows(g_settings, g_exePath), regError)) {
            restore();
            std::string ignored;
            if (!saveSettings(ignored)) {
                // Rollback save failed too: say both, hide neither.
                g_settingsStatus =
                    "Start with Windows could not be changed in the "
                    "Windows registry, and putting the setting back "
                    "also failed to save. " + ignored;
            } else {
                g_settingsStatus =
                    "Start with Windows could not be changed in the "
                    "Windows registry, so the setting was put back.";
            }
            notifyError(g_settingsStatus);
            invalidate();
            return;
        }
    }
    g_settingsStatus = std::string(labels[index]) +
                       (*fields[index] ? " turned on." : " turned off.") +
                       " Saved to nrgb-settings.json.";
    if (index == 2 && !g_settings.minimizeToTray && before[3])
        g_settingsStatus +=
            " Background mode was turned off too, because it needs "
            "Minimize to tray.";
    if (index >= 4)
        g_settingsStatus += " This applies from the next start; "
                            "Check again on Home always works.";
    addLog("INFO", g_settingsStatus);
    invalidate();
}

// ---- tray ----
void updateTrayTooltip() {
    if (!g_trayAvailable) return;
    const char* tip = halted() || safeMode()
                          ? "N/RGB - Control stopped"
                          : g_effectsEnabled ? "N/RGB - Running"
                                             : "N/RGB - Effects paused";
    lstrcpynA(g_tray.szTip, tip, sizeof(g_tray.szTip));
    Shell_NotifyIconA(NIM_MODIFY, &g_tray);
}
bool trayAdd(HWND h) {
    g_tray.cbSize = sizeof(g_tray);
    g_tray.hWnd = h;
    g_tray.uID = 1;
    g_tray.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_tray.uCallbackMessage = WM_TRAY;
    HICON icon = LoadIconA(GetModuleHandleA(nullptr),
                           MAKEINTRESOURCEA(101));
    g_tray.hIcon = icon ? icon : LoadIconA(nullptr, IDI_APPLICATION);
    lstrcpynA(g_tray.szTip, "N/RGB - Running", sizeof(g_tray.szTip));
    g_trayAvailable = Shell_NotifyIconA(NIM_ADD, &g_tray) != FALSE;
    updateTrayTooltip();
    return g_trayAvailable;
}
void trayRemove() {
    if (g_trayAvailable) Shell_NotifyIconA(NIM_DELETE, &g_tray);
    g_trayAvailable = false;
}
void showMainWindow(HWND h) {
    ShowWindow(h, SW_SHOW);
    if (IsIconic(h)) ShowWindow(h, SW_RESTORE);
    SetForegroundWindow(h);
    invalidate();
}
void trayMenu(HWND h) {
    POINT pt;
    GetCursorPos(&pt);
    HMENU menu = CreatePopupMenu();
    AppendMenuA(menu, MF_STRING, 301, "Open N/RGB");
    AppendMenuA(menu, MF_STRING | (g_effectsEnabled ? MF_CHECKED : 0), 303,
                "Effects");
    AppendMenuA(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuA(menu, MF_STRING, 302, "Exit");
    SetForegroundWindow(h);
    UINT cmd = TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD, pt.x,
                              pt.y, 0, h, nullptr);
    PostMessageA(h, WM_NULL, 0, 0);
    DestroyMenu(menu);
    if (cmd == 301) {
        showMainWindow(h);
    } else if (cmd == 303) {
        g_effectsEnabled = !g_effectsEnabled;
        updateTrayTooltip();
        if (g_effectsEnabled) {
            if (!g_selectedChannels.empty()) {
                applyCurrent();
            } else {
                g_status =
                    "Effects turned on. Tick a device to apply lighting.";
                rebuildRows();
                invalidate();
            }
        } else {
            cancelPendingApply();
            g_status =
                "Effects paused. The lights stay as they are and "
                "changes will not be sent until Effects is back on.";
            rebuildRows();
            invalidate();
        }
    } else if (cmd == 302) {
        g_quitting = true;
        DestroyWindow(h);
    }
}


void pickEffect(const std::string& picked) {
    g_effectOpen = false;
    if (picked == g_effect) {
        invalidate();
        return;
    }
    g_effect = picked;
    if (!g_selectedChannels.empty() && g_effectsEnabled)
        applyCurrent();
    else {
        g_status = "Effect: " + effectLabel(g_effect) +
                   (g_selectedChannels.empty()
                        ? ". Tick a device to apply it."
                        : ". Effects are paused, so nothing was sent.");
        rebuildRows();
        invalidate();
    }
}

// One-click colour preset / white choice. Applies through the same
// safety gate as every other change; with nothing ticked it only
// updates the preview and says so.

// ===================== design UI (fresh) =====================
double g_animT = 0;                 // LED strip clock (seconds)
DWORD g_lastTick = 0;
DWORD g_pageStart = 0;              // page transition start
std::map<std::string, double> g_knob;   // toggle knob 0..1 (animated)
std::map<std::string, double> g_hoverA; // hover fade 0..1
double g_dropAnim = 0;              // effect dropdown open 0..1
bool g_animDirty = true;            // a hover/knob/slider still moving
std::map<std::string, double> g_sliderShown;  // smoothed slider knob

COLORREF blendC(COLORREF a, COLORREF b, double t) {
    t = std::clamp(t, 0.0, 1.0);
    auto ch = [&](int x, int y) { return (int)std::lround(x + (y - x) * t); };
    return RGB(ch(GetRValue(a), GetRValue(b)),
               ch(GetGValue(a), GetGValue(b)),
               ch(GetBValue(a), GetBValue(b)));
}
HFONT fontFor(int px, int weight, bool italic = false) {
    static std::map<std::tuple<int,int,bool>, HFONT> cache;
    auto key = std::make_tuple(px, weight, italic);
    auto it = cache.find(key);
    if (it != cache.end()) return it->second;
    HFONT f = CreateFontA(-px, 0, 0, 0, weight, italic ? TRUE : FALSE,
                          0, 0, DEFAULT_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                          CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE,
                          "Segoe UI");
    cache[key] = f;
    return f;
}
void fillR(HDC dc, RECT r, COLORREF c) {
    SetDCBrushColor(dc, c);
    FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
}
void rr(HDC dc, RECT r, int rad, COLORREF fill, COLORREF lineC, int lw = 1) {
    SetDCBrushColor(dc, fill);
    SetDCPenColor(dc, lineC);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(DC_BRUSH));
    HGDIOBJ op = SelectObject(dc, GetStockObject(DC_PEN));
    // pen width via a cached pen when >1
    HPEN wide = nullptr;
    if (lw > 1) { wide = CreatePen(PS_SOLID, lw, lineC); SelectObject(dc, wide); }
    RoundRect(dc, r.left, r.top, r.right, r.bottom, rad * 2, rad * 2);
    SelectObject(dc, ob); SelectObject(dc, op);
    if (wide) DeleteObject(wide);
}
void txt(HDC dc, const std::string& s, int x, int y, int px, int weight,
         COLORREF c) {
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, c);
    SelectObject(dc, fontFor(px, weight));
    TextOutA(dc, x, y, s.c_str(), (int)s.size());
}
int txtW(HDC dc, const std::string& s, int px, int weight) {
    SelectObject(dc, fontFor(px, weight));
    SIZE sz{}; GetTextExtentPoint32A(dc, s.c_str(), (int)s.size(), &sz);
    return sz.cx;
}
void txtR(HDC dc, const std::string& s, RECT r, int px, int weight,
          COLORREF c, UINT flags = DT_LEFT | DT_VCENTER | DT_SINGLELINE) {
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, c);
    SelectObject(dc, fontFor(px, weight));
    DrawTextA(dc, s.c_str(), (int)s.size(), &r, flags | DT_END_ELLIPSIS);
}
void ln(HDC dc, int x1, int y1, int x2, int y2, COLORREF c, int w = 2) {
    HPEN p = CreatePen(PS_SOLID, w, c);
    HGDIOBJ op = SelectObject(dc, p);
    MoveToEx(dc, x1, y1, nullptr); LineTo(dc, x2, y2);
    SelectObject(dc, op); DeleteObject(p);
}
void circ(HDC dc, int cx, int cy, int r, COLORREF fill, COLORREF lineC) {
    SetDCBrushColor(dc, fill); SetDCPenColor(dc, lineC);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(DC_BRUSH));
    HGDIOBJ op = SelectObject(dc, GetStockObject(DC_PEN));
    Ellipse(dc, cx - r, cy - r, cx + r, cy + r);
    SelectObject(dc, ob); SelectObject(dc, op);
}
void ring(HDC dc, int cx, int cy, int r, COLORREF c, int w = 2) {
    HPEN pen = CreatePen(PS_SOLID, w, c);
    HGDIOBJ op = SelectObject(dc, pen);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Ellipse(dc, cx - r, cy - r, cx + r, cy + r);
    SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(pen);
}
// Horizontal gradient clipped to a rounded rectangle (nav, Apply,
// accent bars, slider fill). No GDI+ needed, no flicker: drawn into
// the same double-buffered memory DC as everything else.
void gradR(HDC dc, RECT r, int rad, COLORREF c1, COLORREF c2) {
    // Clip regions use DEVICE coordinates, and the paint canvas is
    // 2x supersampled, so logical rect must be doubled here or the
    // gradient lands at half position/size (invisible selected nav).
    HRGN clip = CreateRoundRectRgn(r.left * 2, r.top * 2,
                                   (r.right + 1) * 2, (r.bottom + 1) * 2,
                                   rad * 4, rad * 4);
    SelectClipRgn(dc, clip);
    int w = std::max(1, (int)(r.right - r.left));
    for (int x = r.left; x < r.right; ++x)
        fillR(dc, {x, r.top, x + 1, r.bottom},
              blendC(c1, c2, (double)(x - r.left) / w));
    SelectClipRgn(dc, nullptr);
    DeleteObject(clip);
}
// Status dot with a soft pulse halo (only green/active dots pulse;
// the timer only runs frames while something actually animates).
void pulseDot(HDC dc, int cx, int cy, COLORREF c, bool pulse) {
    if (pulse) {
        double a = 0.5 + 0.5 * std::sin(g_animT * 3.0);
        int r = 6 + (int)std::lround(a * 3);
        circ(dc, cx, cy, r, blendC(CARD, c, 0.10 + 0.12 * a),
             blendC(CARD, c, 0.10 + 0.12 * a));
    }
    circ(dc, cx, cy, 4, c, c);
}
// Purple sine-wave ribbon layer (sidebar bottom, v0 design).
void waveLayer(HDC dc, RECT r) {
    rr(dc, r, 12, RGB(13, 10, 36), BORDER);
    HRGN clip = CreateRoundRectRgn(r.left * 2, r.top * 2,
                                   (r.right + 1) * 2, (r.bottom + 1) * 2,
                                   48, 48);  // device coords: canvas is 2x
    SelectClipRgn(dc, clip);
    int mid = (r.top + r.bottom) / 2;
    for (int k = 0; k < 14; ++k) {
        double off = (k - 7) * 1.6;
        double amp = 22 + 6 * std::sin(k * 0.7);
        double bright = 0.35 + 0.65 * std::sin(3.14159265 * k / 13);
        COLORREF c = blendC(RGB(13, 10, 36), RGB(192, 132, 252), bright);
        POINT pts[61];
        for (int i = 0; i <= 60; ++i) {
            double x = r.left + (r.right - r.left) * i / 60.0;
            double y = mid + off +
                amp * std::sin(i / 60.0 * 3.14159265 * 2.2 + k * 0.35);
            pts[i] = {(LONG)std::lround(x), (LONG)std::lround(y)};
        }
        HPEN pen = CreatePen(PS_SOLID, 2, c);
        HGDIOBJ op = SelectObject(dc, pen);
        Polyline(dc, pts, 61);
        SelectObject(dc, op); DeleteObject(pen);
    }
    SelectClipRgn(dc, nullptr);
    DeleteObject(clip);
    // Re-stroke border without hiding the waves: transparent fill.
    SetDCBrushColor(dc, RGB(13, 10, 36));
    HPEN pen = CreatePen(PS_SOLID, 1, BORDER);
    HGDIOBJ op = SelectObject(dc, pen);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    RoundRect(dc, r.left, r.top, r.right, r.bottom, 24, 24);
    SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(pen);
}
bool inR(POINT p, RECT r) {
    return p.x >= r.left && p.x < r.right && p.y >= r.top && p.y < r.bottom;
}
double hoverAmt(const std::string& key, bool hot) {
    double& v = g_hoverA[key];
    v += ((hot ? 1.0 : 0.0) - v) * 0.25;
    if (std::fabs(v - (hot ? 1 : 0)) < 0.01) v = hot ? 1 : 0;
    else g_animDirty = true;
    return v;
}
// Animated toggle, design size 38x22, knob slides 200ms-style.
void toggle(HDC dc, int x, int y, bool on, bool enabled,
            const std::string& key) {
    double& k = g_knob[key];
    double target = on ? 1.0 : 0.0;
    if (g_knob.find(key) == g_knob.end()) k = target;
    k += (target - k) * 0.30;
    if (std::fabs(k - target) < 0.01) k = target;
    else g_animDirty = true;
    COLORREF track = blendC(BORDER, PURPLE, k);
    if (!enabled) track = blendC(track, BG, 0.45);
    rr(dc, {x, y, x + 38, y + 22}, 11, track, track);
    int kx = x + 3 + (int)std::lround(k * 16);
    circ(dc, kx + 8, y + 11, 8, enabled ? TEXT : MUTED,
         enabled ? TEXT : MUTED);
}
// ---- icons (design stroke style, 18px in 36px tile / nav) ----
void iconNav(HDC dc, int kind, int cx, int cy, COLORREF c) {
    switch (kind) {
    case 0: // home
        ln(dc, cx - 8, cy - 1, cx, cy - 8, c); ln(dc, cx, cy - 8, cx + 8, cy - 1, c);
        ln(dc, cx - 6, cy - 3, cx - 6, cy + 8, c); ln(dc, cx + 6, cy - 3, cx + 6, cy + 8, c);
        ln(dc, cx - 6, cy + 8, cx + 6, cy + 8, c);
        ln(dc, cx - 2, cy + 8, cx - 2, cy + 2, c); ln(dc, cx + 2, cy + 2, cx + 2, cy + 8, c);
        ln(dc, cx - 2, cy + 2, cx + 2, cy + 2, c); break;
    case 1: // sync arrows
        ln(dc, cx - 7, cy - 2, cx - 3, cy - 6, c); ln(dc, cx - 3, cy - 6, cx + 5, cy - 6, c);
        ln(dc, cx + 5, cy - 6, cx + 5, cy - 1, c); ln(dc, cx + 1, cy - 5, cx + 5, cy - 1, c);
        ln(dc, cx + 7, cy + 2, cx + 3, cy + 6, c); ln(dc, cx + 3, cy + 6, cx - 5, cy + 6, c);
        ln(dc, cx - 5, cy + 6, cx - 5, cy + 1, c); ln(dc, cx - 1, cy + 5, cx - 5, cy + 1, c);
        break;
    case 2: // bulb
        circ(dc, cx, cy - 2, 6, BG, c);
        ln(dc, cx - 3, cy + 6, cx + 3, cy + 6, c); ln(dc, cx - 2, cy + 9, cx + 2, cy + 9, c);
        break;
    case 3: // shield check
        ln(dc, cx, cy - 8, cx + 7, cy - 5, c); ln(dc, cx + 7, cy - 5, cx + 7, cy + 1, c);
        ln(dc, cx + 7, cy + 1, cx, cy + 8, c); ln(dc, cx, cy + 8, cx - 7, cy + 1, c);
        ln(dc, cx - 7, cy + 1, cx - 7, cy - 5, c); ln(dc, cx - 7, cy - 5, cx, cy - 8, c);
        ln(dc, cx - 3, cy, cx - 1, cy + 3, c); ln(dc, cx - 1, cy + 3, cx + 4, cy - 3, c);
        break;
    case 4: // gear
        circ(dc, cx, cy, 3, BG, c);
        for (int i = 0; i < 8; ++i) {
            double a = i * 3.14159265 / 4;
            ln(dc, cx + (int)(5 * std::cos(a)), cy + (int)(5 * std::sin(a)),
               cx + (int)(8 * std::cos(a)), cy + (int)(8 * std::sin(a)), c);
        }
        break;
    default: // info
        circ(dc, cx, cy, 8, BG, c);
        circ(dc, cx, cy - 4, 1, c, c);
        ln(dc, cx, cy - 1, cx, cy + 5, c); break;
    }
}
void iconDev(HDC dc, int kind, int cx, int cy, COLORREF c) {
    switch (kind) {
    case 0: // motherboard chip
        rr(dc, {cx - 8, cy - 8, cx + 8, cy + 8}, 2, CARD, c);
        rr(dc, {cx - 4, cy - 4, cx + 4, cy + 4}, 1, CARD, c);
        for (int i = -1; i <= 1; ++i) {
            ln(dc, cx + i * 5, cy - 11, cx + i * 5, cy - 8, c);
            ln(dc, cx + i * 5, cy + 8, cx + i * 5, cy + 11, c);
            ln(dc, cx - 11, cy + i * 5, cx - 8, cy + i * 5, c);
            ln(dc, cx + 8, cy + i * 5, cx + 11, cy + i * 5, c);
        } break;
    case 1: // argb lines
        for (int i = -1; i <= 1; ++i) {
            ln(dc, cx - 9, cy + i * 6, cx + 9, cy + i * 6, c);
            circ(dc, cx - 9, cy + i * 6, 2, CARD, c);
        } break;
    case 2: // ram
        rr(dc, {cx - 10, cy - 6, cx + 10, cy + 5}, 1, CARD, c);
        for (int i = -1; i <= 1; ++i) {
            ln(dc, cx + i * 6, cy - 3, cx + i * 6, cy + 2, c);
            ln(dc, cx + i * 6, cy + 5, cx + i * 6, cy + 9, c);
        } break;
    default: // keyboard
        rr(dc, {cx - 10, cy - 6, cx + 10, cy + 6}, 2, CARD, c);
        for (int i = -2; i <= 2; ++i) circ(dc, cx + i * 4, cy - 2, 1, c, c);
        ln(dc, cx - 5, cy + 3, cx + 5, cy + 3, c); break;
    }
}
// Small purple line icons: 0 wand, 1 layers, 2 sun, 3 gauge,
// 4 pulse, 5 fan (Lighting Studio / Device Zones / strip label).
void iconSmall(HDC dc, int kind, int cx, int cy, COLORREF c) {
    switch (kind) {
    case 0:
        ln(dc, cx - 6, cy + 6, cx + 4, cy - 4, c);
        ln(dc, cx + 5, cy - 8, cx + 9, cy - 8, c);
        ln(dc, cx + 7, cy - 10, cx + 7, cy - 6, c);
        ln(dc, cx + 8, cy - 2, cx + 11, cy - 2, c);
        ln(dc, cx + 1, cy - 9, cx + 4, cy - 9, c); break;
    case 1:
        for (int dy : {-5, 0, 5}) {
            ln(dc, cx - 8, cy + dy, cx, cy + dy - 4, c);
            ln(dc, cx, cy + dy - 4, cx + 8, cy + dy, c);
            ln(dc, cx + 8, cy + dy, cx, cy + dy + 4, c);
            ln(dc, cx, cy + dy + 4, cx - 8, cy + dy, c);
        } break;
    case 2:
        ring(dc, cx, cy, 4, c);
        for (int i = 0; i < 8; ++i) {
            double a = i * 3.14159265 / 4;
            ln(dc, cx + (int)(6 * std::cos(a)), cy + (int)(6 * std::sin(a)),
               cx + (int)(9 * std::cos(a)), cy + (int)(9 * std::sin(a)), c);
        } break;
    case 3: {
        HPEN pen = CreatePen(PS_SOLID, 2, c);
        HGDIOBJ op = SelectObject(dc, pen);
        HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
        Arc(dc, cx - 8, cy - 8, cx + 8, cy + 8, cx + 8, cy, cx - 8, cy);
        SelectObject(dc, ob); SelectObject(dc, op); DeleteObject(pen);
        ln(dc, cx, cy, cx + 5, cy - 5, c);
        circ(dc, cx, cy, 2, c, c); break; }
    case 4:
        ln(dc, cx - 9, cy, cx - 4, cy, c);
        ln(dc, cx - 4, cy, cx - 1, cy - 6, c);
        ln(dc, cx - 1, cy - 6, cx + 3, cy + 6, c);
        ln(dc, cx + 3, cy + 6, cx + 6, cy, c);
        ln(dc, cx + 6, cy, cx + 9, cy, c); break;
    default:
        ring(dc, cx, cy, 2, c);
        for (int i = 0; i < 4; ++i) {
            double a = i * 3.14159265 / 2 + 0.5;
            ln(dc, cx + (int)(3 * std::cos(a)), cy + (int)(3 * std::sin(a)),
               cx + (int)(8 * std::cos(a + 0.7)),
               cy + (int)(8 * std::sin(a + 0.7)), c);
        } break;
    }
}
// ---- layout rects (design coordinates) ----
const int MX = 252, MW = 996;  // main x / width
RECT navRect(int i) { return {14, 96 + i * 48, 206, 96 + i * 48 + 44}; }
RECT masterRect() { return {MX + MW - 226, 24, MX + MW, 66}; }
RECT stripRect() { return {MX, 92, MX + MW, 190}; }
RECT cardRect(int i) {
    int w = (MW - 48) / 4;
    return {MX + i * (w + 16), 204, MX + i * (w + 16) + w, 204 + 128};
}
RECT cardToggleRect(int i) {
    RECT c = cardRect(i);
    return {c.right - 18 - 38, c.top + 18, c.right - 18, c.top + 40};
}
RECT panelRect() { return {MX, 104, MX + MW, 104 + 430}; }
RECT studioLeft() { return {MX, 234, MX + 543, 234 + 430}; }
RECT studioRight() { return {MX + 559, 234, MX + MW, 234 + 430}; }
RECT effectRect() { return {MX + 20, 234 + 78, MX + 523, 234 + 120}; }
RECT swatchRect(int i) {
    int x = MX + 20 + i * 38;
    return {x, 234 + 152, x + 28, 234 + 180};
}
RECT customRect() { return {MX + 523 - 118, 234 + 148, MX + 523, 234 + 184}; }
RECT brightRect() { return {MX + 20, 234 + 216, MX + 523, 234 + 238}; }
RECT speedRect() { return {MX + 20, 234 + 272, MX + 523, 234 + 294}; }
RECT applyRect() { return {MX + 20, 234 + 368, MX + 523, 234 + 410}; }
RECT zoneToggleRect(int i) {
    RECT p = studioRight();
    int y = p.top + 62 + i * 52;
    return {p.right - 20 - 38, y, p.right - 20, y + 22};
}
RECT checkRect() { return {MX + MW - 130, 428, MX + MW, 462}; }
RECT resetRect() { return {MX + MW - 270, 428, MX + MW - 142, 462}; }
// Dashboard lower panels (v0 design, same controls as Lighting Studio).
RECT dashLeft() { return {MX, 346, MX + 543, 346 + 314}; }
RECT dashRight() { return {MX + 559, 346, MX + MW, 346 + 314}; }
RECT dashEffectRect() { return {MX + 20, 346 + 72, MX + 523, 346 + 112}; }
RECT dashSwatchRect(int i) { int x = MX + 20 + i * 42; return {x, 346 + 142, x + 28, 346 + 170}; }
RECT dashBrightRect() { return {MX + 20, 346 + 196, MX + 523, 346 + 214}; }
RECT dashSpeedRect() { return {MX + 20, 346 + 240, MX + 523, 346 + 258}; }
RECT dashApplyRect() { return {MX + 20, 346 + 270, MX + 523, 346 + 302}; }
RECT dashZoneRect(int i) { RECT r = dashRight(); int y = r.top + 62 + i * 82; return {r.left + 16, y, r.right - 16, y + 72}; }

// ---- device cards derived from real detection rows ----
struct Card {
    std::string name, meta, status, detail;
    int icon = 0;
    bool on = false, enabled = false, grey = false;
    COLORREF dot = GREY, chip = PURPLE;
};
std::vector<Card> cards() {
    std::vector<Card> out(4);
    const Row* mobo = nullptr;
    std::vector<const Row*> headers, rams, pers;
    for (const auto& r : g_rows) {
        if (r.category == "motherboard") mobo = &r;
        else if (r.isHeader) headers.push_back(&r);
        else if (r.category == "ram") rams.push_back(&r);
        else pers.push_back(&r);
    }
    Card& m = out[0];
    m.name = "Motherboard"; m.icon = 0; m.chip = PURPLE;
    m.meta = g_controllerPresent ? "ASUS Aura controller"
                                 : "ASUS - not detected";
    m.on = g_selectedChannels.count("onboard") != 0;
    m.enabled = mobo && mobo->toggleEnabled;
    m.grey = !m.enabled;
    m.status = halted() || safeMode() ? "Control stopped"
               : m.on && g_controlActive ? "Synced"
               : g_probeOk ? "Supported"
                           : "Not verified";
    m.detail = g_probeOk
        ? std::to_string(std::max(0, g_probe.mainboardLeds)) + " onboard LEDs"
        : "ASUS only";
    m.dot = m.grey ? GREY : (m.on && g_controlActive ? GREEN : AMBER);

    Card& a = out[1];
    a.name = "ARGB Headers"; a.icon = 1; a.chip = RGB(34, 211, 238);
    a.meta = headers.empty()
        ? "No headers detected"
        : std::to_string(headers.size()) + " headers - 5V 3-pin";
    a.enabled = !headers.empty() && headers[0]->toggleEnabled;
    a.grey = !a.enabled;
    int sel = 0, leds = 0;
    for (auto* h : headers) {
        if (g_selectedChannels.count(h->key)) sel++;
        leds += ledCountFor(h->key);
    }
    a.on = sel > 0;
    a.status = halted() || safeMode() ? "Control stopped"
               : a.on && g_controlActive ? "Synced"
               : headers.empty() ? "Not detected" : "Supported";
    a.detail = headers.empty() ? "-" : std::to_string(leds) + " LEDs set";
    a.dot = a.grey ? GREY : (a.on && g_controlActive ? GREEN : AMBER);

    Card& r = out[2];
    r.name = "RAM"; r.icon = 2; r.chip = GREY;
    r.grey = true; r.enabled = false; r.on = false;
    if (rams.empty()) {
        r.meta = "No RGB RAM identified";
        r.status = "Not detected"; r.detail = "-";
    } else {
        r.meta = rams[0]->subtitle;
        r.status = "Detected only";
        r.detail = std::to_string(rams.size()) +
                   (rams.size() == 1 ? " DIMM" : " DIMMs");
    }
    r.dot = GREY;

    Card& p = out[3];
    p.name = "Peripherals"; p.icon = 3; p.chip = GREY;
    p.grey = true; p.enabled = false; p.on = false;
    if (pers.empty()) {
        p.meta = "Keyboard / Mouse";
        p.status = "Not detected"; p.detail = "-";
    } else {
        std::string names;
        for (auto* x : pers) { if (!names.empty()) names += " - "; names += x->name; }
        p.meta = names;
        p.status = "Not supported";
        p.detail = std::to_string(pers.size()) +
                   (pers.size() == 1 ? " device" : " devices");
    }
    p.dot = GREY;
    return out;
}
std::string effectDisplay() {
    if (g_effect == "rainbow") return "Rainbow Wave";
    if (g_effect == "spectrum-cycle") return "Color Cycle";
    if (g_effect == "chase") return "Comet";
    if (g_effect == "flashing") return "Strobe";
    return effectLabel(g_effect);
}
struct Eff { const char* label; const char* name; };
const Eff kEffects[] = {{"Rainbow Wave", "rainbow"}, {"Static", "static"},
                        {"Breathing", "breathing"},
                        {"Color Cycle", "spectrum-cycle"},
                        {"Comet", "chase"}, {"Strobe", "flashing"}};
const COLORREF kPresets[] = {RGB(239,68,68), RGB(249,115,22),
                             RGB(250,204,21), RGB(34,197,94),
                             RGB(34,211,238), RGB(59,130,246),
                             RGB(139,92,246)};

// LED strip: 36 small rounded squares with glow + reflection below,
// same effect engine as before. Preview only, nothing is sent.
void drawStrip(HDC dc, RECT card) {
    rr(dc, card, 14, CARD, BORDER);
    iconSmall(dc, 4, card.left + 30, card.top + 26, PURPLE);
    txt(dc, "L I V E   L I G H T I N G   P R E V I E W",
        card.left + 44, card.top + 19, 11, FW_SEMIBOLD, MUTED);
    txtR(dc, effectDisplay(),
         {card.left, card.top + 14, card.right - 24, card.top + 38},
         12, FW_NORMAL, MUTED, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    int x0 = card.left + 24, y0 = card.top + 52;
    int w = (card.right - card.left) - 48, n = 36;
    int led = 18;
    double step = (double)(w - led) / (n - 1);
    double b = g_effectsEnabled ? g_brightness / 100.0 : 0.0;
    double t = g_animT;
    for (int i = 0; i < n; ++i) {
        double r = g_color.r, g = g_color.g, bl = g_color.b, k = 1;
        auto hsl = [&](double h) {
            h = std::fmod(h, 360.0); if (h < 0) h += 360;
            double sat = 0.85, li = 0.58;
            double c = (1 - std::fabs(2 * li - 1)) * sat;
            double x = c * (1 - std::fabs(std::fmod(h / 60, 2) - 1));
            double m = li - c / 2, rr2 = 0, gg = 0, bb = 0;
            if (h < 60) { rr2 = c; gg = x; } else if (h < 120) { rr2 = x; gg = c; }
            else if (h < 180) { gg = c; bb = x; } else if (h < 240) { gg = x; bb = c; }
            else if (h < 300) { rr2 = x; bb = c; } else { rr2 = c; bb = x; }
            r = (rr2 + m) * 255; g = (gg + m) * 255; bl = (bb + m) * 255;
        };
        if (g_effect == "rainbow" || g_effect == "wave" ||
            g_effect == "chase-rainbow" || g_effect == "spectrum-chase")
            hsl(i * 10 + 110 + t * 60);
        else if (g_effect == "spectrum-cycle") hsl(t * 40);
        else if (g_effect == "breathing" || g_effect == "spectrum-breathing")
            k = 0.15 + 0.85 * (0.5 + 0.5 * std::sin(t * 2));
        else if (g_effect == "chase" || g_effect == "chase-fade") {
            double head = std::fmod(t * 12, (double)n);
            double d = std::fmod(head - i + n, (double)n);
            k = d < 8 ? std::pow(1 - d / 8, 2) : 0.04;
        } else if (g_effect == "flashing" || g_effect == "random-flicker")
            k = std::sin(t * 10) > 0.6 ? 1 : 0.03;
        else if (g_effect == "off") k = 0;
        double mlt = b * k;
        COLORREF col = RGB((int)(r * mlt), (int)(g * mlt), (int)(bl * mlt));
        int x = x0 + (int)std::lround(i * step);
        if (mlt > 0.05) {  // glow + soft reflection under the LED
            COLORREF glow = blendC(CARD, col, 0.45);
            rr(dc, {x - 3, y0 - 3, x + led + 3, y0 + led + 3}, 6, glow, glow);
            COLORREF refl = blendC(CARD, col, 0.25);
            rr(dc, {x, y0 + led + 5, x + led, y0 + led + 12}, 4, refl, refl);
        }
        rr(dc, {x, y0, x + led, y0 + led}, 5, col, col);
    }
}
void header(HDC dc, const char* title, const char* sub, int dy) {
    txt(dc, title, MX, 26 + dy, 22, FW_SEMIBOLD, TEXT);
    txt(dc, sub, MX, 56 + dy, 14, FW_NORMAL, MUTED);
}
void drawSidebar(HDC dc) {
    fillR(dc, {0, 0, 220, DH}, BG);
    ln(dc, 220, 0, 220, DH, BORDER, 1);
    // Big italic logo: N purple, / muted, RGB white. No purple box.
    SelectObject(dc, fontFor(30, FW_BOLD, true));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(192, 132, 252));
    TextOutA(dc, 24, 16, "N", 1);
    int x = 24 + txtW(dc, "N", 30, FW_BOLD);
    // txtW uses the upright font; italic N is a touch wider.
    SelectObject(dc, fontFor(30, FW_BOLD, true));
    SIZE sz{}; GetTextExtentPoint32A(dc, "N", 1, &sz);
    x = 24 + sz.cx;
    SetTextColor(dc, MUTED);
    TextOutA(dc, x, 16, "/", 1);
    GetTextExtentPoint32A(dc, "/", 1, &sz);
    x += sz.cx;
    SetTextColor(dc, TEXT);
    TextOutA(dc, x, 16, "RGB", 3);
    txt(dc, "Unified lighting control", 25, 56, 11, FW_NORMAL, MUTED);
    static const char* names[] = {"Home", "Sync Center", "Lighting Studio",
                                  "Compatibility", "Settings", "About"};
    for (int i = 0; i < 6; ++i) {
        RECT r = navRect(i);
        bool active = g_page == i;
        double hov = hoverAmt("nav" + std::to_string(i),
                              inR(g_hover, r) && !active);
        if (active)
            gradR(dc, r, 10, RGB(124, 58, 237), RGB(168, 85, 247));
        else if (hov > 0.02) {
            COLORREF bg = blendC(BG, TEXT, 0.04 * hov);
            rr(dc, r, 10, bg, bg);
        }
        iconNav(dc, i, 35, r.top + 22, active ? TEXT : MUTED);
        txt(dc, names[i], 56, r.top + 14, 14,
            active ? FW_SEMIBOLD : FW_NORMAL, active ? TEXT : MUTED);
    }
    // Bottom layer: purple wave graphic + honest sync status box.
    waveLayer(dc, {14, DH - 248, 206, DH - 152});
    RECT foot{14, DH - 140, 206, DH - 24};
    rr(dc, foot, 12, BG, BORDER);
    auto cs = cards();
    int supported = 0, selected = 0;
    for (const auto& c : cs)
        if (c.enabled) { supported++; if (c.on) selected++; }
    txt(dc, "Sync status", 26, foot.top + 14, 11, FW_NORMAL, MUTED);
    std::string line = halted() || safeMode()
        ? "Control stopped"
        : std::to_string(selected) + " of " + std::to_string(supported) +
              " supported selected";
    txt(dc, line, 26, foot.top + 36, 13, FW_SEMIBOLD,
        halted() || safeMode() ? REDC : TEXT);
    txt(dc, "RAM + peripherals: detected only", 26, foot.top + 60, 10,
        FW_NORMAL, MUTED);
    txt(dc, "v1.0.0", 26, foot.top + 82, 11, FW_NORMAL,
        MUTED);
}
void drawCard(HDC dc, int i, const Card& c, int dy) {
    RECT r = cardRect(i); r.top += dy; r.bottom += dy;
    double hov = hoverAmt("card" + std::to_string(i),
                          inR(g_hover, cardRect(i)) && !c.grey);
    int lift = (int)std::lround(hov * 2);  // gentle hover lift
    r.top -= lift; r.bottom -= lift;
    COLORREF fill = c.grey ? blendC(CARD, BG, 0.45) : CARD;
    COLORREF lineC = blendC(BORDER, PURPLE, 0.55 * hov);
    if (c.grey) lineC = blendC(BORDER, BG, 0.4);
    rr(dc, r, 14, fill, lineC);
    if (!c.grey)  // purple accent bar on the left edge
        gradR(dc, {r.left, r.top + 14, r.left + 4, r.bottom - 14}, 2,
              PURPLE, RGB(192, 132, 252));
    COLORREF main = c.grey ? MUTED : TEXT;
    COLORREF sub = c.grey ? blendC(MUTED, BG, 0.35) : MUTED;
    // Plain purple line icon top-left (no box), toggle top-right.
    iconDev(dc, c.icon, r.left + 32, r.top + 32, c.grey ? GREY : PURPLE);
    RECT tg = cardToggleRect(i); tg.top += dy - lift; tg.bottom += dy - lift;
    toggle(dc, tg.left, tg.top, c.on && g_effectsEnabled, c.enabled,
           "card" + std::to_string(i));
    txtR(dc, c.name, {r.left + 18, r.top + 56, r.right - 18, r.top + 80},
         15, FW_SEMIBOLD, main);
    txtR(dc, c.meta, {r.left + 18, r.top + 80, r.right - 18, r.top + 102},
         12, FW_NORMAL, sub);
    pulseDot(dc, r.left + 22, r.bottom - 24, c.dot,
             c.dot == GREEN && g_controlActive);
    txtR(dc, c.status, {r.left + 34, r.bottom - 38, r.right - 36,
                        r.bottom - 10}, 12, FW_NORMAL, sub);
    ln(dc, r.right - 24, r.bottom - 29, r.right - 18, r.bottom - 24,
       sub, 2);
    ln(dc, r.right - 18, r.bottom - 24, r.right - 24, r.bottom - 19,
       sub, 2);
}
void statusRow(HDC dc, int y) {
    txtR(dc, g_status, {MX, y, MX + MW - 290, y + 36}, 12, FW_NORMAL, MUTED,
         DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    RECT cr = checkRect(); cr.top = y; cr.bottom = y + 34;
    double hov = hoverAmt("check", inR(g_hover, cr));
    rr(dc, cr, 10, blendC(CARD, PURPLE, 0.18 * hov), BORDER);
    txtR(dc, g_checking ? "Checking..." : "Check again", cr, 13,
         FW_MEDIUM, TEXT, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    if (halted() || safeMode()) {
        RECT rp = resetRect(); rp.top = y; rp.bottom = y + 34;
        double h2 = hoverAmt("reset", inR(g_hover, rp));
        rr(dc, rp, 10, blendC(CARD, REDC, 0.15 + 0.15 * h2), BORDER);
        txtR(dc, "Reset control", rp, 13, FW_MEDIUM, TEXT,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}
void sliderDraw(HDC dc, RECT r, int pct, const char* key);

void paintHome(HDC dc, int dy) {
    // Purple title bar + v0 subtitle; honest ASUS line stays small.
    rr(dc, {MX, 24 + dy, MX + 5, 76 + dy}, 2, PURPLE, PURPLE);
    txt(dc, "Dashboard", MX + 18, 22 + dy, 30, FW_BOLD, TEXT);
    txt(dc, "Overview of every connected lighting device.", MX + 18,
        54 + dy, 14, FW_NORMAL, MUTED);
    txt(dc, "ASUS motherboards only for now - other motherboards coming soon",
        MX + 470, 58 + dy, 11, FW_NORMAL, blendC(MUTED, BG, 0.25));
    RECT mp = masterRect(); mp.top += dy; mp.bottom += dy;
    rr(dc, mp, 21, CARD, BORDER);
    pulseDot(dc, mp.left + 20, mp.top + 21,
             g_effectsEnabled ? GREEN : GREY, g_effectsEnabled);
    txt(dc, g_effectsEnabled ? "Lighting enabled" : "Lighting paused",
        mp.left + 36, mp.top + 12, 14, FW_NORMAL, TEXT);
    toggle(dc, mp.right - 52, mp.top + 10, g_effectsEnabled, true, "master");
    RECT sr = stripRect(); sr.top += dy; sr.bottom += dy;
    drawStrip(dc, sr);
    auto cs = cards();
    for (int i = 0; i < 4; ++i) drawCard(dc, i, cs[i], dy);
    // Lighting Studio panel (left) - same live controls, no mock state.
    RECT L = dashLeft(); L.top += dy; L.bottom += dy;
    RECT R = dashRight(); R.top += dy; R.bottom += dy;
    rr(dc, L, 14, CARD, BORDER);
    rr(dc, R, 14, CARD, BORDER);
    iconSmall(dc, 0, L.left + 30, L.top + 28, PURPLE);
    txt(dc, "Lighting Studio", L.left + 46, L.top + 17, 17, FW_SEMIBOLD,
        TEXT);
    txt(dc, "Effect", L.left + 20, L.top + 50, 13, FW_MEDIUM, TEXT);
    RECT er = dashEffectRect(); er.top += dy; er.bottom += dy;
    double eh = hoverAmt("dashEffect", inR(g_hover, er));
    rr(dc, er, 10, BG, blendC(BORDER, PURPLE, 0.6 * eh));
    for (int i = 0; i < 6; ++i) {  // rainbow dot
        double a = i * 3.14159265 / 3;
        static const COLORREF dots[] = {RGB(239,68,68), RGB(250,204,21),
            RGB(34,197,94), RGB(34,211,238), RGB(59,130,246),
            RGB(139,92,246)};
        int dx = er.left + 22 + (int)std::lround(6 * std::cos(a));
        int dyy = er.top + 20 + (int)std::lround(6 * std::sin(a));
        circ(dc, dx, dyy, 5, dots[i], dots[i]);
    }
    txtR(dc, effectDisplay(), {er.left + 44, er.top, er.right - 34,
                               er.bottom}, 14, FW_NORMAL, TEXT);
    ln(dc, er.right - 24, er.top + 16, er.right - 18, er.top + 22, MUTED);
    ln(dc, er.right - 18, er.top + 22, er.right - 12, er.top + 16, MUTED);
    txt(dc, "Colour", L.left + 20, L.top + 122, 13, FW_MEDIUM, TEXT);
    txtR(dc, "Used by Static and Breathing",
         {L.left, L.top + 118, L.right - 20, L.top + 140}, 11, FW_NORMAL,
         MUTED, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    for (int i = 0; i < 7; ++i) {
        RECT sw = dashSwatchRect(i); sw.top += dy; sw.bottom += dy;
        bool sel = RGB(g_color.r, g_color.g, g_color.b) == kPresets[i];
        double hov = hoverAmt("dashSw" + std::to_string(i), inR(g_hover, sw));
        int cx = (sw.left + sw.right) / 2, cy = (sw.top + sw.bottom) / 2;
        int rad = 14 + (int)std::lround(hov * 2);
        circ(dc, cx, cy, rad, kPresets[i], kPresets[i]);
        if (sel) ring(dc, cx, cy, rad + 3, TEXT, 2);
    }
    iconSmall(dc, 2, L.left + 28, L.top + 186, PURPLE);
    txt(dc, "Brightness", L.left + 42, L.top + 178, 13, FW_NORMAL, TEXT);
    txtR(dc, std::to_string(g_brightness) + "%",
         {L.right - 70, L.top + 174, L.right - 20, L.top + 198}, 12,
         FW_NORMAL, MUTED, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    RECT br = dashBrightRect(); br.top += dy; br.bottom += dy;
    sliderDraw(dc, br, g_brightness, "bright");
    iconSmall(dc, 3, L.left + 28, L.top + 230, PURPLE);
    txt(dc, "Speed", L.left + 42, L.top + 222, 13, FW_NORMAL, TEXT);
    txtR(dc, std::to_string(g_speed) + "%",
         {L.right - 70, L.top + 218, L.right - 20, L.top + 242}, 12,
         FW_NORMAL, MUTED, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    RECT spr = dashSpeedRect(); spr.top += dy; spr.bottom += dy;
    sliderDraw(dc, spr, g_speed, "speed");
    RECT ap = dashApplyRect(); ap.top += dy; ap.bottom += dy;
    double ah = hoverAmt("dashApply", inR(g_hover, ap));
    gradR(dc, ap, 10, blendC(RGB(124, 58, 237), TEXT, 0.10 * ah),
          blendC(RGB(168, 85, 247), TEXT, 0.10 * ah));
    txtR(dc, "Apply changes", ap, 15, FW_SEMIBOLD, TEXT,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    // Device Zones (right): honest rows; RAM grey, no commands.
    iconSmall(dc, 1, R.left + 30, R.top + 28, PURPLE);
    txt(dc, "Device Zones", R.left + 46, R.top + 17, 17, FW_SEMIBOLD,
        TEXT);
    struct Zone { const char* name; const char* sub; int card; int icon; };
    const Zone zones[] = {{"Motherboard", "Zone 1 - onboard RGB", 0, 5},
                          {"ARGB Headers", "Zone 2 - headers", 1, 1},
                          {"RAM", "Zone 3 - detected only", 2, 2}};
    for (int i = 0; i < 3; ++i) {
        RECT z = dashZoneRect(i); z.top += dy; z.bottom += dy;
        const Card& c = cs[zones[i].card];
        double hov = hoverAmt("dashZone" + std::to_string(i),
                              inR(g_hover, z) && !c.grey);
        if (i) ln(dc, z.left + 4, z.top - 6, z.right - 4, z.top - 6,
                  blendC(BORDER, BG, 0.4), 1);
        if (hov > 0.02) {
            COLORREF bg = blendC(CARD, PURPLE, 0.08 * hov);
            rr(dc, z, 12, bg, bg);
        }
        COLORREF tile = c.grey ? blendC(CARD, BG, 0.45)
                               : blendC(CARD, PURPLE, 0.22);
        rr(dc, {z.left + 4, z.top + 14, z.left + 44, z.top + 54}, 10,
           tile, tile);
        if (zones[i].icon == 5)
            iconSmall(dc, 5, z.left + 24, z.top + 34,
                      c.grey ? GREY : PURPLE);
        else
            iconDev(dc, zones[i].icon, z.left + 24, z.top + 34,
                    c.grey ? GREY : PURPLE);
        txt(dc, zones[i].name, z.left + 56, z.top + 14, 14, FW_SEMIBOLD,
            c.grey ? MUTED : TEXT);
        txt(dc, zones[i].sub, z.left + 56, z.top + 38, 11, FW_NORMAL,
            c.grey ? blendC(MUTED, BG, 0.35) : MUTED);
        std::string st = c.grey ? "Detected only" : c.status;
        pulseDot(dc, z.right - 152, z.top + 36, c.dot,
                 c.dot == GREEN && g_controlActive);
        txtR(dc, st, {z.right - 142, z.top + 22, z.right - 34,
                      z.top + 50}, 12, FW_NORMAL,
             c.grey ? MUTED : GREEN);
        ln(dc, z.right - 24, z.top + 31, z.right - 18, z.top + 36,
           MUTED, 2);
        ln(dc, z.right - 18, z.top + 36, z.right - 24, z.top + 41,
           MUTED, 2);
    }
    statusRow(dc, 672 + dy);
    // Animated effect dropdown over the dashboard panel (fade + slide).
    g_dropAnim += ((g_effectOpen ? 1.0 : 0.0) - g_dropAnim) * 0.35;
    if (std::fabs(g_dropAnim - (g_effectOpen ? 1 : 0)) > 0.01)
        g_animDirty = true;
    if (g_dropAnim > 0.02) {
        int h = (int)std::lround((6 * 40 + 8) * g_dropAnim);
        RECT dp{er.left, er.bottom + 6, er.right, er.bottom + 6 + h};
        rr(dc, dp, 10, blendC(BG, CARD, g_dropAnim),
           blendC(BG, BORDER, g_dropAnim));
        for (int i = 0; i < 6; ++i) {
            RECT it{dp.left + 4, dp.top + 4 + i * 40, dp.right - 4,
                    dp.top + 44 + i * 40};
            if (it.bottom > dp.bottom) break;
            bool sel = g_effect == kEffects[i].name;
            double hov = hoverAmt("eff" + std::to_string(i), inR(g_hover, it));
            if (sel || hov > 0.02)
                rr(dc, it, 8, blendC(CARD, PURPLE, sel ? 0.18 : 0.10 * hov),
                   blendC(CARD, PURPLE, sel ? 0.18 : 0.10 * hov));
            txtR(dc, kEffects[i].label,
                 {it.left + 10, it.top, it.right - 10, it.bottom}, 14,
                 sel ? FW_SEMIBOLD : FW_NORMAL, TEXT);
        }
    }
}
void sliderDraw(HDC dc, RECT r, int pct, const char* key) {
    int cy = (r.top + r.bottom) / 2;
    // Knob eases toward the value (smooth, no jump); while dragging
    // it tracks the pointer closely so control never feels laggy.
    double& shown = g_sliderShown[key];
    if (g_sliderShown.find(key) == g_sliderShown.end()) shown = pct;
    double rate = g_drag ? 0.55 : 0.30;
    shown += (pct - shown) * rate;
    if (std::fabs(shown - pct) < 0.2) shown = pct;
    else g_animDirty = true;
    rr(dc, {r.left, cy - 3, r.right, cy + 3}, 3, BORDER, BORDER);
    int fx = r.left + (int)std::lround((r.right - r.left) * shown / 100);
    if (fx > r.left)
        gradR(dc, {r.left, cy - 3, fx, cy + 3}, 3, RGB(124, 58, 237),
              RGB(168, 85, 247));
    double hov = hoverAmt(key, inR(g_hover, r) || g_drag != 0);
    int rad = 8 + (int)std::lround(hov * 2);
    circ(dc, fx, cy, rad, TEXT, PURPLE);
    circ(dc, fx, cy, rad - 3, TEXT, TEXT);
}
void paintStudio(HDC dc, int dy) {
    header(dc, "Lighting Studio", "Shape effects across every zone", dy);
    RECT sr = stripRect(); sr.top += dy; sr.bottom += dy;
    drawStrip(dc, sr);
    RECT L = studioLeft(); L.top += dy; L.bottom += dy;
    RECT R = studioRight(); R.top += dy; R.bottom += dy;
    rr(dc, L, 14, CARD, BORDER);
    rr(dc, R, 14, CARD, BORDER);
    txt(dc, "Effect", L.left + 20, L.top + 18, 15, FW_MEDIUM, TEXT);
    txt(dc, "Mode", L.left + 20, L.top + 52, 12, FW_NORMAL, MUTED);
    RECT er = effectRect(); er.top += dy; er.bottom += dy;
    double eh = hoverAmt("effect", inR(g_hover, er));
    rr(dc, er, 10, BG, blendC(BORDER, PURPLE, 0.6 * eh));
    txtR(dc, effectDisplay(), {er.left + 12, er.top, er.right - 34, er.bottom},
         14, FW_NORMAL, TEXT);
    ln(dc, er.right - 22, er.top + 17, er.right - 16, er.top + 24, MUTED);
    ln(dc, er.right - 16, er.top + 24, er.right - 10, er.top + 17, MUTED);
    txt(dc, "Colour", L.left + 20, L.top + 128, 12, FW_NORMAL, MUTED);
    for (int i = 0; i < 7; ++i) {
        RECT s = swatchRect(i); s.top += dy; s.bottom += dy;
        bool sel = RGB(g_color.r, g_color.g, g_color.b) == kPresets[i];
        double hov = hoverAmt("sw" + std::to_string(i), inR(g_hover, s));
        int grow = (int)std::lround(hov * 2);
        int cx = (s.left + s.right) / 2, cy2 = (s.top + s.bottom) / 2;
        circ(dc, cx, cy2, 14 + grow, kPresets[i], kPresets[i]);
        if (sel) ring(dc, cx, cy2, 17 + grow, TEXT, 2);
    }
    RECT cu = customRect(); cu.top += dy; cu.bottom += dy;
    rr(dc, cu, 10, BG, BORDER);
    rr(dc, {cu.left + 5, cu.top + 5, cu.left + 31, cu.bottom - 5}, 6,
       RGB(g_color.r, g_color.g, g_color.b),
       RGB(g_color.r, g_color.g, g_color.b));
    char hex[16];
    std::snprintf(hex, sizeof(hex), "#%02X%02X%02X", g_color.r, g_color.g,
                  g_color.b);
    txt(dc, hex, cu.left + 38, cu.top + 9, 12, FW_NORMAL, TEXT);
    txt(dc, "Brightness", L.left + 20, L.top + 196, 12, FW_NORMAL, MUTED);
    txtR(dc, std::to_string(g_brightness) + "%",
         {L.left, L.top + 194, L.right - 20, L.top + 216}, 12, FW_NORMAL,
         MUTED, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    RECT br = brightRect(); br.top += dy; br.bottom += dy;
    sliderDraw(dc, br, g_brightness, "bright");
    txt(dc, "Speed", L.left + 20, L.top + 252, 12, FW_NORMAL, MUTED);
    txtR(dc, std::to_string(g_speed) + "%",
         {L.left, L.top + 250, L.right - 20, L.top + 272}, 12, FW_NORMAL,
         MUTED, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    RECT spr = speedRect(); spr.top += dy; spr.bottom += dy;
    sliderDraw(dc, spr, g_speed, "speed");
    txtR(dc, "Speed sets the preview; firmware effects use the "
             "controller's own speed.",
         {L.left + 20, L.top + 304, L.right - 20, L.top + 348}, 12,
         FW_NORMAL, MUTED, DT_LEFT | DT_TOP | DT_WORDBREAK);
    RECT ap = applyRect(); ap.top += dy; ap.bottom += dy;
    double ah = hoverAmt("apply", inR(g_hover, ap));
    gradR(dc, ap, 10, blendC(RGB(124, 58, 237), TEXT, 0.12 * ah),
          blendC(RGB(168, 85, 247), TEXT, 0.12 * ah));
    txtR(dc, "Apply changes", ap, 14, FW_SEMIBOLD, TEXT,
         DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    txt(dc, "Device Zones", R.left + 20, R.top + 18, 15, FW_MEDIUM, TEXT);
    auto cs = cards();
    for (int i = 0; i < 4; ++i) {
        int y = R.top + 62 + i * 52;
        if (i) ln(dc, R.left + 20, y - 14, R.right - 20, y - 14, BORDER, 1);
        rr(dc, {R.left + 20, y + 6, R.left + 30, y + 16}, 3,
           cs[i].chip, cs[i].chip);
        txt(dc, cs[i].name, R.left + 42, y + 2, 14, FW_NORMAL,
            cs[i].grey ? MUTED : TEXT);
        txt(dc, cs[i].status, R.left + 42, y + 22, 12, FW_NORMAL,
            cs[i].grey ? blendC(MUTED, BG, 0.35) : MUTED);
        toggle(dc, R.right - 58, y, cs[i].on && g_effectsEnabled,
               cs[i].enabled, "zone" + std::to_string(i));
    }
    statusRow(dc, 428 + dy + 252);
    // effect dropdown (animated open)
    g_dropAnim += ((g_effectOpen ? 1.0 : 0.0) - g_dropAnim) * 0.35;
    if (g_dropAnim > 0.02) {
        int full = 6 * 40 + 8;
        int h = (int)std::lround(full * g_dropAnim);
        RECT dp{er.left, er.bottom + 6, er.right, er.bottom + 6 + h};
        rr(dc, dp, 10, blendC(BG, CARD, g_dropAnim),
           blendC(BG, BORDER, g_dropAnim));
        for (int i = 0; i < 6; ++i) {
            RECT it{dp.left + 4, dp.top + 4 + i * 40, dp.right - 4,
                    dp.top + 44 + i * 40};
            if (it.bottom > dp.bottom) break;
            bool sel = g_effect == kEffects[i].name;
            double hov = hoverAmt("eff" + std::to_string(i),
                                  inR(g_hover, it));
            if (sel || hov > 0.02)
                rr(dc, it, 8, blendC(CARD, PURPLE, sel ? 0.18 : 0.10 * hov),
                   blendC(CARD, PURPLE, sel ? 0.18 : 0.10 * hov));
            txtR(dc, kEffects[i].label,
                 {it.left + 10, it.top, it.right - 10, it.bottom}, 14,
                 sel ? FW_SEMIBOLD : FW_NORMAL, TEXT);
        }
    }
}
void listPanel(HDC dc, int dy) {
    RECT p = panelRect(); p.top += dy; p.bottom += dy;
    rr(dc, p, 14, CARD, BORDER);
}
void listRow(HDC dc, int i, int rowH, const std::string& left,
             const std::string& tag, bool ok, bool grey, int dy,
             bool dotOn = false, bool showDot = false) {
    RECT p = panelRect();
    int y = p.top + 28 + i * rowH + dy;
    if (i) ln(dc, p.left + 28, y - 6, p.right - 28, y - 6, BORDER, 1);
    int x = p.left + 28;
    if (showDot) {
        circ(dc, x + 4, y + rowH / 2 - 6, 4, dotOn ? GREEN : GREY,
             dotOn ? GREEN : GREY);
        x += 20;
    }
    txtR(dc, left, {x, y, p.right - 260, y + rowH - 12}, 14, FW_NORMAL,
         grey ? MUTED : TEXT);
    if (!tag.empty()) {
        int tw = txtW(dc, tag, 11, FW_NORMAL) + 18;
        RECT tr{p.right - 28 - tw, y + rowH / 2 - 17, p.right - 28,
                y + rowH / 2 + 5};
        rr(dc, tr, 11, CARD, ok ? blendC(BORDER, GREEN, 0.5) : BORDER);
        txtR(dc, tag, tr, 11, FW_NORMAL, ok ? GREEN : MUTED,
             DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}
void paintSync(HDC dc, int dy) {
    header(dc, "Sync Center", "Keep every device on one effect", dy);
    listPanel(dc, dy);
    auto cs = cards();
    for (int i = 0; i < 4; ++i) {
        bool inSync = cs[i].on && g_effectsEnabled && g_controlActive;
        std::string tag = cs[i].grey ? "Unsupported"
                          : inSync ? "In sync"
                          : cs[i].on ? "Selected" : "Excluded";
        listRow(dc, i, 56, cs[i].name + "  -  " + cs[i].status, tag,
                inSync, cs[i].grey, dy, inSync, true);
    }
    txtR(dc, "Only selected, supported devices sync. Unsupported "
             "devices stay grey and are never sent commands.",
         {MX + 28, 104 + 28 + 4 * 56 + 16 + dy, MX + MW - 28,
          104 + 28 + 4 * 56 + 70 + dy},
         12, FW_NORMAL, MUTED, DT_LEFT | DT_TOP | DT_WORDBREAK);
    statusRow(dc, 560 + dy);
}
void paintCompat(HDC dc, int dy) {
    header(dc, "Compatibility", "Detected controllers and protocols", dy);
    listPanel(dc, dy);
    struct R { const char* n; const char* t; bool ok; bool grey; };
    static const R rows[] = {
        {"ASUS Aura Sync (motherboard)", "Partially supported", true, false},
        {"MSI Mystic Light", "Detected only", false, true},
        {"Gigabyte RGB Fusion", "Detected only", false, true},
        {"ASRock Polychrome", "Detected only", false, true},
        {"Colorful / Biostar", "Unsupported", false, true},
        {"CORSAIR iCUE RAM (iCUE must run)", "Compatible", true, false},
        {"G.SKILL / Kingston / ADATA RAM", "Detected only", false, true},
        {"TEAMGROUP / GeIL / Patriot RAM", "Detected only", false, true},
        {"Crucial / KLEVV RAM", "Unsupported", false, true},
        {"Keyboard / Mouse lighting", "Detected only", false, true},
    };
    for (int i = 0; i < 10; ++i)
        listRow(dc, i, 40, rows[i].n, rows[i].t, rows[i].ok, rows[i].grey, dy);
    statusRow(dc, 560 + dy);
}
const char* kSettingLabels[] = {
    "Launch on system startup", "Start minimized", "Minimise to tray",
    "Background mode (close to tray)", "Automatic detection",
    "Automatic profile loading", "Event-driven detection"};
bool settingValue(int i) {
    switch (i) {
    case 0: return g_settings.startWithWindows;
    case 1: return g_settings.startMinimized;
    case 2: return g_settings.minimizeToTray;
    case 3: return g_settings.backgroundMode;
    case 4: return g_settings.automaticDetection;
    case 5: return g_settings.automaticProfileLoading;
    default: return g_settings.eventDriven;
    }
}
RECT settingToggleRect(int i) {
    RECT p = panelRect();
    int y = p.top + 28 + i * 52;
    return {p.right - 28 - 38, y + 8, p.right - 28, y + 30};
}
void paintSettings(HDC dc, int dy) {
    header(dc, "Settings", "App behaviour and startup", dy);
    listPanel(dc, dy);
    for (int i = 0; i < 7; ++i) {
        listRow(dc, i, 52, kSettingLabels[i], "", false, false, dy);
        RECT t = settingToggleRect(i); t.top += dy; t.bottom += dy;
        toggle(dc, t.left, t.top, settingValue(i), true,
               "set" + std::to_string(i));
    }
    txtR(dc, g_settingsStatus,
         {MX + 28, 104 + 28 + 7 * 52 + 14 + dy, MX + MW - 28,
          104 + 28 + 7 * 52 + 66 + dy},
         12, FW_NORMAL, MUTED, DT_LEFT | DT_TOP | DT_WORDBREAK);
}
void paintAbout(HDC dc, int dy) {
    header(dc, "About", "N/RGB lighting control", dy);
    listPanel(dc, dy);
    listRow(dc, 0, 52, "Version", "1.0.0", false, false, dy);
    listRow(dc, 1, 52, "Owner", "Dawood Musa", false, false, dy);
    listRow(dc, 2, 52, "Licence", "GPL-3.0", false, false, dy);
    listRow(dc, 3, 52, "Motherboards",
            "ASUS only - others coming soon", false, false, dy);
    listRow(dc, 4, 52, "GitHub", "github.com/dawoodmusa01/NRGB",
            false, false, dy);
    txtR(dc, std::string(kVersion) +
                 " - Copyright Dawood Musa. Currently works with ASUS "
                 "motherboards only. Support for other motherboards "
                 "is coming soon.",
         {MX + 28, 104 + 28 + 5 * 52 + 16 + dy, MX + MW - 28,
          104 + 28 + 5 * 52 + 80 + dy},
         12, FW_NORMAL, MUTED, DT_LEFT | DT_TOP | DT_WORDBREAK);
}
void paintToast(HDC dc) {
    if (!g_toastOn || g_toast.empty()) return;
    DWORD now = GetTickCount();
    double age = (now - g_toastStart) / 1000.0;
    double p = age < 0.25 ? age / 0.25 : age > 3.4 ? std::max(0.0, (3.8 - age) / 0.4) : 1.0;
    if (age > 3.8) { g_toastOn = false; return; }
    int tw = std::min(760, txtW(dc, g_toast, 13, FW_NORMAL) + 36);
    int x = (DW - tw) / 2;
    int y = DH - 64 + (int)std::lround((1 - p) * 20);
    COLORREF fill = blendC(BG, CARD, p);
    COLORREF lineC = blendC(BG, g_toastError ? REDC : BORDER, p);
    rr(dc, {x, y, x + tw, y + 40}, 10, fill, lineC);
    txtR(dc, g_toast, {x + 14, y, x + tw - 14, y + 40}, 13, FW_NORMAL,
         blendC(BG, TEXT, p), DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}
void paint(HDC dc) {
    g_animDirty = false;
    fillR(dc, {0, 0, DW, DH}, BG);
    drawSidebar(dc);
    double age = (GetTickCount() - g_pageStart) / 350.0;
    double p = std::clamp(age, 0.0, 1.0);
    p = 1 - std::pow(1 - p, 3);  // ease-out, design .35s
    int dy = (int)std::lround((1 - p) * 6);
    switch (g_page) {
    case 0: paintHome(dc, dy); break;
    case 1: paintSync(dc, dy); break;
    case 2: paintStudio(dc, dy); break;
    case 3: paintCompat(dc, dy); break;
    case 4: paintSettings(dc, dy); break;
    default: paintAbout(dc, dy); break;
    }
    paintToast(dc);
}

// ---- actions ----
void toast(const std::string& s, bool err = false) {
    g_toast = s; g_toastError = err; g_toastOn = true;
    g_toastStart = GetTickCount();
    invalidate();
}
void toggleHeaders() {
    std::vector<Row> headers;
    for (const auto& r : g_rows) if (r.isHeader) headers.push_back(r);
    if (headers.empty() || !headers[0].toggleEnabled) return;
    bool any = false;
    for (auto& h : headers) if (g_selectedChannels.count(h.key)) any = true;
    if (!any) {
        for (auto& h : headers) g_selectedChannels.insert(h.key);
        if (g_effectsEnabled) applyCurrent();
        else { g_status = "ARGB headers selected. Lighting is paused, so nothing was sent."; rebuildRows(); }
    } else {
        for (auto& h : headers) toggleChannel(h);
    }
    rebuildRows(); invalidate();
}
void cardAction(int i) {
    auto cs = cards();
    if (cs[i].grey || !cs[i].enabled) {
        toast(cs[i].name + " is not supported for control yet - no commands are sent.", true);
        return;
    }
    if (i == 0) {
        for (const auto& r : g_rows)
            if (r.category == "motherboard") { toggleChannel(r); break; }
    } else if (i == 1) toggleHeaders();
    rebuildRows(); invalidate();
}
void masterAction() {
    g_effectsEnabled = !g_effectsEnabled;
    updateTrayTooltip();
    if (g_effectsEnabled) {
        if (!g_selectedChannels.empty()) applyCurrent();
        else g_status = "Lighting enabled. Tick a device to apply lighting.";
    } else {
        cancelPendingApply();
        g_status = "Lighting paused. Lights stay as they are; changes will not be sent.";
    }
    rebuildRows(); invalidate();
}
void setColor(COLORREF c) {
    g_color = {(uint8_t)GetRValue(c), (uint8_t)GetGValue(c),
               (uint8_t)GetBValue(c)};
    if (g_effect == "rainbow" || g_effect == "spectrum-cycle")
        g_effect = "static";
    if (!g_selectedChannels.empty() && g_effectsEnabled) scheduleApply();
    invalidate();
}
void sliderSet(int which, POINT p) {
    RECT r = g_page == 0 ? (which == 1 ? dashBrightRect() : dashSpeedRect())
                         : (which == 1 ? brightRect() : speedRect());
    int pct = (int)std::lround(100.0 * (p.x - r.left) / (r.right - r.left));
    pct = std::clamp(pct, which == 1 ? 0 : 1, 100);
    if (which == 1) g_brightness = pct; else g_speed = pct;
    if (!g_selectedChannels.empty() && g_effectsEnabled) scheduleApply();
    invalidate();
}
struct View { double sx, sy; int w, h; };
// The design canvas fills the WHOLE client area at any window size:
// small window -> small UI, big/maximized window -> big UI, never a
// letterbox or empty black area. Mouse coordinates use the exact
// same x/y scales as painting, so clicks always land on what is
// drawn (sidebar pages included).
View viewFor(RECT rc) {
    int w = std::max(1, (int)(rc.right - rc.left));
    int h = std::max(1, (int)(rc.bottom - rc.top));
    return {(double)w / DW, (double)h / DH, w, h};
}
POINT designPt(HWND h, LPARAM l) {
    RECT rc; GetClientRect(h, &rc);
    View v = viewFor(rc);
    return {(int)(LOWORD(l) / v.sx), (int)(HIWORD(l) / v.sy)};
}
bool clickable(POINT p) {
    for (int i = 0; i < 6; ++i) if (inR(p, navRect(i))) return true;
    if (g_page == 0) {
        RECT cr = checkRect(); cr.top = 672; cr.bottom = 706;
        RECT rp = resetRect(); rp.top = 672; rp.bottom = 706;
        if (inR(p, masterRect()) || inR(p, cr) || inR(p, dashEffectRect()) ||
            inR(p, dashApplyRect()) || inR(p, dashBrightRect()) ||
            inR(p, dashSpeedRect())) return true;
        if ((halted() || safeMode()) && inR(p, rp)) return true;
        for (int i = 0; i < 4; ++i) if (inR(p, cardToggleRect(i))) return true;
        for (int i = 0; i < 7; ++i) if (inR(p, dashSwatchRect(i))) return true;
        for (int i = 0; i < 3; ++i) if (inR(p, dashZoneRect(i))) return true;
        if (g_effectOpen) {
            RECT er = dashEffectRect();
            if (inR(p, {er.left, er.bottom + 6, er.right, er.bottom + 254}))
                return true;
        }
    } else if (g_page == 2) {
        if (inR(p, effectRect()) || inR(p, applyRect()) ||
            inR(p, customRect()) || inR(p, brightRect()) ||
            inR(p, speedRect())) return true;
        for (int i = 0; i < 7; ++i) if (inR(p, swatchRect(i))) return true;
        for (int i = 0; i < 4; ++i) if (inR(p, zoneToggleRect(i))) return true;
        if (g_effectOpen) {
            RECT er = effectRect();
            if (inR(p, {er.left, er.bottom + 6, er.right, er.bottom + 254}))
                return true;
        }
    } else if (g_page == 1 || g_page == 3) {
        RECT cr = checkRect(); cr.top = 560; cr.bottom = 594;
        if (inR(p, cr)) return true;
    } else if (g_page == 4) {
        for (int i = 0; i < 7; ++i) if (inR(p, settingToggleRect(i))) return true;
    }
    return false;
}
void onClick(POINT p) {
    for (int i = 0; i < 6; ++i)
        if (inR(p, navRect(i))) {
            if (g_page != i) { g_page = i; g_pageStart = GetTickCount(); g_effectOpen = false; }
            invalidate(); return;
        }
    if (g_page == 0) {
        if (g_effectOpen) {
            RECT er = dashEffectRect();
            for (int i = 0; i < 6; ++i) {
                RECT it{er.left + 4, er.bottom + 10 + i * 40,
                        er.right - 4, er.bottom + 50 + i * 40};
                if (inR(p, it)) { pickEffect(kEffects[i].name); return; }
            }
            g_effectOpen = false; invalidate(); return;
        }
        if (inR(p, masterRect())) { masterAction(); return; }
        for (int i = 0; i < 4; ++i)
            if (inR(p, cardToggleRect(i))) { cardAction(i); return; }
        if (inR(p, dashEffectRect())) { g_effectOpen = true; invalidate(); return; }
        for (int i = 0; i < 7; ++i)
            if (inR(p, dashSwatchRect(i))) { setColor(kPresets[i]); return; }
        if (inR(p, dashBrightRect())) { g_drag = 1; sliderSet(1, p); return; }
        if (inR(p, dashSpeedRect())) { g_drag = 2; sliderSet(2, p); return; }
        for (int i = 0; i < 3; ++i)
            if (inR(p, dashZoneRect(i))) { cardAction(i); return; }
        if (inR(p, dashApplyRect())) {
            bool ok = applyCurrent(); toast(g_status, !ok); return;
        }
        RECT rp = resetRect(); rp.top = 672; rp.bottom = 706;
        if ((halted() || safeMode()) && inR(p, rp)) { resetControl(); return; }
        RECT cr = checkRect(); cr.top = 672; cr.bottom = 706;
        if (inR(p, cr)) { checkAgain(); toast(g_status, halted() || safeMode()); return; }
    } else if (g_page == 2) {
        if (g_effectOpen) {
            RECT er = effectRect();
            for (int i = 0; i < 6; ++i) {
                RECT it{er.left + 4, er.bottom + 10 + i * 40,
                        er.right - 4, er.bottom + 50 + i * 40};
                if (inR(p, it)) { pickEffect(kEffects[i].name); return; }
            }
            g_effectOpen = false; invalidate(); return;
        }
        if (inR(p, effectRect())) { g_effectOpen = true; invalidate(); return; }
        for (int i = 0; i < 7; ++i)
            if (inR(p, swatchRect(i))) { setColor(kPresets[i]); return; }
        if (inR(p, customRect())) {
            static COLORREF custom[16] = {};
            CHOOSECOLORA cc{}; cc.lStructSize = sizeof(cc);
            cc.hwndOwner = g_hwnd;
            cc.rgbResult = RGB(g_color.r, g_color.g, g_color.b);
            cc.lpCustColors = custom;
            cc.Flags = CC_FULLOPEN | CC_RGBINIT;
            if (ChooseColorA(&cc)) setColor(cc.rgbResult);
            return;
        }
        if (inR(p, brightRect())) { g_drag = 1; sliderSet(1, p); return; }
        if (inR(p, speedRect())) { g_drag = 2; sliderSet(2, p); return; }
        for (int i = 0; i < 4; ++i)
            if (inR(p, zoneToggleRect(i))) { cardAction(i); return; }
        if (inR(p, applyRect())) {
            bool ok = applyCurrent();
            toast(g_status, !ok);
            return;
        }
        RECT cr = checkRect(); cr.top = 680; cr.bottom = 714;
        if (inR(p, cr)) { checkAgain(); return; }
    } else if (g_page == 1 || g_page == 3) {
        RECT cr = checkRect(); cr.top = 560; cr.bottom = 594;
        if (inR(p, cr)) { checkAgain(); toast(g_status, halted() || safeMode()); return; }
        RECT rp = resetRect(); rp.top = 560; rp.bottom = 594;
        if ((halted() || safeMode()) && inR(p, rp)) { resetControl(); return; }
    } else if (g_page == 4) {
        for (int i = 0; i < 7; ++i)
            if (inR(p, settingToggleRect(i))) { toggleSetting(i); return; }
    }
}
RECT defaultWindowRect() {
    RECT wa{}; SystemParametersInfoA(SPI_GETWORKAREA, 0, &wa, 0);
    int ww = std::min(1280, (int)((wa.right - wa.left) * 0.92));
    int wh = ww * DH / DW;
    if (wh > (wa.bottom - wa.top) * 0.92) {
        wh = (int)((wa.bottom - wa.top) * 0.92);
        ww = wh * DW / DH;
    }
    int x = wa.left + ((wa.right - wa.left) - ww) / 2;
    int y = wa.top + ((wa.bottom - wa.top) - wh) / 2;
    return {x, y, x + ww + 16, y + wh + 39};
}
LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE:
        g_lastTick = GetTickCount();
        g_pageStart = g_lastTick;
        SetTimer(h, TIMER_ANIM, 16, nullptr);  // ~60fps preview/anim
        return 0;
    case WM_TIMER:
        if (w == TIMER_ANIM) {
            DWORD now = GetTickCount();
            double dt = (now - g_lastTick) / 1000.0;
            g_lastTick = now;
            // Idle CPU: frames only while something truly animates -
            // a moving effect on a strip page, a settling hover/knob/
            // slider, the dropdown, toast, or page transition. A
            // static/off effect with settled controls paints nothing.
            bool stripPage = g_page == 0 || g_page == 2;
            bool movingEffect = g_effectsEnabled &&
                g_effect != "static" && g_effect != "off" &&
                g_effect != "direct";
            bool visible = IsWindowVisible(h) && !IsIconic(h);
            if (visible && stripPage && movingEffect) {
                g_animT += dt * (0.2 + g_speed / 25.0);
                invalidate();
            } else if (visible && (g_animDirty || g_toastOn ||
                       (g_effectOpen && g_dropAnim < 0.98) ||
                       (!g_effectOpen && g_dropAnim > 0.02) ||
                       (now - g_pageStart) < 400)) {
                if (stripPage) g_animT += dt * (0.2 + g_speed / 25.0);
                invalidate();
            }
            return 0;
        }
        if (w == TIMER_APPLY) {
            KillTimer(h, TIMER_APPLY);
            g_applyTimerRunning = false;
            if (g_applyDirty) applyCurrent();
            return 0;
        }
        if (w == TIMER_DEVICE) {
            KillTimer(h, TIMER_DEVICE);
            if (g_settings.eventDriven) { scanAndProbe(); invalidate(); }
            return 0;
        }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc; GetClientRect(h, &rc);
        // 2x supersampled design canvas, scaled to window (smooth).
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, DW * 2, DH * 2);
        HGDIOBJ ob = SelectObject(mem, bmp);
        SetMapMode(mem, MM_ANISOTROPIC);
        SetWindowExtEx(mem, DW, DH, nullptr);
        SetViewportExtEx(mem, DW * 2, DH * 2, nullptr);
        paint(mem);
        View v = viewFor(rc);
        fillR(dc, rc, BG);
        SetStretchBltMode(dc, HALFTONE);
        // Source rect is in the memory DC's LOGICAL coordinates:
        // DW x DH logical maps to the full 2x supersampled bitmap.
        // Passing DW*2/DH*2 here made the UI render at half size in
        // the top-left quarter with black around it, and every
        // mouse click landed at twice the intended design point.
        StretchBlt(dc, 0, 0, v.w, v.h, mem, 0, 0, DW, DH, SRCCOPY);
        SelectObject(mem, ob);
        DeleteObject(bmp); DeleteDC(mem);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEMOVE: {
        POINT p = designPt(h, l);
        if (p.x == g_hover.x && p.y == g_hover.y && !g_drag) return 0;
        g_hover = p;
        if (!g_trackingMouse) {
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, h, 0};
            TrackMouseEvent(&tme); g_trackingMouse = true;
        }
        SetCursor(LoadCursorA(nullptr,
                              clickable(p) ? IDC_HAND : IDC_ARROW));
        if (g_drag) sliderSet(g_drag, p);
        invalidate();
        return 0;
    }
    case WM_MOUSELEAVE:
        g_hover = {-1000, -1000}; g_trackingMouse = false;
        invalidate(); return 0;
    case WM_LBUTTONDOWN: {
        SetFocus(h);
        onClick(designPt(h, l));
        if (g_drag) SetCapture(h);
        return 0;
    }
    case WM_LBUTTONUP:
        if (g_drag) { g_drag = 0; ReleaseCapture(); invalidate(); }
        return 0;
    case WM_KEYDOWN:
        if ((GetKeyState(VK_CONTROL) & 0x8000) && w >= '1' && w <= '6') {
            g_page = (int)w - '1'; g_pageStart = GetTickCount();
            invalidate(); return 0;
        }
        if ((GetKeyState(VK_CONTROL) & 0x8000) && w == 'Q') {
            g_quitting = true; DestroyWindow(h); return 0;
        }
        if (w == VK_F5) { checkAgain(); return 0; }
        return 0;
    case WM_DEVICECHANGE:
        SetTimer(h, TIMER_DEVICE, 800, nullptr);  // debounce hot-plug
        return TRUE;
    case WM_TRAY:
        if (l == WM_LBUTTONDBLCLK) showMainWindow(h);
        else if (l == WM_RBUTTONUP) trayMenu(h);
        return 0;
    case WM_SIZE:
        invalidate(); return 0;
    case WM_GETMINMAXINFO: {
        auto* mm = (MINMAXINFO*)l;
        mm->ptMinTrackSize = {880, 540};
        return 0;
    }
    case WM_CLOSE:
        if (!g_quitting &&
            onClose(g_settings, g_trayAvailable) ==
                TrayWindowAction::HideToTray) {
            ShowWindow(h, SW_HIDE);
            return 0;
        }
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        KillTimer(h, TIMER_ANIM);
        KillTimer(h, TIMER_APPLY);
        KillTimer(h, TIMER_DEVICE);
        trayRemove();
        PostQuitMessage(0);
        return 0;
    default:
        if (m == g_taskbarCreatedMsg && g_taskbarCreatedMsg) trayAdd(h);
        return DefWindowProcA(h, m, w, l);
    }
}
}  // namespace

int WINAPI WinMain(HINSTANCE hi, HINSTANCE, LPSTR cmdLine, int show) {
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_APPLICATION_DIR |
                             LOAD_LIBRARY_SEARCH_SYSTEM32);
    using SetDpiContextFn = BOOL(WINAPI*)(HANDLE);
    if (HMODULE user32 = GetModuleHandleA("user32.dll")) {
        SetDpiContextFn setContext = nullptr;
        FARPROC proc = GetProcAddress(user32,
                                      "SetProcessDpiAwarenessContext");
        static_assert(sizeof(setContext) == sizeof(proc));
        std::memcpy(&setContext, &proc, sizeof(setContext));
        if (!setContext ||
            !setContext(reinterpret_cast<HANDLE>(-4)))
            SetProcessDPIAware();
    } else SetProcessDPIAware();
    g_singleInstanceMutex =
        CreateMutexA(nullptr, FALSE, "Local\\NRGBSingleInstance");
    if (g_singleInstanceMutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND existing = FindWindowA("NRGBWindow", nullptr)) {
            ShowWindow(existing, SW_SHOW);
            if (IsIconic(existing)) ShowWindow(existing, SW_RESTORE);
            SetForegroundWindow(existing);
        }
        return 0;
    }
    bool minimizedFlag =
        cmdLine && std::strstr(cmdLine, "--minimized") != nullptr;
    std::vector<char> pathBuf(32768, 0);
    DWORD pathLen = GetModuleFileNameA(nullptr, pathBuf.data(),
                                       (DWORD)pathBuf.size());
    g_exePath.assign(pathBuf.data(), pathLen);
    g_exeDir = fs::path(g_exePath).parent_path();
    if (g_exeDir.empty()) g_exeDir = fs::current_path();
    g_core = std::make_unique<Core>();
    core().drivers.addDriver(core().aura);
    {
        std::string logError;
        core().logger.setPath((g_exeDir / "nrgb.log").string(), logError);
    }
    loadSettingsAndLedCounts();
    initCore();
    initProfiles();
    rebuildRows();
    if (!g_settingsUsedDefaults) {
        std::string error;
        if (!applyStartWithWindowsPlan(
                planStartWithWindows(g_settings, g_exePath), error))
            g_settingsStatus =
                "Start with Windows could not be applied in the Windows "
                "registry. Open Settings and tick it again to retry.";
    }
    g_taskbarCreatedMsg = RegisterWindowMessageA("TaskbarCreated");
    WNDCLASSA wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hi;
    wc.lpszClassName = "NRGBWindow";
    wc.hbrBackground = CreateSolidBrush(BG);
    wc.hCursor = LoadCursorA(nullptr, IDC_ARROW);
    HICON icon = LoadIconA(hi, MAKEINTRESOURCEA(101));
    wc.hIcon = icon ? icon : LoadIconA(nullptr, IDI_APPLICATION);
    RegisterClassA(&wc);
    RECT want = defaultWindowRect();
    HWND h = CreateWindowA("NRGBWindow", "N/RGB", WS_OVERLAPPEDWINDOW,
                           want.left, want.top, want.right - want.left,
                           want.bottom - want.top, nullptr, nullptr, hi,
                           nullptr);
    if (!h) return 1;
    g_hwnd = h;
    trayAdd(h);
    switch (onStartup(g_settings, minimizedFlag, g_trayAvailable)) {
    case TrayWindowAction::HideToTray: ShowWindow(h, SW_HIDE); break;
    case TrayWindowAction::MinimizeNormal:
        ShowWindow(h, SW_SHOWMINIMIZED); break;
    default:
        ShowWindow(h, show == SW_HIDE ? SW_SHOWNORMAL : show); break;
    }
    UpdateWindow(h);
    MSG msg;
    while (GetMessageA(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    core().drivers.shutdown();
    core().logger.shutdown(true);
    if (g_singleInstanceMutex) CloseHandle(g_singleInstanceMutex);
    return (int)msg.wParam;
}
