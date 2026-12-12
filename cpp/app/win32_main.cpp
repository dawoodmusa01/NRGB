// N/RGB — Windows app (Win32 custom-drawn UI, no Qt needed).
//
// This is the shipped Windows EXE, wired to the real urgb_core:
// - createPlatformHidTransport + AuraDriver::probeHardware (read-only
//   firmware/config queries) at startup; ARGB header rows appear only
//   for headers the controller actually reports. If the controller is
//   not found or its reply cannot be verified, no header rows are
//   shown and only an honest Motherboard row remains.
// - Keyboard/Mouse rows appear only when the DetectionEngine finds
//   them in the verified device database. RAM is never shown, never
//   probed, never sent commands.
// - Effect/colour/brightness/speed changes apply through
//   SelectionManager -> DriverManager -> AuraDriver (the safety and
//   ownership gate), only to the channels the user ticked. Deselecting
//   a channel restores the default rainbow on that channel only.
//   Any error stops control (motherboard safety), the status line
//   explains it in English, and nothing retries on its own; only the
//   user's explicit "Reset control" click re-enables control.
// - Each ARGB header row has an LED-count stepper (1..120, default
//   60), saved in nrgb-settings.json beside the EXE and used by the
//   Direct effect's per-LED frames.
// - Settings toggles (Start with Windows via the HKCU Run registry
//   key, Start minimized, Minimize to tray, Background mode) are all
//   default OFF, saved through AppSettingsManager to
//   nrgb-settings.json, and only act when the user ticks them.
// - Tray icon (N logo) with Open / Effects on-off / Exit, double-click
//   opens. Minimize/close go to the tray only when ticked.
// - Vendor conflict detection is wired for real: each scan also
//   enumerates running processes (Toolhelp32, names only) and gives
//   the core truthful OwnershipProbeFacts (vendor app/service
//   running, HID exclusive-access error, probe complete or not).
//   MSI Center / Mystic Light / Armoury Crate and the rest of the
//   core catalogue are recognised; merely running is NOT a
//   conflict, exclusive/unknown ownership puts the device in safe
//   mode with writes off, and Check Again / Reset send the real
//   facts so safe mode can clear on verified-free evidence. The
//   device then stays deselected until the user ticks it (no
//   auto-resume) and no vendor app is ever terminated.
// - Profile dropdown (core ProfileStore in profiles\): preview,
//   load, save, new, rename, duplicate, delete (two-step confirm),
//   import, export, set default. Colour preset swatches, HEX/RGB
//   readout and hover tooltips sit on the Home lighting card. Check Again
//   re-runs detection + the read-only probe. Errors raise a toast
//   and land in the Settings activity log (nrgb.log beside the EXE);
//   settings/profile persistence failures are shown, never hidden.
// - Screen text is English only. Layout is the approved redesign:
//   dark navy, sidebar Home/Settings/About, Control Center, cards,
//   purple toggles; the 1280x820 design canvas scales uniformly
//   (never stretched) and is supersampled 2x then downscaled, so
//   edges and text stay smooth at any window size. The window
//   opens large (most of the work area, centred, like a full app),
//   dragging any edge/corner auto-scales the whole UI up or down
//   with the aspect ratio locked so it always fills the window
//   with no letterbox margins, and moving to a display with a
//   different scaling (DPI) resizes it to match. Hover states,
//   animated toggle knobs and a dark in-window effect picker keep
//   interaction feeling like one app, not native popups.
//
// Honest limits kept from the core: header occupancy (fan/strip
// plugged in) cannot be detected electrically; firmware effects use
// the controller's own speed (the protocol has no speed field), so
// the speed slider only sets the update frame rate for Direct;
// lighting effects are not visually verified yet.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>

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
#include <utility>
#include <vector>

using namespace urgb;
namespace fs = std::filesystem;

namespace {

// ---- palette (Dawood design, index.html tokens) ----
// --bg #0A0F1F, --surface #111834, --line #1D2547,
// --text #E7E9F4, --muted #8890B0, --accent #8B5CF6, radius 14.
const COLORREF BG      = RGB(10, 15, 31);
const COLORREF SIDEBAR = RGB(10, 15, 31);
const COLORREF CARD    = RGB(17, 24, 52);
const COLORREF CARD2   = RGB(10, 15, 31);
const COLORREF BORDER  = RGB(29, 37, 71);
const COLORREF TEXT    = RGB(231, 233, 244);
const COLORREF MUTED   = RGB(136, 144, 176);
const COLORREF PURPLE  = RGB(139, 92, 246);
const COLORREF PURPLE2 = RGB(32, 27, 63);
const COLORREF GREEN   = RGB(52, 211, 153);
const COLORREF AMBER   = RGB(245, 176, 65);
const COLORREF REDC    = RGB(248, 113, 113);
const COLORREF GREY    = RGB(29, 37, 71);

const int SW = 220;              // sidebar width
const int DW = 1280, DH = 820;   // design canvas, scaled to window
const UINT WM_TRAY = WM_APP + 1;
const int TIMER_APPLY = 1;
const int TIMER_STEPPER = 2;
const int TIMER_ANIM = 3;
const int TIMER_TOAST = 4;
const int TIMER_DEVICE = 5;

// ---- core wiring (same shape as the Qt app's App struct) ----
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
int g_page = 0;  // 0 Home, 1 Settings, 2 About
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
double g_hue = 0.75;
bool g_colorIsWhite = false;
int g_brightness = 100;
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
std::string g_stepperKey;
int g_stepperDir = 0;
NOTIFYICONDATAA g_tray{};
bool g_trayAvailable = false;
bool g_quitting = false;
bool g_effectOpen = false;              // dark in-window effect picker
POINT g_hover{-1000, -1000};            // design-space mouse position
bool g_trackingMouse = false;
std::map<std::string, double> g_toggleAnim;  // knob position 0..1
bool g_animTimerRunning = false;
UINT g_taskbarCreatedMsg = 0;
// Profiles (core ProfileStore beside the EXE, in profiles\).
std::unique_ptr<ProfileStore> g_profileStore;
std::string g_activeProfile = "Default";
std::vector<ProfileInfo> g_profileList;
std::vector<std::string> g_profileWarnings;
bool g_profileOpen = false;
int g_profileEdit = 0;  // 0 none, 1 new, 2 rename, 3 duplicate
std::string g_profileEditText;
bool g_profileDeleteArmed = false;
std::string g_profilePreview;  // cached saved-profile preview text
std::string g_tooltipText;     // hover tooltip currently shown
RECT g_tooltipRect{0, 0, 0, 0};
// Check Again / loading, device-list scroll, toast + activity log.
bool g_checking = false;
int g_rowScroll = 0;
std::string g_toast;
bool g_toastError = false;
struct LogEntry { std::string time, level, message; };
std::deque<LogEntry> g_log;
RECT g_sizingStart{};
bool g_sizing = false;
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
    if (g_hwnd) SetTimer(g_hwnd, TIMER_TOAST, 6000, nullptr);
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

RgbColor currentColor() {
    if (g_colorIsWhite) return {255, 255, 255};
    double h = g_hue - std::floor(g_hue);
    double x = 1.0 - std::fabs(std::fmod(h * 6.0, 2.0) - 1.0);
    double r = 0, g = 0, b = 0;
    switch ((int)(h * 6.0) % 6) {
        case 0: r = 1; g = x; break;
        case 1: r = x; g = 1; break;
        case 2: g = 1; b = x; break;
        case 3: g = x; b = 1; break;
        case 4: r = x; b = 1; break;
        default: r = 1; b = x; break;
    }
    return {(uint8_t)std::lround(r * 255), (uint8_t)std::lround(g * 255),
            (uint8_t)std::lround(b * 255)};
}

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

// Display order for the effect menu. Every entry must exist in the
// driver's auraEffects() table; anything the driver does not
// implement is never shown (no fake effects).
const std::vector<std::string>& effectOrder() {
    static const std::vector<std::string> order = {
        "rainbow", "static", "breathing", "spectrum-cycle", "wave",
        "chase", "chase-fade", "spectrum-chase", "spectrum-chase-fade",
        "chase-rainbow", "flashing", "random-flicker", "music",
        "spectrum-breathing", "direct", "off"};
    return order;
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
// .json; RAM is deliberately absent so it can never be probed/shown.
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
Profile profileSnapshot(const std::string& name) {
    Profile profile;
    profile.name = name;
    EffectSettings settings = currentSettings();
    DeviceProfileEntry mobo;
    mobo.selected = !g_selectedChannels.empty();
    mobo.settings = settings;
    profile.devices[g_moboId] = mobo;
    for (const auto& row : g_rows) {
        if (row.category != "motherboard" && !row.isHeader) continue;
        std::string key = row.category == "motherboard" ? "onboard" : row.key;
        DeviceProfileEntry entry;
        entry.selected = g_selectedChannels.count(key) != 0;
        entry.settings = settings;
        profile.devices[key] = entry;
    }
    return profile;
}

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
                g_colorIsWhite = st.color.r == 255 && st.color.g == 255 &&
                                 st.color.b == 255;
                if (!g_colorIsWhite) {
                    double r = st.color.r / 255.0, g = st.color.g / 255.0,
                           b = st.color.b / 255.0;
                    double mx = std::max({r, g, b}), mn = std::min({r, g, b});
                    if (mx > mn) {
                        double d = mx - mn, h;
                        if (mx == r) h = std::fmod((g - b) / d, 6.0);
                        else if (mx == g) h = (b - r) / d + 2;
                        else h = (r - g) / d + 4;
                        g_hue = h / 6.0;
                        if (g_hue < 0) g_hue += 1;
                    }
                }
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
HFONT makeFont(int px, int weight) {
    static std::map<std::pair<int, int>, HFONT> cache;
    auto key = std::make_pair(px, weight);
    auto it = cache.find(key);
    if (it != cache.end()) return it->second;
    HFONT f = CreateFontA(-px, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET,
                          0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
    cache[key] = f;
    return f;
}
HBRUSH brushFor(HDC dc, COLORREF c) {
    SetDCBrushColor(dc, c);
    return (HBRUSH)GetStockObject(DC_BRUSH);
}
HPEN penFor(HDC dc, COLORREF c, int w) {
    if (w <= 1) {
        SetDCPenColor(dc, c);
        return (HPEN)GetStockObject(DC_PEN);
    }
    static std::map<std::pair<COLORREF, int>, HPEN> cache;
    auto key = std::make_pair(c, w);
    auto it = cache.find(key);
    if (it != cache.end()) return it->second;
    if (cache.size() >= 128) {
        // Bounded: purane pen delete karke cache saaf. Paint single
        // thread hai aur helpers pen select karke foran deselect
        // karte hain, is liye yahan koi pen selected nahi hota.
        for (auto& [k, pen] : cache) DeleteObject(pen);
        cache.clear();
    }
    HPEN pen = CreatePen(PS_SOLID, w, c);
    cache[key] = pen;
    return pen;
}
COLORREF blend(COLORREF a, COLORREF b, double t) {
    t = std::clamp(t, 0.0, 1.0);
    return RGB((int)std::lround(GetRValue(a) + (GetRValue(b) - GetRValue(a)) * t),
               (int)std::lround(GetGValue(a) + (GetGValue(b) - GetGValue(a)) * t),
               (int)std::lround(GetBValue(a) + (GetBValue(b) - GetBValue(a)) * t));
}
void fillRectC(HDC dc, RECT r, COLORREF c) { FillRect(dc, &r, brushFor(dc, c)); }
void rrect(HDC dc, int x, int y, int w, int h, int rad, COLORREF fillC,
           COLORREF lineC) {
    HGDIOBJ ob = SelectObject(dc, brushFor(dc, fillC));
    HGDIOBJ op = SelectObject(dc, penFor(dc, lineC, 1));
    RoundRect(dc, x, y, x + w, y + h, rad * 2, rad * 2);
    SelectObject(dc, ob);
    SelectObject(dc, op);
}
void rrectOutline(HDC dc, int x, int y, int w, int h, int rad, COLORREF lineC,
                  int lw) {
    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    HGDIOBJ op = SelectObject(dc, penFor(dc, lineC, lw));
    RoundRect(dc, x, y, x + w, y + h, rad * 2, rad * 2);
    SelectObject(dc, ob);
    SelectObject(dc, op);
}
// Soft drop shadow under a card: two offset rounded rects, darkest
// first. With 2x supersampling the steps read as a gentle shadow.
void cardShadow(HDC dc, int x, int y, int w, int h, int rad) {
    rrect(dc, x + 2, y + 7, w, h, rad, RGB(5, 7, 16), RGB(5, 7, 16));
    rrect(dc, x + 1, y + 4, w, h, rad, RGB(7, 10, 21), RGB(7, 10, 21));
}
void drawTextLine(HDC dc, const std::string& s, int x, int y, int px,
                  int weight, COLORREF c) {
    HGDIOBJ of = SelectObject(dc, makeFont(px, weight));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, c);
    TextOutA(dc, x, y, s.c_str(), (int)s.size());
    SelectObject(dc, of);
}
int textWidth(HDC dc, const std::string& s, int px, int weight) {
    HGDIOBJ of = SelectObject(dc, makeFont(px, weight));
    SIZE sz{};
    GetTextExtentPoint32A(dc, s.c_str(), (int)s.size(), &sz);
    SelectObject(dc, of);
    return sz.cx;
}
// Wrapped or ellipsised text inside a rect; keeps long English status
// lines from ever overlapping neighbouring controls.
void drawTextRect(HDC dc, const std::string& s, RECT r, int px, int weight,
                  COLORREF c, bool wrap) {
    HGDIOBJ of = SelectObject(dc, makeFont(px, weight));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, c);
    UINT flags = DT_LEFT | DT_TOP | DT_NOPREFIX |
                 (wrap ? DT_WORDBREAK
                       : (DT_SINGLELINE | DT_END_ELLIPSIS));
    DrawTextA(dc, s.c_str(), (int)s.size(), &r, flags);
    SelectObject(dc, of);
}
void line(HDC dc, int x1, int y1, int x2, int y2, COLORREF c, int w) {
    HGDIOBJ op = SelectObject(dc, penFor(dc, c, w));
    MoveToEx(dc, x1, y1, nullptr);
    LineTo(dc, x2, y2);
    SelectObject(dc, op);
}
void poly(HDC dc, POINT* pts, int n, COLORREF fillC, COLORREF lineC, int w) {
    HGDIOBJ ob = SelectObject(dc, brushFor(dc, fillC));
    HGDIOBJ op = SelectObject(dc, penFor(dc, lineC, w));
    Polygon(dc, pts, n);
    SelectObject(dc, ob);
    SelectObject(dc, op);
}
void ellipse(HDC dc, int x, int y, int w, int h, COLORREF fillC,
             COLORREF lineC, int lw) {
    HGDIOBJ ob = SelectObject(dc, brushFor(dc, fillC));
    HGDIOBJ op = SelectObject(dc, penFor(dc, lineC, lw));
    Ellipse(dc, x, y, x + w, y + h);
    SelectObject(dc, ob);
    SelectObject(dc, op);
}
bool hoverIn(RECT r) {
    return g_hover.x >= r.left && g_hover.x < r.right &&
           g_hover.y >= r.top && g_hover.y < r.bottom;
}
void chevron(HDC dc, int cx, int cy, COLORREF c, bool up) {
    int d = up ? -1 : 1;
    line(dc, cx - 6, cy - 3 * d, cx, cy + 3 * d, c, 2);
    line(dc, cx, cy + 3 * d, cx + 6, cy - 3 * d, c, 2);
}

// ---- icons (drawn, one consistent style) ----
void iconLogo(HDC dc, int x, int y, int s) {
    // Design logo: solid accent rounded square, dark N.
    rrect(dc, x, y, s, s, s / 4, PURPLE, PURPLE);
    int lw = std::max(3, s / 8);
    int pad = s / 4;
    line(dc, x + pad, y + s - pad, x + pad, y + pad, BG, lw);
    line(dc, x + s - pad, y + s - pad, x + s - pad, y + pad, BG, lw);
    line(dc, x + pad, y + pad, x + s - pad, y + s - pad, BG, lw);
}
void iconHome(HDC dc, int cx, int cy, COLORREF c) {
    POINT roof[3] = {{cx - 11, cy - 1}, {cx, cy - 12}, {cx + 11, cy - 1}};
    poly(dc, roof, 3, c, c, 2);
    fillRectC(dc, {cx - 8, cy - 1, cx + 8, cy + 11}, c);
    fillRectC(dc, {cx - 3, cy + 3, cx + 3, cy + 11}, SIDEBAR);
}
void iconGear(HDC dc, int cx, int cy, COLORREF c) {
    for (int i = 0; i < 8; i++) {
        double a = i * 3.14159265 / 4;
        int x1 = cx + (int)(8 * cos(a)), y1 = cy + (int)(8 * sin(a));
        int x2 = cx + (int)(12 * cos(a)), y2 = cy + (int)(12 * sin(a));
        line(dc, x1, y1, x2, y2, c, 4);
    }
    ellipse(dc, cx - 8, cy - 8, 16, 16, c, c, 1);
    ellipse(dc, cx - 3, cy - 3, 7, 7, SIDEBAR, SIDEBAR, 1);
}
void iconInfo(HDC dc, int cx, int cy, COLORREF c) {
    ellipse(dc, cx - 10, cy - 10, 20, 20, SIDEBAR, c, 2);
    ellipse(dc, cx - 1, cy - 6, 3, 3, c, c, 1);
    fillRectC(dc, {cx - 1, cy - 1, cx + 2, cy + 6}, c);
}
void iconDev(HDC dc, int kind, int cx, int cy, bool grayed = false) {
    // Unsupported / not controllable devices are gray (design
    // .card.disabled), supported ones keep the accent.
    COLORREF c = grayed ? RGB(90, 96, 120) : PURPLE;
    if (kind == 0) {  // chip
        rrect(dc, cx - 10, cy - 10, 20, 20, 3, CARD2, c);
        rrect(dc, cx - 4, cy - 4, 8, 8, 2, CARD2, c);
        for (int i = -1; i <= 1; i++) {
            line(dc, cx + i * 7, cy - 15, cx + i * 7, cy - 10, c, 2);
            line(dc, cx + i * 7, cy + 10, cx + i * 7, cy + 15, c, 2);
            line(dc, cx - 15, cy + i * 7, cx - 10, cy + i * 7, c, 2);
            line(dc, cx + 10, cy + i * 7, cx + 15, cy + i * 7, c, 2);
        }
    } else if (kind == 1) {  // ARGB connector, 3 pins
        rrect(dc, cx - 13, cy + 2, 26, 9, 3, CARD2, c);
        for (int i = -1; i <= 1; i++) {
            fillRectC(dc, {cx + i * 8 - 2, cy - 12, cx + i * 8 + 2, cy + 2}, c);
            ellipse(dc, cx + i * 8 - 2, cy + 4, 5, 5, CARD2, c, 1);
        }
    } else if (kind == 2) {  // keyboard
        rrect(dc, cx - 15, cy - 9, 30, 18, 3, CARD2, c);
        for (int r = 0; r < 2; r++)
            for (int i = 0; i < 5; i++)
                fillRectC(dc, {cx - 12 + i * 5, cy - 6 + r * 6,
                               cx - 9 + i * 5, cy - 3 + r * 6}, c);
        fillRectC(dc, {cx - 8, cy + 5, cx + 8, cy + 8}, c);
    } else {  // mouse
        rrect(dc, cx - 8, cy - 14, 16, 28, 8, CARD2, c);
        line(dc, cx, cy - 14, cx, cy - 3, c, 2);
        fillRectC(dc, {cx - 1, cy - 10, cx + 2, cy - 5}, c);
    }
}
// Animated toggle: the knob eases to its new side over ~150 ms and
// the track colour blends with it, instead of snapping. The first
// time a key is seen it starts already in place (no startup motion).
void toggleSwitch(HDC dc, int x, int y, bool on, bool enabled,
                  const std::string& key) {
    auto it = g_toggleAnim.find(key);
    double pos;
    if (it == g_toggleAnim.end()) {
        pos = on ? 1.0 : 0.0;
        g_toggleAnim[key] = pos;
    } else {
        pos = it->second;
    }
    double target = on ? 1.0 : 0.0;
    if (std::fabs(pos - target) > 0.001 && g_hwnd && !g_animTimerRunning) {
        SetTimer(g_hwnd, TIMER_ANIM, 16, nullptr);
        g_animTimerRunning = true;
    }
    COLORREF track = enabled ? blend(GREY, PURPLE, pos) : GREY;
    if (enabled && hoverIn({x - 4, y - 4, x + 56, y + 32}))
        track = blend(track, TEXT, 0.12);
    rrect(dc, x, y, 52, 28, 14, track, track);
    int kx = x + 3 + (int)std::lround(24 * pos);
    ellipse(dc, kx, y + 4, 20, 20, enabled ? TEXT : MUTED,
            enabled ? TEXT : MUTED, 1);
}
void rainbowBar(HDC dc, int x, int y, int w, int h) {
    // True HSV hue gradient, column by column, so the colour under
    // the knob is exactly the colour that will be sent (the old
    // fixed stops drifted away from the HSV value mid-bar).
    for (int i = 0; i < w; i += 2) {
        double hue = (double)i / std::max(1, w);
        double xx = 1.0 - std::fabs(std::fmod(hue * 6.0, 2.0) - 1.0);
        double r = 0, g = 0, b = 0;
        switch ((int)(hue * 6.0) % 6) {
            case 0: r = 1; g = xx; break;
            case 1: r = xx; g = 1; break;
            case 2: g = 1; b = xx; break;
            case 3: g = xx; b = 1; break;
            case 4: r = xx; b = 1; break;
            default: r = 1; b = xx; break;
        }
        COLORREF c = RGB((int)std::lround(r * 255),
                         (int)std::lround(g * 255),
                         (int)std::lround(b * 255));
        int inset = 0;
        int edge = std::min(i, w - i);
        if (edge < 12) inset = (12 - edge) * (12 - edge) / 24;
        fillRectC(dc, {x + i, y + inset, x + i + 2, y + h - inset}, c);
    }
    rrectOutline(dc, x, y, w, h, 12, blend(BORDER, TEXT, 0.08), 1);
    if (!g_colorIsWhite) {
        RgbColor col = currentColor();
        int px = x + (int)(g_hue * w);
        px = std::clamp(px, x + 14, x + w - 14);
        ellipse(dc, px - 13, y + h / 2 - 11, 26, 26, RGB(5, 7, 16),
                RGB(5, 7, 16), 1);  // soft shadow under the knob
        ellipse(dc, px - 13, y + h / 2 - 13, 26, 26,
                RGB(col.r, col.g, col.b), TEXT, 3);
    }
}
void slider(HDC dc, int x, int y, int w, int pct) {
    rrect(dc, x, y, w, 8, 4, GREY, GREY);
    int fw = w * pct / 100;
    if (fw > 8) {
        // Violet gradient fill, light at the knob end.
        for (int i = 0; i < fw; i += 3) {
            COLORREF c = blend(PURPLE, PURPLE,
                               (double)i / std::max(1, w));
            int inset = (i < 6 || fw - i < 6) ? 1 : 0;
            fillRectC(dc, {x + i, y + inset, x + std::min(fw, i + 3),
                           y + 8 - inset}, c);
        }
    }
    bool hot = hoverIn({x, y - 12, x + w, y + 20});
    int kr = hot ? 12 : 11;
    ellipse(dc, x + fw - kr, y + 4 - kr + 2, kr * 2, kr * 2,
            RGB(5, 7, 16), RGB(5, 7, 16), 1);
    ellipse(dc, x + fw - kr, y + 4 - kr, kr * 2, kr * 2,
            RGB(243, 242, 255), PURPLE, 2);
}

// ---- layout geometry (shared by paint and hit-testing) ----
// Fixed comfortable row pitch; with more detected devices than fit
// (dynamic header counts), the list scrolls instead of shrinking
// rows until icons and text overlap.
const int ROW_PITCH = 76;
const int ROWS_TOP = 248;
const int ROWS_BOTTOM = 712;
int maxRowScroll() {
    int content = (int)g_rows.size() * ROW_PITCH;
    return std::max(0, content - (ROWS_BOTTOM - ROWS_TOP));
}
RECT rowRect(int i) {
    int y = ROWS_TOP + i * ROW_PITCH - g_rowScroll;
    return {266, y, 766, y + ROW_PITCH - 12};
}
RECT rowToggleRect(int i) {
    RECT r = rowRect(i);
    int cy = (r.top + r.bottom) / 2;
    return {706, cy - 14, 758, cy + 14};
}
RECT stepperMinusRect(int i) {
    RECT r = rowRect(i);
    int cy = (r.top + r.bottom) / 2;
    return {596, cy - 14, 622, cy + 14};
}
RECT stepperPlusRect(int i) {
    RECT r = rowRect(i);
    int cy = (r.top + r.bottom) / 2;
    return {660, cy - 14, 686, cy + 14};
}
RECT selectAllRect() { return {630, 190, 758, 230}; }
RECT effectRect() { return {834, 250, 1220, 306}; }
// Dark in-window effect picker: two columns under the effect box,
// drawn in the app's own style instead of a white native menu.
RECT effectPanelRect() { return {834, 314, 1220, 314 + 8 * 40 + 16}; }
RECT effectItemRect(int i) {
    int col = i % 2, row = i / 2;
    return {842 + col * 190, 322 + row * 40, 842 + col * 190 + 182,
            322 + row * 40 + 36};
}
RECT colourBarRect() { return {834, 322, 1166, 350}; }
RECT whiteSwatchRect() { return {1178, 322, 1210, 350}; }
// Colour preset swatches: one click sets the colour (hue presets
// plus the white swatch above). Names/hex show in the tooltip and
// the HEX/RGB readout beside the row.
struct ColourPreset { const char* name; double hue; };
const ColourPreset COLOUR_PRESETS[] = {
    {"Red", 0.0},     {"Orange", 0.083}, {"Yellow", 0.167},
    {"Green", 0.333}, {"Cyan", 0.5},     {"Blue", 0.667},
    {"Purple", 0.75}, {"Pink", 0.917}};
const int COLOUR_PRESET_COUNT = 8;
RECT presetRect(int i) {
    return {834 + i * 38, 360, 834 + i * 38 + 26, 386};
}
RECT sliderHitRect(int which) {
    return which == 1 ? RECT{834, 418, 1220, 450}
                      : RECT{834, 490, 1220, 522};
}
RECT runningPillRect() { return {1092, 18, 1252, 52}; }
RECT profileBoxRect() { return {1034, 106, 1224, 146}; }
RECT checkAgainRect() { return {612, 728, 758, 764}; }
// Profile panel: list (up to 6 visible) + action grid + name field.
RECT profilePanelRect() { return {802, 168, 1252, 668}; }
RECT profileItemRect(int i) {
    return {826, 216 + i * 42, 1228, 216 + i * 42 + 38};
}
RECT profileEditRect() { return {826, 216, 1228, 258}; }
RECT profileActionRect(int i) {
    int col = i % 2, row = i / 2;
    return {826 + col * 206, 486 + row * 44, 826 + col * 206 + 196,
            486 + row * 44 + 38};
}
const int PROFILE_ACTIONS = 8;  // Save New Rename Duplicate Delete Import Export Default
// Settings: 7 toggles in two columns (tray/startup left, detection
// and profile behaviour right).
RECT settingsToggleRect(int i) {
    int col = i < 4 ? 0 : 1;
    int row = i < 4 ? i : i - 4;
    int x = col == 0 ? 640 : 1150;
    int y = 132 + row * 88;
    return {x, y, x + 52, y + 28};
}
RECT resetButtonRect() { return {834, 724, 1014, 760}; }
bool resetVisible() { return halted() || safeMode(); }
RECT aboutLinkRect() { return {300, 484, 540, 510}; }
bool inRect(POINT p, RECT r) {
    return p.x >= r.left && p.x < r.right && p.y >= r.top && p.y < r.bottom;
}
RECT expandRect(RECT r, int by) {
    return {r.left - by, r.top - by, r.right + by, r.bottom + by};
}

std::string statusTitle() {
    if (halted()) return "Control stopped";
    if (safeMode()) return "Safe mode";
    if (!g_controllerPresent) return "Controller not detected";
    if (!g_probeOk) return "Controller not verified";
    if (g_controlActive) return "RGB control active";
    if (!g_effectsEnabled) return "Effects paused";
    return "Controller detected";
}
std::string statusSub() {
    if (halted())
        return "Motherboard protection stopped all control. "
               "Reset manually to continue.";
    if (safeMode())
        return "This device is paused. Check the issue, then reset manually.";
    if (!g_controllerPresent)
        return "No motherboard RGB controller was found. "
               "No commands will be sent.";
    if (!g_probeOk)
        return "The controller reply could not be verified. "
               "No commands will be sent.";
    if (g_controlActive)
        return "Effect sent to the selected channels. "
               "Check the lights to confirm.";
    if (!g_effectsEnabled)
        return "Turn Effects back on in the tray menu to send changes.";
    if (g_selectedChannels.empty())
        return "Select a device, then choose an effect. "
               "Lighting is not verified yet.";
    return "Changes apply only to the selected channels.";
}
// Top pill wording (stage-1 UI): the app state, not just a dot.
std::string appRunningWord() {
    if (halted() || safeMode()) return "App Stopped";
    if (!g_effectsEnabled) return "App Paused";
    return "App Running";
}
COLORREF runningColor() {
    if (halted() || safeMode()) return REDC;
    if (!g_effectsEnabled) return AMBER;
    return GREEN;
}


// Design signature: 36-segment LED strip live preview. Preview only;
// it sends nothing and mirrors the chosen effect/colour/brightness.
void ledStripPreview(HDC dc, int x, int y, int w, int h) {
    const int n = 36, gap = 4;
    int seg = (w - gap * (n - 1)) / n;
    RgbColor base = currentColor();
    double bright = g_brightness / 100.0;
    for (int i = 0; i < n; i++) {
        double r = base.r, g = base.g, b = base.b, k = 1.0;
        if (g_effect == "rainbow" || g_effect == "spectrum" ||
            g_effect == "wave") {
            double hue = (double)i / n;
            double xx = 1.0 - std::fabs(std::fmod(hue * 6.0, 2.0) - 1.0);
            double rr = 0, gg = 0, bb = 0;
            switch ((int)(hue * 6.0) % 6) {
                case 0: rr = 1; gg = xx; break;
                case 1: rr = xx; gg = 1; break;
                case 2: gg = 1; bb = xx; break;
                case 3: gg = xx; bb = 1; break;
                case 4: rr = xx; bb = 1; break;
                default: rr = 1; bb = xx; break;
            }
            r = rr * 255; g = gg * 255; b = bb * 255;
        } else if (g_effect == "breathing" || g_effect == "pulse") {
            k = 0.35 + 0.65 * (0.5 + 0.5 * std::sin(i * 0.55));
        } else if (g_effect == "comet" || g_effect == "meteor") {
            k = i > n - 9 ? (i - (n - 9)) / 8.0 : 0.05;
        } else if (g_effect == "off") {
            k = 0.0;
        }
        COLORREF c = RGB((int)std::lround(r * bright * k),
                         (int)std::lround(g * bright * k),
                         (int)std::lround(b * bright * k));
        if (k == 0.0) c = RGB(34, 34, 34);
        rrect(dc, x + i * (seg + gap), y, seg, h, 3, c, c);
    }
}
void paintTooltip(HDC dc);
void paintHome(HDC dc) {
    drawTextLine(dc, "Dashboard", 246, 16, 24, FW_BOLD, TEXT);
    drawTextLine(dc, "ASUS motherboards only for now - other motherboards "
                 "coming soon  |  Sync Center: selected devices only", 246, 44, 13,
                 FW_NORMAL, MUTED);
    {
        RECT pill = runningPillRect();
        bool badPill = halted() || safeMode();
        COLORREF pillBg = badPill ? RGB(61, 24, 24)
                          : !g_effectsEnabled ? RGB(61, 48, 20)
                                              : RGB(20, 43, 41);
        COLORREF pillLine = badPill ? RGB(110, 44, 44)
                            : !g_effectsEnabled ? RGB(110, 84, 36)
                                                : RGB(36, 80, 68);
        rrect(dc, pill.left, pill.top, pill.right - pill.left,
              pill.bottom - pill.top, 17, pillBg, pillLine);
        ellipse(dc, pill.left + 16, 30, 10, 10, runningColor(),
                runningColor(), 1);
        drawTextLine(dc, appRunningWord(), pill.left + 34, 26, 14,
                     FW_BOLD, runningColor());
    }

    // status card
    cardShadow(dc, 246, 64, 1006, 96, 14);
    rrect(dc, 246, 64, 1006, 96, 14, CARD, BORDER);
    bool bad = halted() || safeMode();
    bool warn = !g_controllerPresent || !g_probeOk || !g_effectsEnabled;
    COLORREF iconBg = bad ? RGB(61, 24, 24) : warn ? RGB(61, 48, 20)
                                                   : RGB(24, 61, 54);
    COLORREF iconFg = bad ? REDC : warn ? AMBER : GREEN;
    rrect(dc, 276, 88, 48, 48, 14, iconBg, iconBg);
    if (bad || warn) {
        drawTextLine(dc, "!", 295, 94, 30, FW_BOLD, iconFg);
    } else {
        line(dc, 289, 112, 298, 121, GREEN, 5);
        line(dc, 298, 121, 315, 100, GREEN, 5);
    }
    drawTextRect(dc, statusTitle(), {348, 86, 826, 114}, 22, FW_BOLD, TEXT,
                 false);
    drawTextRect(dc, statusSub(), {348, 118, 826, 142}, 14, FW_NORMAL,
                 MUTED, false);
    line(dc, 838, 84, 838, 140, BORDER, 1);
    int sel = 0;
    for (const auto& r : g_rows)
        if (r.toggleOn) sel++;
    drawTextRect(dc, "Selected channels / devices", {862, 82, 1018, 102},
                 12, FW_NORMAL, MUTED, false);
    drawTextLine(dc, std::to_string(sel) + " / " +
                         std::to_string(g_rows.size()),
                 862, 106, 28, FW_BOLD, TEXT);
    line(dc, 1018, 84, 1018, 140, BORDER, 1);
    drawTextLine(dc, "Profile", 1034, 84, 14, FW_NORMAL, MUTED);
    rrect(dc, 1034, 106, 190, 40, 10,
          hoverIn(profileBoxRect()) || g_profileOpen
              ? blend(CARD2, PURPLE, 0.08) : CARD2,
          g_profileOpen ? PURPLE : BORDER);
    drawTextRect(dc, g_activeProfile, {1050, 116, 1178, 140}, 16,
                 FW_NORMAL, TEXT, false);
    chevron(dc, 1196, 126, MUTED, g_profileOpen);
    ledStripPreview(dc, 276, 148, 948, 7);

    // devices card: dynamic rows, only detected devices
    cardShadow(dc, 246, 176, 540, 612, 14);
    rrect(dc, 246, 176, 540, 612, 14, CARD, BORDER);
    drawTextLine(dc, "Devices", 274, 194, 21, FW_BOLD, TEXT);
    drawTextRect(dc,
                 std::to_string(g_rows.size()) +
                     " detected - LED count (manual) per ARGB header",
                 {274, 220, 620, 238}, 12, FW_NORMAL, MUTED, false);
    int selectable = 0, selectedSelectable = 0;
    for (const auto& r : g_rows) {
        if (r.toggleEnabled) {
            selectable++;
            if (r.toggleOn) selectedSelectable++;
        }
    }
    bool allOn = selectable > 0 && selectedSelectable == selectable;
    bool someOn = selectedSelectable > 0 && !allOn;
    drawTextLine(dc, "Select all", 636, 200, 14, FW_NORMAL,
                 selectable ? MUTED : GREY);
    bool selectHot = selectable > 0 && hoverIn(selectAllRect());
    rrect(dc, 712, 196, 26, 26, 7,
          (allOn || someOn) ? PURPLE : CARD2,
          selectHot ? PURPLE : (allOn || someOn) ? PURPLE : BORDER);
    if (allOn) {
        line(dc, 718, 209, 724, 215, TEXT, 3);
        line(dc, 724, 215, 733, 202, TEXT, 3);
    } else if (someOn) {
        line(dc, 718, 209, 732, 209, TEXT, 3);
    }
    line(dc, 274, 236, 758, 236, BORDER, 1);
    g_rowScroll = std::clamp(g_rowScroll, 0, maxRowScroll());
    for (int i = 0; i < (int)g_rows.size(); i++) {
        const Row& row = g_rows[i];
        RECT rr = rowRect(i);
        if (rr.bottom <= ROWS_TOP || rr.top >= ROWS_BOTTOM) continue;
        int cy = (rr.top + rr.bottom) / 2;
        bool grayed = !row.toggleEnabled && !row.toggleOn;
        bool rowHot = !grayed && hoverIn(rr);
        rrect(dc, rr.left, rr.top, rr.right - rr.left, rr.bottom - rr.top,
              11, grayed ? blend(CARD2, RGB(90, 96, 120), 0.08)
                 : rowHot ? blend(CARD2, PURPLE, 0.07) : CARD2,
              rowHot ? blend(BORDER, PURPLE, 0.45) : BORDER);
        rrect(dc, 274, cy - 24, 48, 48, 12, CARD, CARD);
        iconDev(dc, row.icon, 298, cy, grayed);
        drawTextLine(dc, row.name, 338, cy - 20, 18, FW_BOLD,
                     grayed ? RGB(110, 116, 140) : TEXT);
        COLORREF dot = grayed ? RGB(90, 96, 120) : row.dot;
        ellipse(dc, 338, cy + 9, 8, 8, dot, dot, 1);
        int subRight = row.isHeader ? 545 : 695;
        drawTextRect(dc, row.subtitle, {354, cy + 3, subRight, cy + 23}, 13,
                     FW_NORMAL,
                     grayed ? RGB(96, 102, 128) : MUTED, false);
        if (row.isHeader) {
            // LED-count stepper: 1..120, saved, used by Direct frames.
            drawTextLine(dc, "LEDs", 552, cy - 8, 12, FW_NORMAL, MUTED);
            RECT minus = stepperMinusRect(i);
            RECT plus = stepperPlusRect(i);
            COLORREF btnLine = row.toggleEnabled
                                   ? (hoverIn(minus) || hoverIn(plus)
                                          ? PURPLE : BORDER)
                                   : GREY;
            COLORREF btnText = row.toggleEnabled ? TEXT : MUTED;
            rrect(dc, minus.left, minus.top, 26, 28, 7, CARD, btnLine);
            rrect(dc, plus.left, plus.top, 26, 28, 7, CARD, btnLine);
            drawTextLine(dc, "-", minus.left + 9, minus.top + 3, 16,
                         FW_BOLD, btnText);
            drawTextLine(dc, "+", plus.left + 7, plus.top + 3, 16, FW_BOLD,
                         btnText);
            std::string value = std::to_string(ledCountFor(row.key));
            int vw = textWidth(dc, value, 14, FW_BOLD);
            drawTextLine(dc, value, 641 - vw / 2, cy - 9, 14, FW_BOLD,
                         row.toggleEnabled ? TEXT : MUTED);
        }
        RECT tr = rowToggleRect(i);
        toggleSwitch(dc, tr.left, tr.top, row.toggleOn, row.toggleEnabled,
                     "row:" + row.key);
    }
    if (maxRowScroll() > 0) {
        int trackH = ROWS_BOTTOM - ROWS_TOP;
        int thumbH = std::max(36, trackH * trackH /
                                      ((int)g_rows.size() * ROW_PITCH));
        int thumbY = ROWS_TOP + (trackH - thumbH) * g_rowScroll /
                                    std::max(1, maxRowScroll());
        rrect(dc, 772, ROWS_TOP, 5, trackH, 2, GREY, GREY);
        rrect(dc, 772, thumbY, 5, thumbH, 2, PURPLE, PURPLE);
    }
    if ((int)g_rows.size() < 4) {
        // Honest empty state instead of a big blank card (for example
        // in Windows Sandbox, where no controller exists at all).
        int py = 248 + (int)g_rows.size() * ROW_PITCH + 6;
        int ph = 706 - py;
        if (ph > 90) {
            rrect(dc, 266, py, 500, ph, 12, blend(CARD2, BG, 0.45), BORDER);
            int mid = py + ph / 2;
            iconDev(dc, 0, 516, mid - 58);
            const char* head = g_controllerPresent
                                   ? "No more devices detected"
                                   : "No lighting controller detected";
            int hw = textWidth(dc, head, 17, FW_BOLD);
            drawTextLine(dc, head, 516 - hw / 2, mid - 26, 17, FW_BOLD, TEXT);
            const char* lines[2] = {
                "Only devices found on this PC are shown.",
                "Connect a supported device, then press Check again."};
            for (int i = 0; i < 2; i++) {
                int lw = textWidth(dc, lines[i], 13, FW_NORMAL);
                drawTextLine(dc, lines[i], 516 - lw / 2, mid + 4 + i * 20,
                             13, FW_NORMAL, MUTED);
            }
        }
    }
    line(dc, 274, 722, 758, 722, BORDER, 1);
    drawTextRect(dc, "Only detected devices are shown.",
                 {274, 736, 600, 754}, 13, FW_NORMAL, MUTED, false);
    {
        RECT cb = checkAgainRect();
        rrect(dc, cb.left, cb.top, cb.right - cb.left,
              cb.bottom - cb.top, 10,
              hoverIn(cb) ? blend(PURPLE2, PURPLE, 0.35) : PURPLE2,
              PURPLE);
        const char* label = g_checking ? "Checking..." : "Check again";
        int lw = textWidth(dc, label, 14, FW_BOLD);
        drawTextLine(dc, label, (cb.left + cb.right - lw) / 2,
                     cb.top + 8, 14, FW_BOLD, TEXT);
    }
    std::string footer2 =
        g_probeOk
            ? "Headers detected: " +
                  std::to_string(g_probe.argbChannels) +
                  ". Fan/strip occupancy can't be detected."
            : "ARGB headers could not be detected, so none are shown.";
    drawTextRect(dc, footer2, {274, 756, 600, 774}, 13, FW_NORMAL, MUTED,
                 false);

    // lighting card
    cardShadow(dc, 802, 176, 450, 612, 14);
    rrect(dc, 802, 176, 450, 612, 14, CARD, BORDER);
    drawTextLine(dc, "Lighting Studio", 834, 196, 21, FW_BOLD, TEXT);
    drawTextRect(dc, "Applies to selected channels / devices only",
                 {834, 224, 1220, 244}, 13, FW_NORMAL, MUTED, false);
    rrect(dc, 834, 250, 386, 56, 12,
          hoverIn(effectRect()) || g_effectOpen
              ? blend(CARD2, PURPLE, 0.08) : CARD2,
          g_effectOpen ? PURPLE : hoverIn(effectRect())
                                      ? blend(BORDER, PURPLE, 0.5) : BORDER);
    for (int a = 0; a < 360; a += 6) {
        double r = a * 3.14159265 / 180;
        int px = 866 + (int)(12 * cos(r)), py = 278 + (int)(12 * sin(r));
        COLORREF c = RGB((int)(127 + 127 * cos(r)),
                         (int)(127 + 127 * cos(r - 2.09)),
                         (int)(127 + 127 * cos(r + 2.09)));
        ellipse(dc, px - 4, py - 4, 8, 8, c, c, 1);
    }
    ellipse(dc, 860, 272, 12, 12, CARD2, CARD2, 1);
    drawTextRect(dc, effectLabel(g_effect), {896, 266, 1170, 292}, 18,
                 FW_NORMAL, TEXT, false);
    chevron(dc, 1194, 278, MUTED, g_effectOpen);
    RECT bar = colourBarRect();
    rainbowBar(dc, bar.left, bar.top, bar.right - bar.left, 30);
    RECT sw = whiteSwatchRect();
    ellipse(dc, sw.left, sw.top, 32, 28, RGB(245, 246, 255),
            g_colorIsWhite ? PURPLE : BORDER, g_colorIsWhite ? 3 : 1);
    // Preset swatches (click to set) + live HEX readout. The full
    // HEX + RGB values also show in the preview box below.
    for (int i = 0; i < COLOUR_PRESET_COUNT; i++) {
        RECT pr = presetRect(i);
        double savedHue = g_hue;
        bool savedWhite = g_colorIsWhite;
        g_hue = COLOUR_PRESETS[i].hue;
        g_colorIsWhite = false;
        RgbColor pc = currentColor();
        g_hue = savedHue;
        g_colorIsWhite = savedWhite;
        bool current = !g_colorIsWhite &&
                       std::fabs(g_hue - COLOUR_PRESETS[i].hue) < 0.01;
        ellipse(dc, pr.left, pr.top, 26, 26, RGB(pc.r, pc.g, pc.b),
                current ? TEXT : hoverIn(pr) ? PURPLE : BORDER,
                current ? 3 : 1);
    }
    {
        RgbColor col = currentColor();
        char hex[16];
        std::snprintf(hex, sizeof(hex), "#%02X%02X%02X", col.r, col.g,
                      col.b);
        drawTextRect(dc, hex, {1140, 364, 1220, 386}, 13, FW_BOLD,
                     MUTED, false);
    }
    drawTextLine(dc, "Brightness", 834, 402, 16, FW_NORMAL, TEXT);
    std::string bval = std::to_string(g_brightness) + "%";
    drawTextLine(dc, bval, 1220 - textWidth(dc, bval, 15, FW_NORMAL), 402,
                 15, FW_NORMAL, MUTED);
    slider(dc, 834, 430, 386, g_brightness);
    bool direct = g_effect == "direct";
    drawTextLine(dc, direct ? "Frame rate" : "Speed", 834, 474, 16,
                 FW_NORMAL, TEXT);
    std::string sval = direct ? std::to_string(directFps()) + " fps"
                              : std::to_string(g_speed) + "%";
    drawTextLine(dc, sval, 1220 - textWidth(dc, sval, 15, FW_NORMAL), 474,
                 15, FW_NORMAL, MUTED);
    slider(dc, 834, 502, 386, g_speed);
    // Selected-colour preview: fills the card with something useful
    // and shows exactly what will be sent, hex included.
    {
        RgbColor col = currentColor();
        COLORREF swatch = g_colorIsWhite ? RGB(245, 246, 255)
                                         : RGB(col.r, col.g, col.b);
        rrect(dc, 834, 532, 386, 64, 12, CARD2, BORDER);
        ellipse(dc, 852, 546, 36, 36, swatch, blend(BORDER, TEXT, 0.15), 1);
        char hex[16];
        std::snprintf(hex, sizeof(hex), "#%02X%02X%02X", col.r, col.g, col.b);
        drawTextLine(dc, g_colorIsWhite ? "Selected colour - White"
                                        : "Selected colour",
                     902, 540, 15, FW_BOLD, TEXT);
        drawTextRect(dc,
                     std::string(hex) + "  -  RGB " +
                         std::to_string(col.r) + ", " +
                         std::to_string(col.g) + ", " +
                         std::to_string(col.b) + "  -  " +
                         effectLabel(g_effect),
                     {902, 566, 1220, 586}, 13, FW_NORMAL, MUTED, false);
        int selCount = (int)g_selectedChannels.size();
        drawTextRect(dc,
                     selCount == 0
                         ? "Applies to: no selected channels / devices yet"
                         : "Applies to: " + std::to_string(selCount) +
                               " selected channel(s) / device(s)",
                     {902, 584, 1220, 600}, 11, FW_NORMAL,
                     selCount == 0 ? AMBER : MUTED, false);
    }
    line(dc, 834, 616, 1220, 616, BORDER, 1);
    const AuraEffect* eff = findAuraEffect(g_effect);
    std::string note;
    if (direct)
        note = "Direct sends one per-LED frame using each header's LED "
               "count. Speed sets the update frame rate while you drag.";
    else if (eff && eff->usesColor)
        note = "Colour and brightness are sent to the controller. "
               "Speed is set by the controller for firmware effects.";
    else
        note = "This effect uses the controller's own colours. "
               "Speed is set by the controller for firmware effects.";
    drawTextRect(dc, note, {834, 626, 1220, 664}, 13, FW_NORMAL, MUTED,
                 true);
    ellipse(dc, 834, 678, 8, 8, bad ? REDC : warn ? AMBER : GREEN,
            bad ? REDC : warn ? AMBER : GREEN, 1);
    int statusBottom = resetVisible() ? 716 : 776;
    drawTextRect(dc, g_status, {850, 672, 1220, statusBottom}, 13,
                 FW_NORMAL, MUTED, true);
    if (resetVisible()) {
        RECT rb = resetButtonRect();
        rrect(dc, rb.left, rb.top, rb.right - rb.left, rb.bottom - rb.top,
              10, hoverIn(rb) ? blend(PURPLE2, PURPLE, 0.35) : PURPLE2,
              PURPLE);
        drawTextLine(dc, "Reset control", rb.left + 18, rb.top + 8, 15,
                     FW_BOLD, TEXT);
    }
    if (g_effectOpen) {
        // Effect picker overlay, drawn last so it sits above the card.
        RECT panel = effectPanelRect();
        cardShadow(dc, panel.left, panel.top, panel.right - panel.left,
                   panel.bottom - panel.top, 14);
        rrect(dc, panel.left, panel.top, panel.right - panel.left,
              panel.bottom - panel.top, 14, RGB(19, 27, 49),
              blend(BORDER, PURPLE, 0.35));
        int shown = 0;
        for (const auto& name : effectOrder()) {
            if (!findAuraEffect(name)) continue;  // driver truth only
            RECT item = effectItemRect(shown++);
            bool current = name == g_effect;
            if (current || hoverIn(item))
                rrect(dc, item.left, item.top, item.right - item.left,
                      item.bottom - item.top, 9,
                      current ? PURPLE2 : blend(CARD2, PURPLE, 0.10),
                      current ? blend(PURPLE2, PURPLE, 0.4) : CARD2);
            if (current) {
                line(dc, item.left + 12, item.top + 19, item.left + 17,
                     item.top + 24, GREEN, 3);
                line(dc, item.left + 17, item.top + 24, item.left + 26,
                     item.top + 12, GREEN, 3);
            }
            std::string label = effectLabel(name);
            if (name == "direct") label += " (per-LED)";
            if (name == "off") label += " (lights off)";
            drawTextRect(dc, label,
                         {item.left + 34, item.top + 9, item.right - 6,
                          item.top + 29},
                         14, current ? FW_BOLD : FW_NORMAL,
                         current ? TEXT : MUTED, false);
        }
    }
    if (g_profileOpen) {
        RECT panel = profilePanelRect();
        cardShadow(dc, panel.left, panel.top, panel.right - panel.left,
                   panel.bottom - panel.top, 14);
        rrect(dc, panel.left, panel.top, panel.right - panel.left,
              panel.bottom - panel.top, 14, RGB(19, 27, 49),
              blend(BORDER, PURPLE, 0.35));
        drawTextLine(dc, "Profiles", 826, 184, 17, FW_BOLD, TEXT);
        drawTextRect(dc, "Click a profile to load it. Loading never "
                         "turns lights off.",
                     {920, 188, 1228, 208}, 12, FW_NORMAL, MUTED, false);
        if (g_profileEdit) {
            RECT er = profileEditRect();
            rrect(dc, er.left, er.top, er.right - er.left,
                  er.bottom - er.top, 10, CARD2, PURPLE);
            std::string shown = g_profileEditText.empty()
                ? (g_profileEdit == 1 ? "New profile name"
                   : g_profileEdit == 3
                       ? "Name for the copy of this profile"
                       : "New name for this profile")
                : g_profileEditText + "|";
            drawTextRect(dc, shown, {er.left + 14, er.top + 10,
                                     er.right - 12, er.bottom - 6},
                         15, FW_NORMAL,
                         g_profileEditText.empty() ? MUTED : TEXT, false);
            drawTextRect(dc, "Type a name, press Enter to confirm, "
                             "Esc to cancel.",
                         {826, 268, 1228, 290}, 13, FW_NORMAL, MUTED,
                         false);
        } else {
            int shown = 0;
            for (const auto& info : g_profileList) {
                if (shown >= 5) break;
                RECT item = profileItemRect(shown++);
                bool current = info.name == g_activeProfile;
                if (current || hoverIn(item))
                    rrect(dc, item.left, item.top, item.right - item.left,
                          item.bottom - item.top, 9,
                          current ? PURPLE2 : blend(CARD2, PURPLE, 0.10),
                          current ? blend(PURPLE2, PURPLE, 0.4) : CARD2);
                drawTextRect(dc, info.name,
                             {item.left + 14, item.top + 9,
                              item.right - 150, item.top + 29},
                             15, current ? FW_BOLD : FW_NORMAL,
                             current ? TEXT : MUTED, false);
                std::string tags;
                if (info.isDefault) tags += "Default";
                if (info.recoveredFromBackup)
                    tags += tags.empty() ? "Recovered" : " - Recovered";
                if (!tags.empty()) {
                    int tw = textWidth(dc, tags, 12, FW_BOLD);
                    drawTextLine(dc, tags, item.right - 14 - tw,
                                 item.top + 11, 12, FW_BOLD, AMBER);
                }
            }
            if (g_profileList.empty())
                drawTextRect(dc, "No profiles yet. Press New to create "
                                 "one from the current look.",
                             {826, 224, 1228, 268}, 14, FW_NORMAL, MUTED,
                             true);
            if ((int)g_profileList.size() > 5)
                drawTextRect(dc, "+ " +
                                 std::to_string(g_profileList.size() - 5) +
                                 " more in the profiles folder",
                             {826, 464, 1228, 482}, 12, FW_NORMAL, MUTED,
                             false);
            if (!g_profileWarnings.empty())
                drawTextRect(dc, "Some profile files could not be read "
                                 "and were skipped. See Settings log.",
                             {826, 464, 1228, 482}, 12, FW_NORMAL, AMBER,
                             false);
        }
        if (!g_profileEdit && !g_profilePreview.empty())
            drawTextRect(dc, g_profilePreview, {826, 428, 1228, 462}, 12,
                         FW_NORMAL, MUTED, true);
        static const char* actions[PROFILE_ACTIONS] = {
            "Save", "New", "Rename", "Duplicate",
            "Delete", "Import", "Export", "Set as default"};
        for (int i = 0; i < PROFILE_ACTIONS; i++) {
            RECT ar = profileActionRect(i);
            bool danger = i == 4 && g_profileDeleteArmed;
            rrect(dc, ar.left, ar.top, ar.right - ar.left,
                  ar.bottom - ar.top, 9,
                  danger ? RGB(61, 24, 24)
                         : hoverIn(ar) ? blend(CARD2, PURPLE, 0.12) : CARD2,
                  danger ? REDC : BORDER);
            const char* label = danger ? "Confirm delete" : actions[i];
            int lw = textWidth(dc, label, 14, FW_BOLD);
            drawTextLine(dc, label, (ar.left + ar.right - lw) / 2,
                         ar.top + 9, 14, FW_BOLD,
                         danger ? REDC : TEXT);
        }
    }
}

void paintSettings(HDC dc) {
    drawTextLine(dc, "Settings", 246, 28, 30, FW_BOLD, TEXT);
    drawTextLine(dc,
                 "Everything is optional - nothing turns on by itself "
                 "after install.",
                 246, 66, 15, FW_NORMAL, MUTED);
    cardShadow(dc, 246, 100, 1006, 384, 14);
    rrect(dc, 246, 100, 1006, 384, 14, CARD, BORDER);
    static const char* rows[7] = {
        "Start with Windows", "Start minimized", "Minimize to tray",
        "Background mode", "Automatic detection",
        "Automatic profile loading", "Event-driven detection"};
    static const char* subs[7] = {
        "Open N/RGB automatically when Windows starts",
        "Open minimized instead of showing the window",
        "Minimizing hides N/RGB in the system tray",
        "Closing keeps N/RGB in the tray (needs Minimize to tray)",
        "Detect devices on start and when hardware changes",
        "Restore the active profile look on start (nothing is sent)",
        "React to device changes at once; Check again always works"};
    bool values[7] = {g_settings.startWithWindows,
                      g_settings.startMinimized,
                      g_settings.minimizeToTray,
                      g_settings.backgroundMode,
                      g_settings.automaticDetection,
                      g_settings.automaticProfileLoading,
                      g_settings.eventDriven};
    for (int i = 0; i < 7; i++) {
        int col = i < 4 ? 0 : 1;
        int row = i < 4 ? i : i - 4;
        int x = col == 0 ? 278 : 788;
        int y = 128 + row * 88;
        if (row) line(dc, x, y - 18, x + 424, y - 18, BORDER, 1);
        if (hoverIn({x - 12, y - 12, x + 436, y + 62}))
            rrect(dc, x - 12, y - 12, 448, 74, 12,
                  blend(CARD, PURPLE, 0.05), blend(CARD, PURPLE, 0.05));
        drawTextRect(dc, rows[i], {x, y, x + 352, y + 26}, 17, FW_BOLD,
                     TEXT, false);
        drawTextRect(dc, subs[i], {x, y + 28, x + 352, y + 66}, 13,
                     FW_NORMAL, MUTED, true);
        RECT tr = settingsToggleRect(i);
        toggleSwitch(dc, tr.left, tr.top, values[i], true,
                     "setting:" + std::to_string(i));
    }
    line(dc, 736, 124, 736, 460, BORDER, 1);
    drawTextRect(dc, g_settingsStatus, {246, 498, 1252, 542}, 14,
                 FW_NORMAL, MUTED, true);
    // Recent activity: the same entries written to nrgb.log.
    cardShadow(dc, 246, 552, 1006, 236, 14);
    rrect(dc, 246, 552, 1006, 236, 14, CARD, BORDER);
    drawTextLine(dc, "Recent activity", 278, 570, 18, FW_BOLD, TEXT);
    drawTextLine(dc, "Full log: nrgb.log beside the app", 278, 596, 12,
                 FW_NORMAL, MUTED);
    if (g_log.empty()) {
        drawTextLine(dc, "Nothing recorded yet.", 278, 632, 14,
                     FW_NORMAL, MUTED);
    } else {
        int shown = 0;
        for (int i = (int)g_log.size() - 1; i >= 0 && shown < 5; --i) {
            const LogEntry& e = g_log[i];
            int y = 626 + shown * 30;
            COLORREF c = e.level == "ERROR" ? REDC
                         : e.level == "WARN" ? AMBER : GREEN;
            drawTextLine(dc, e.time.substr(11), 278, y, 13, FW_NORMAL,
                         MUTED);
            drawTextLine(dc, e.level, 356, y, 12, FW_BOLD, c);
            drawTextRect(dc, e.message, {424, y, 1220, y + 20}, 13,
                         FW_NORMAL, TEXT, false);
            shown++;
        }
    }
}

void paintAbout(HDC dc) {
    cardShadow(dc, 246, 64, 1006, 724, 14);
    rrect(dc, 246, 64, 1006, 724, 14, CARD, BORDER);
    iconLogo(dc, 300, 140, 64);
    drawTextLine(dc, "N/RGB", 384, 146, 40, FW_BOLD, TEXT);
    drawTextLine(dc, "Universal RGB Ecosystem Controller", 386, 196, 18,
                 FW_NORMAL, MUTED);
    drawTextLine(dc,
                 "Currently works with ASUS motherboards only. Support "
                 "for other motherboards is coming soon.",
                 300, 222, 15, FW_BOLD, AMBER);
    drawTextLine(dc, "Version 0.14.0", 300, 262, 17, FW_NORMAL, MUTED);
    drawTextLine(dc, "Owner: Dawood Musa", 300, 306, 20, FW_BOLD, TEXT);
    drawTextLine(dc, "Copyright (C) 2026 Dawood Musa", 300, 342, 17,
                 FW_NORMAL, TEXT);
    drawTextLine(dc,
                 "Licensed under the GNU General Public License v3.0 "
                 "(GPL-3.0).",
                 300, 382, 16, FW_NORMAL, MUTED);
    drawTextLine(dc,
                 "Credit to Dawood Musa is required. Modified versions "
                 "must stay",
                 300, 410, 16, FW_NORMAL, MUTED);
    drawTextLine(dc, "open under GPL-3.0. See the LICENSE file. No warranty.",
                 300, 438, 16, FW_NORMAL, MUTED);
    const char* link = "github.com/dawoodmusa01/NRGB";
    drawTextLine(dc, link, 300, 486, 16, FW_NORMAL, PURPLE);
    int linkW = textWidth(dc, link, 16, FW_NORMAL);
    line(dc, 300, 508, 300 + linkW, 508, PURPLE, 1);
    drawTextLine(dc,
                 "Fully offline. No account, no telemetry, no advertisements.",
                 300, 534, 16, FW_NORMAL, MUTED);
    drawTextLine(dc,
                 "Motherboard safety comes first. Lighting effects are "
                 "not visually verified yet.",
                 300, 562, 16, FW_NORMAL, AMBER);
    drawTextLine(dc,
                 "Settings, profiles and the activity log are stored "
                 "beside the app.",
                 300, 596, 16, FW_NORMAL, MUTED);
    // Backend status, honest labels straight from the registry:
    // identification is not support, and only the verified ASUS
    // controller may receive a command today.
    {
        drawTextLine(dc, "Compatibility Center", 300, 620, 17, FW_BOLD,
                     TEXT);
        BackendCounts counts = backendCounts();
        std::string line1 =
            "Backends: " + std::to_string(counts.total) + " registered, " +
            std::to_string(counts.partiallySupported) +
            " partially supported, " +
            std::to_string(counts.detectedOnly) + " detected only, " +
            std::to_string(counts.unknown) + " unknown.";
        drawTextLine(dc, line1, 300, 648, 15, FW_NORMAL, MUTED);
        drawTextLine(dc,
                     "Identification is not support. 5V ARGB (3-pin) "
                     "and 12V RGB (4-pin) are never interchanged.",
                     300, 676, 15, FW_NORMAL, MUTED);
        drawTextLine(dc,
                     "No vendor SDK DLL is bundled. Full backend and "
                     "SDK status: docs/BACKENDS-AND-SDK.md",
                     300, 704, 15, FW_NORMAL, MUTED);
        drawTextLine(dc,
                     "Keyboard: Ctrl+1/2/3 pages, F5 check again, "
                     "Ctrl+Left/Right colour preset, arrows adjust, "
                     "Ctrl+Q quit.",
                     300, 736, 13, FW_NORMAL, MUTED);
    }
}

void paint(HDC dc) {
    // Rows are NOT rebuilt here: every state change that affects them
    // (selection, control active, halt/safe mode) already calls
    // rebuildRows() before invalidating, and probe results never
    // change after startup. Rebuilding the dashboard on every hover
    // repaint was pure allocation churn.
    fillRectC(dc, {0, 0, DW, DH}, BG);
    line(dc, SW, 0, SW, DH, BORDER, 1);
    iconLogo(dc, 24, 24, 36);
    drawTextLine(dc, "N", 72, 30, 22, FW_BOLD, TEXT);
    int brandX = 72 + textWidth(dc, "N", 22, FW_BOLD);
    drawTextLine(dc, "/", brandX, 30, 22, FW_BOLD, PURPLE);
    drawTextLine(dc, "RGB", brandX + textWidth(dc, "/", 22, FW_BOLD), 30,
                 22, FW_BOLD, TEXT);
    static const char* nav[3] = {"Home", "Settings", "About"};
    for (int i = 0; i < 3; i++) {
        int y = 96 + i * 52;
        if (g_page == i)
            rrect(dc, 14, y, SW - 28, 46, 10, PURPLE2, PURPLE2);
        else if (hoverIn({14, y, SW - 14, y + 46}))
            rrect(dc, 14, y, SW - 28, 46, 10, blend(SIDEBAR, TEXT, 0.03),
                  blend(SIDEBAR, TEXT, 0.03));
        COLORREF c = g_page == i ? TEXT : MUTED;
        COLORREF ic = g_page == i ? PURPLE : MUTED;
        if (i == 0) iconHome(dc, 44, y + 23, ic);
        else if (i == 1) iconGear(dc, 44, y + 23, ic);
        else iconInfo(dc, 44, y + 23, ic);
        drawTextLine(dc, nav[i], 72, y + 13, 16,
                     g_page == i ? FW_BOLD : FW_NORMAL, c);
    }
    rrect(dc, 14, DH - 104, SW - 28, 84, 12, BG, BORDER);
    ellipse(dc, 28, DH - 86, 8, 8, runningColor(), runningColor(), 1);
    drawTextLine(dc, appRunningWord(), 46, DH - 90, 14, FW_BOLD, TEXT);
    drawTextLine(dc, "Offline - No account", 28, DH - 64, 12, FW_NORMAL,
                 MUTED);
    drawTextLine(dc, "Version 0.14.0", 28, DH - 42, 12, FW_NORMAL, MUTED);
    if (g_page == 0) paintHome(dc);
    else if (g_page == 1) paintSettings(dc);
    else paintAbout(dc);
    paintTooltip(dc);
    if (!g_toast.empty()) {
        int w = std::min(560, textWidth(dc, g_toast, 14, FW_BOLD) + 56);
        int x = DW - 28 - w, y = DH - 76;
        cardShadow(dc, x, y, w, 48, 12);
        rrect(dc, x, y, w, 48, 12,
              g_toastError ? RGB(48, 22, 28) : RGB(20, 43, 41),
              g_toastError ? REDC : GREEN);
        ellipse(dc, x + 16, y + 19, 10, 10,
                g_toastError ? REDC : GREEN,
                g_toastError ? REDC : GREEN, 1);
        drawTextRect(dc, g_toast, {x + 36, y + 7, x + w - 14, y + 44},
                     14, FW_BOLD, TEXT, true);
    }
}

// ---- applying lighting through the safety gate ----
void updateTrayTooltip();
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

void toggleSelectAll() {
    rebuildRows();
    std::set<std::string> selectable;
    for (const auto& r : g_rows)
        if (r.toggleEnabled)
            selectable.insert(r.category == "motherboard" ? "onboard"
                                                          : r.key);
    if (selectable.empty()) {
        g_status = g_controllerPresent
                       ? "Nothing can be selected: the controller reply "
                         "could not be verified."
                       : "Nothing can be selected: the controller was "
                         "not detected.";
        invalidate();
        return;
    }
    bool allOn = true;
    for (const auto& key : selectable)
        if (!g_selectedChannels.count(key)) allOn = false;
    if (allOn) {
        std::set<std::string> prev = g_selectedChannels;
        std::set<std::string> appliedPrev;
        for (const auto& key : prev)
            if (g_appliedChannels.count(key)) appliedPrev.insert(key);
        g_selectedChannels.clear();
        if (!appliedPrev.empty() && core().selection.isActive(g_moboId) &&
            controllerUsable() && !halted() && !safeMode()) {
            if (restoreChannels(appliedPrev, "All devices deselected")) {
                g_controlActive = false;
                rebuildRows();
                invalidate();
            }
        } else {
            g_status =
                "All devices deselected. Nothing had been sent, so no "
                "restore was needed.";
            g_controlActive = false;
            rebuildRows();
            invalidate();
        }
        return;
    }
    g_selectedChannels = selectable;
    if (!g_effectsEnabled) {
        g_status =
            "All supported devices selected. Effects are paused, so "
            "nothing was sent yet.";
        rebuildRows();
        invalidate();
    } else {
        applyCurrent();
    }
}

// ---- profile actions (dropdown panel) ----
std::string profileErrorEnglish(const std::string& raw) {
    std::string e = lowerOf(raw);
    if (contains(e, "pehle se maujood"))
        return "A profile with that name already exists.";
    if (contains(e, "default profile delete"))
        return "The default profile cannot be deleted. Make another "
               "profile the default first.";
    if (contains(e, "nahi mila")) return "That profile was not found.";
    if (contains(e, "unknown effect"))
        return "This effect cannot be stored in a profile yet, so "
               "the profile was not saved. Choose another effect "
               "and try again.";
    if (contains(e, "naam") || contains(e, "character") ||
        contains(e, "lamba") || contains(e, "space"))
        return "That profile name is not valid. Use letters, "
               "numbers, spaces, - or _ (max 64 characters).";
    if (contains(e, "json") || contains(e, "parhi"))
        return "That file is not a valid N/RGB profile.";
    if (contains(e, "delete nahi"))
        return "The profile file could not be deleted.";
    return "The profile action failed. Check that the app folder "
           "is writable.";
}
void persistActiveProfile() {
    g_settings.activeProfile = g_activeProfile;
    std::string error;
    if (!saveSettings(error)) notifyError(error);
}
void profileFail(const std::string& raw) {
    g_status = profileErrorEnglish(raw);
    notifyError(g_status);
    refreshProfileList();
    invalidate();
}
void loadProfileByName(const std::string& name) {
    Profile profile;
    std::string error;
    bool recovered = false;
    if (!g_profileStore->load(name, profile, error, recovered)) {
        profileFail(error);
        return;
    }
    // Settings from the motherboard entry (or first entry).
    auto mainIt = profile.devices.find(g_moboId);
    if (mainIt == profile.devices.end() && !profile.devices.empty())
        mainIt = profile.devices.begin();
    if (mainIt != profile.devices.end()) {
        const EffectSettings& st = mainIt->second.settings;
        if (findAuraEffect(st.effect)) g_effect = st.effect;
        g_brightness = std::clamp(st.brightness, 0, 100);
        g_speed = std::clamp(st.speed, 0, 100);
        g_colorIsWhite =
            st.color.r == 255 && st.color.g == 255 && st.color.b == 255;
        if (!g_colorIsWhite) {
            double r = st.color.r / 255.0, g = st.color.g / 255.0,
                   b = st.color.b / 255.0;
            double mx = std::max({r, g, b}), mn = std::min({r, g, b});
            if (mx > mn) {
                double d = mx - mn, h;
                if (mx == r) h = std::fmod((g - b) / d, 6.0);
                else if (mx == g) h = (b - r) / d + 2;
                else h = (r - g) / d + 4;
                g_hue = h / 6.0;
                if (g_hue < 0) g_hue += 1;
            }
        }
    }
    // Selection: channel entries if present, else the motherboard
    // entry means "all selectable channels" (global sync intent).
    // Entries for devices that are not detected/selectable now are
    // skipped and counted, never commanded.
    rebuildRows();
    std::set<std::string> selectable;
    for (const auto& row : g_rows)
        if (row.toggleEnabled)
            selectable.insert(row.category == "motherboard" ? "onboard"
                                                            : row.key);
    bool hasChannelEntries = false;
    for (const auto& [id, entry] : profile.devices)
        if (id == "onboard" || id.rfind("argb", 0) == 0)
            hasChannelEntries = true;
    std::set<std::string> wanted;
    int skipped = 0;
    if (hasChannelEntries) {
        for (const auto& [id, entry] : profile.devices) {
            if (!entry.selected) continue;
            if (id == g_moboId) continue;
            if (selectable.count(id)) wanted.insert(id);
            else skipped++;
        }
    } else if (mainIt != profile.devices.end() && mainIt->second.selected) {
        wanted = selectable;
    }
    g_activeProfile = name;
    g_profileOpen = false;
    g_profileEdit = 0;
    g_profileDeleteArmed = false;
    persistActiveProfile();
    refreshProfileList();
    std::string note = "Profile \"" + name + "\" loaded";
    if (recovered) note += " (recovered from its backup)";
    note += ".";
    if (skipped)
        note += " " + std::to_string(skipped) +
                " saved selection(s) were skipped because that "
                "device is not detected or not selectable now.";
    addLog("INFO", note);
    if (wanted.empty()) {
        // Loading a profile with nothing ticked must not turn
        // lights off: deselect means restore, handled only when
        // the user unticks. Here we only change the ticks.
        g_selectedChannels.clear();
        g_status = note + " Nothing is ticked, so nothing was sent.";
        rebuildRows();
        invalidate();
        return;
    }
    g_selectedChannels = wanted;
    if (!g_effectsEnabled) {
        g_status = note + " Effects are paused, so nothing was sent yet.";
        rebuildRows();
        invalidate();
        return;
    }
    if (applyCurrent()) {
        g_status = note + " " + g_status;
        rebuildRows();
        invalidate();
    }
}
void saveActiveProfile() {
    std::string error;
    if (!g_profileStore->save(profileSnapshot(g_activeProfile), error)) {
        profileFail(error);
        return;
    }
    g_status = "Profile \"" + g_activeProfile + "\" saved.";
    addLog("INFO", g_status);
    showToast(g_status, false);
    refreshProfileList();
    invalidate();
}
void confirmProfileEdit() {
    std::string name = g_profileEditText;
    while (!name.empty() && name.back() == ' ') name.pop_back();
    size_t b = name.find_first_not_of(' ');
    name = b == std::string::npos ? "" : name.substr(b);
    std::string error;
    if (g_profileEdit == 1) {  // new profile from current look
        if (!g_profileStore->createFrom(name, profileSnapshot(name),
                                        error)) {
            profileFail(error);
            return;
        }
        g_activeProfile = name;
        persistActiveProfile();
        g_status = "Profile \"" + name + "\" created and saved.";
    } else if (g_profileEdit == 3) {  // duplicate active profile
        if (!g_profileStore->duplicate(g_activeProfile, name, error)) {
            profileFail(error);
            return;
        }
        g_status = "Profile \"" + g_activeProfile + "\" duplicated as \"" +
                   name + "\". The copy is in the profile list.";
    } else if (g_profileEdit == 2) {  // rename active
        std::string old = g_activeProfile;
        if (!g_profileStore->rename(old, name, error)) {
            profileFail(error);
            return;
        }
        g_activeProfile = name;
        persistActiveProfile();
        g_status = "Profile renamed to \"" + name + "\".";
    } else return;
    g_profileEdit = 0;
    g_profileEditText.clear();
    addLog("INFO", g_status);
    showToast(g_status, false);
    refreshProfileList();
    invalidate();
}
void deleteActiveProfile() {
    if (!g_profileDeleteArmed) {
        g_profileDeleteArmed = true;
        g_status = "Delete profile \"" + g_activeProfile +
                   "\"? Press Confirm delete again to permanently "
                   "delete it. This cannot be undone.";
        invalidate();
        return;
    }
    g_profileDeleteArmed = false;
    std::string error;
    std::string gone = g_activeProfile;
    if (!g_profileStore->remove(gone, error)) {
        profileFail(error);
        return;
    }
    std::string def = g_profileStore->defaultProfile();
    g_activeProfile = def.empty() ? "Default" : def;
    persistActiveProfile();
    g_status = "Profile \"" + gone + "\" deleted. Active profile: \"" +
               g_activeProfile + "\".";
    addLog("INFO", g_status);
    showToast(g_status, false);
    refreshProfileList();
    invalidate();
}
void setActiveAsDefault() {
    std::string error;
    if (!g_profileStore->setDefault(g_activeProfile, error)) {
        profileFail(error);
        return;
    }
    g_status = "\"" + g_activeProfile + "\" is now the default profile.";
    addLog("INFO", g_status);
    showToast(g_status, false);
    refreshProfileList();
    invalidate();
}
// File dialogs via comdlg32 loaded at runtime, so the EXE needs no
// extra link library beyond what CMake already links.
bool pickProfileFile(bool save, std::string& path) {
    struct Ofn {
        DWORD lStructSize; HWND hwndOwner; HINSTANCE hInstance;
        const char* lpstrFilter; char* lpstrCustomFilter;
        DWORD nMaxCustFilter; DWORD nFilterIndex; char* lpstrFile;
        DWORD nMaxFile; char* lpstrFileTitle; DWORD nMaxFileTitle;
        const char* lpstrInitialDir; const char* lpstrTitle;
        DWORD Flags; WORD nFileOffset; WORD nFileExtension;
        const char* lpstrDefExt; LPARAM lCustData;
        void* lpfnHook; const char* lpTemplateName;
        void* pvReserved; DWORD dwReserved; DWORD FlagsEx;
    };
    using Fn = BOOL(WINAPI*)(Ofn*);
    // System32 only: a comdlg32.dll planted beside the EXE or in the
    // working directory must never be loaded (DLL sideloading).
    HMODULE dll = LoadLibraryExA("comdlg32.dll", nullptr,
                                 LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!dll) return false;
    Fn fn = nullptr;
    FARPROC proc = GetProcAddress(
        dll, save ? "GetSaveFileNameA" : "GetOpenFileNameA");
    std::memcpy(&fn, &proc, sizeof(fn));
    if (!fn) { FreeLibrary(dll); return false; }
    char buf[1024] = {};
    if (save) {
        std::string suggested = g_activeProfile + ".json";
        lstrcpynA(buf, suggested.c_str(), sizeof(buf));
    }
    Ofn ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = g_hwnd;
    ofn.lpstrFilter = "N/RGB profile (*.json)\0*.json\0All files\0*.*\0";
    ofn.lpstrFile = buf;
    ofn.nMaxFile = sizeof(buf);
    ofn.lpstrTitle = save ? "Export profile" : "Import profile";
    ofn.Flags = 0x00000002 | 0x00000800 | (save ? 0x00000002 : 0x00001000);
    ofn.lpstrDefExt = "json";
    BOOL ok = fn(&ofn);
    FreeLibrary(dll);
    if (!ok) return false;  // user cancelled: not an error
    path = buf;
    return true;
}
void importProfileUi() {
    std::string path;
    if (!pickProfileFile(false, path)) return;
    std::string imported, error;
    if (!g_profileStore->importProfile(fs::path(path), false, imported,
                                       error)) {
        profileFail(error);
        return;
    }
    g_status = "Profile \"" + imported + "\" imported. Select it "
               "from the profile list to load it.";
    addLog("INFO", g_status);
    showToast(g_status, false);
    refreshProfileList();
    invalidate();
}
void exportProfileUi() {
    std::string path;
    if (!pickProfileFile(true, path)) return;
    std::string error;
    if (!g_profileStore->exportProfile(g_activeProfile, fs::path(path),
                                       error)) {
        profileFail(error);
        return;
    }
    g_status = "Profile \"" + g_activeProfile + "\" exported.";
    addLog("INFO", g_status);
    showToast(g_status, false);
    invalidate();
}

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

void changeLedCount(const std::string& key, const std::string& name,
                    int delta) {
    int next = std::clamp(ledCountFor(key) + delta, 1, 120);
    if (next == ledCountFor(key)) return;
    g_ledCounts[key] = next;
    core().aura->setHeaderLedCount(key, next);
    std::string error;
    bool saved = saveSettings(error);
    g_status = name + " LED count set to " + std::to_string(next) +
               (saved ? " and saved." : ". " + error);
    if (!saved) notifyError(g_status);
    else addLog("INFO", g_status);
    if (saved && g_effect != "direct")
        g_status += " It applies to the Direct effect.";
    rebuildRows();
    invalidate();
    if (g_effect == "direct" && g_selectedChannels.count(key) &&
        g_effectsEnabled)
        scheduleApply();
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
void pickColourPreset(int index) {
    std::string label;
    if (index < 0) {
        g_colorIsWhite = true;
        label = "White";
    } else {
        g_hue = COLOUR_PRESETS[index].hue;
        g_colorIsWhite = false;
        label = COLOUR_PRESETS[index].name;
    }
    RgbColor col = currentColor();
    char hex[16];
    std::snprintf(hex, sizeof(hex), "#%02X%02X%02X", col.r, col.g, col.b);
    if (!g_selectedChannels.empty() && g_effectsEnabled) {
        applyCurrent();
    } else {
        g_status = "Colour: " + label + " (" + hex + ")." +
                   (g_selectedChannels.empty()
                        ? " Tick a device to apply it to the selected "
                          "channels / devices."
                        : " Effects are paused, so nothing was sent.");
        rebuildRows();
        invalidate();
    }
}

// ---- hover tooltips (stage-1 UI) ----
// Short English hints for the custom-drawn controls. Painted in the
// design canvas so they scale with the window like everything else.
std::string tooltipForPoint(POINT p) {
    if (g_effectOpen || g_profileOpen) return "";
    for (int i = 0; i < 3; i++)
        if (inRect(p, {12, 128 + i * 68, SW - 12, 182 + i * 68}))
            return std::string("Open the ") +
                   (i == 0 ? "Home" : i == 1 ? "Settings" : "About") +
                   " page (Ctrl+" + std::to_string(i + 1) + ")";
    if (g_page != 0) return "";
    if (inRect(p, runningPillRect()))
        return appRunningWord() +
               " - N/RGB state. Effects pause from the tray menu.";
    if (inRect(p, profileBoxRect()))
        return "Profiles: preview, load, save, duplicate or delete "
               "the active profile.";
    if (inRect(p, checkAgainRect()))
        return "Check again (F5): re-detect devices. Read-only - "
               "nothing is sent.";
    if (inRect(p, selectAllRect()))
        return "Select all selectable channels / devices. "
               "Unsupported devices are never selected.";
    for (int i = 0; i < (int)g_rows.size(); i++) {
        const Row& row = g_rows[i];
        if (row.isHeader &&
            (inRect(p, expandRect(stepperMinusRect(i), 4)) ||
             inRect(p, expandRect(stepperPlusRect(i), 4)) ||
             inRect(p, {548, rowRect(i).top, 692, rowRect(i).bottom})))
            return "LED count (manual) for " + row.name +
                   ": set how many LEDs are connected (1-120). "
                   "Used by the Direct effect.";
        if (inRect(p, expandRect(rowToggleRect(i), 8)))
            return row.toggleEnabled
                       ? "Select " + row.name +
                             " - lighting applies to selected "
                             "channels / devices only."
                       : row.name +
                             " cannot be selected. No commands are "
                             "sent to it.";
    }
    if (inRect(p, effectRect()))
        return "Choose an effect for the selected channels / devices.";
    for (int i = 0; i < COLOUR_PRESET_COUNT; i++)
        if (inRect(p, expandRect(presetRect(i), 3))) {
            double savedHue = g_hue;
            bool savedWhite = g_colorIsWhite;
            g_hue = COLOUR_PRESETS[i].hue;
            g_colorIsWhite = false;
            RgbColor pc = currentColor();
            g_hue = savedHue;
            g_colorIsWhite = savedWhite;
            char hex[16];
            std::snprintf(hex, sizeof(hex), "#%02X%02X%02X", pc.r, pc.g,
                          pc.b);
            return std::string("Colour preset: ") +
                   COLOUR_PRESETS[i].name + " " + hex +
                   " (Ctrl+Left/Right cycles presets)";
        }
    if (inRect(p, whiteSwatchRect()))
        return "Colour preset: White #FFFFFF";
    if (inRect(p, colourBarRect()))
        return "Drag to pick a colour. HEX and RGB values show below.";
    if (inRect(p, sliderHitRect(1)))
        return "Brightness for the selected channels / devices "
               "(Up/Down arrows).";
    if (inRect(p, sliderHitRect(2)))
        return "Speed / Direct frame rate (Left/Right arrows). "
               "Firmware effects use the controller's own speed.";
    return "";
}
RECT tooltipRectFor(const std::string& text, POINT hover) {
    int w = std::min(360, (int)text.size() * 7 + 24);
    int h = (int)text.size() > 52 ? 44 : 28;
    int x = std::clamp((int)hover.x + 14, 8, DW - w - 8);
    int y = hover.y + 20;
    if (y + h > DH - 8) y = hover.y - h - 10;
    return {x, y, x + w, y + h};
}
void paintTooltip(HDC dc) {
    if (g_tooltipText.empty()) return;
    RECT r = g_tooltipRect;
    cardShadow(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, 9);
    rrect(dc, r.left, r.top, r.right - r.left, r.bottom - r.top, 9,
          RGB(24, 35, 59), RGB(58, 70, 103));
    drawTextRect(dc, g_tooltipText,
                 {r.left + 12, r.top + 6, r.right - 10, r.bottom - 4},
                 12, FW_NORMAL, TEXT, true);
}

// ---- window procedure ----
// Uniform view transform: the design canvas is scaled by one factor
// and centred, never stretched. Any leftover window space is plain
// background, so text and toggles keep their true proportions.
struct View { double scale; int ox, oy, w, h; };
View viewFor(RECT rc) {
    double scale = std::min((double)rc.right / DW, (double)rc.bottom / DH);
    if (scale <= 0) scale = 1;
    int w = (int)std::lround(DW * scale);
    int h = (int)std::lround(DH * scale);
    return {scale, (rc.right - w) / 2, (rc.bottom - h) / 2, w, h};
}
// ---- window sizing: big by default, auto-scale both ways ----
// Smallest client size (at 96 DPI): the UI scales down to this
// cleanly; below it text would get too small to read.
const int MIN_CLIENT_W = 880, MIN_CLIENT_H = 564;  // same ratio
UINT dpiForWindow(HWND h) {
    using GetDpiFn = UINT(WINAPI*)(HWND);
    if (HMODULE user32 = GetModuleHandleA("user32.dll")) {
        GetDpiFn getDpi = nullptr;
        FARPROC proc = GetProcAddress(user32, "GetDpiForWindow");
        static_assert(sizeof(getDpi) == sizeof(proc));
        std::memcpy(&getDpi, &proc, sizeof(getDpi));
        if (getDpi) {
            UINT dpi = getDpi(h);
            if (dpi >= 48 && dpi <= 480) return dpi;
        }
    }
    return 96;
}
// Frame (title bar + borders) size for a client size at this DPI.
SIZE frameDelta(UINT dpi) {
    RECT r{0, 0, DW, DH};
    using AdjustFn = BOOL(WINAPI*)(LPRECT, DWORD, BOOL, DWORD, UINT);
    bool ok = false;
    if (HMODULE user32 = GetModuleHandleA("user32.dll")) {
        AdjustFn adjust = nullptr;
        FARPROC proc = GetProcAddress(user32, "AdjustWindowRectExForDpi");
        static_assert(sizeof(adjust) == sizeof(proc));
        std::memcpy(&adjust, &proc, sizeof(adjust));
        if (adjust) ok = adjust(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi) != FALSE;
    }
    if (!ok) AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    return {(r.right - r.left) - DW, (r.bottom - r.top) - DH};
}
SIZE minWindowSize(HWND h) {
    UINT dpi = dpiForWindow(h);
    SIZE f = frameDelta(dpi);
    return {MIN_CLIENT_W * (int)dpi / 96 + f.cx,
            MIN_CLIENT_H * (int)dpi / 96 + f.cy};
}
// Default window: fill most of the work area (94% wide, 92% tall)
// while keeping the design ratio, so it opens like a full app on
// any screen instead of a small fixed-size box. Centred.
RECT defaultWindowRect() {
    RECT work{};
    if (!SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0))
        work = {0, 0, 1920, 1040};
    int workW = work.right - work.left;
    int workH = work.bottom - work.top;
    SIZE f = frameDelta(96);
    double scale = std::min(workW * 0.94 / (DW + f.cx),
                            workH * 0.92 / (DH + f.cy));
    if (scale <= 0) scale = 1;
    int winW = (int)std::lround(DW * scale) + f.cx;
    int winH = (int)std::lround(DH * scale) + f.cy;
    winW = std::min(winW, workW);
    winH = std::min(winH, workH);
    int x = work.left + (workW - winW) / 2;
    int y = work.top + (workH - winH) / 2;
    return {x, y, x + winW, y + winH};
}
POINT designPoint(HWND h, LPARAM l) {
    RECT rc;
    GetClientRect(h, &rc);
    View v = viewFor(rc);
    int x = (short)LOWORD(l), y = (short)HIWORD(l);
    return {(int)std::lround((x - v.ox) / v.scale),
            (int)std::lround((y - v.oy) / v.scale)};
}
bool isClickable(POINT p) {
    for (int i = 0; i < 3; i++)
        if (inRect(p, {12, 128 + i * 68, SW - 12, 182 + i * 68}))
            return true;
    if (g_page == 0) {
        if (g_effectOpen && inRect(p, effectPanelRect())) return true;
        if (inRect(p, profileBoxRect()) || inRect(p, checkAgainRect()))
            return true;
        if (g_profileOpen && inRect(p, profilePanelRect())) return true;
        if (inRect(p, selectAllRect()) || inRect(p, effectRect()) ||
            inRect(p, colourBarRect()) || inRect(p, whiteSwatchRect()) ||
            inRect(p, sliderHitRect(1)) || inRect(p, sliderHitRect(2)))
            return true;
        for (int i = 0; i < COLOUR_PRESET_COUNT; i++)
            if (inRect(p, expandRect(presetRect(i), 3))) return true;
        if (resetVisible() && inRect(p, resetButtonRect())) return true;
        for (int i = 0; i < (int)g_rows.size(); i++) {
            if (g_rows[i].toggleEnabled &&
                inRect(p, expandRect(rowToggleRect(i), 8)))
                return true;
            if (g_rows[i].isHeader && g_rows[i].toggleEnabled &&
                (inRect(p, stepperMinusRect(i)) ||
                 inRect(p, stepperPlusRect(i))))
                return true;
        }
    } else if (g_page == 1) {
        for (int i = 0; i < 7; i++)
            if (inRect(p, expandRect(settingsToggleRect(i), 8))) return true;
    } else if (inRect(p, aboutLinkRect())) {
        return true;
    }
    return false;
}
// Invalidate only a design-space rectangle (converted to client
// pixels) instead of the whole window. WM_PAINT clips its
// supersampled repaint to the update region, so a small rect means
// a small repaint. The 1px pad covers scale rounding at the edges.
void invalidateDesignRect(RECT r) {
    if (!g_hwnd) return;
    RECT rc;
    GetClientRect(g_hwnd, &rc);
    View v = viewFor(rc);
    RECT c{(LONG)std::floor(v.ox + r.left * v.scale) - 1,
           (LONG)std::floor(v.oy + r.top * v.scale) - 1,
           (LONG)std::ceil(v.ox + r.right * v.scale) + 1,
           (LONG)std::ceil(v.oy + r.bottom * v.scale) + 1};
    InvalidateRect(g_hwnd, &c, FALSE);
}

// Every design rect whose painted look depends on the hover point.
// If the set of hovered rects does not change, the picture cannot
// change either, so mouse movement inside one element (or over dead
// space) needs no repaint at all. Keep this list in step with the
// hoverIn() calls in the paint functions.
struct HoverHit {
    int id;
    RECT r;
};
std::vector<HoverHit> hoverHits(POINT p) {
    std::vector<HoverHit> hits;
    auto add = [&](int id, RECT r) {
        if (inRect(p, r)) hits.push_back({id, r});
    };
    for (int i = 0; i < 3; i++)
        add(100 + i, {12, 128 + i * 68, SW - 12, 182 + i * 68});
    if (g_page == 0) {
        add(200, selectAllRect());
        add(201, profileBoxRect());
        add(202, checkAgainRect());
        if (g_profileOpen) add(203, profilePanelRect());
        for (int i = 0; i < (int)g_rows.size(); i++)
            add(300 + i, rowRect(i));  // covers stepper + toggle hover
        add(400, effectRect());
        if (g_effectOpen) {
            int shown = 0;
            for (const auto& name : effectOrder()) {
                if (!findAuraEffect(name)) continue;
                add(500 + shown, effectItemRect(shown));
                shown++;
            }
        }
        if (resetVisible()) add(600, resetButtonRect());
        add(700, sliderHitRect(1));
        add(701, sliderHitRect(2));
        add(702, colourBarRect());
        add(703, whiteSwatchRect());
        add(704, runningPillRect());
        for (int i = 0; i < COLOUR_PRESET_COUNT; i++)
            add(710 + i, expandRect(presetRect(i), 3));
    } else if (g_page == 1) {
        for (int i = 0; i < 7; i++) {
            int col = i < 4 ? 0 : 1;
            int row = i < 4 ? i : i - 4;
            int x = col == 0 ? 266 : 776;
            int y = 116 + row * 88;
            add(800 + i, {x, y, x + 448, y + 74});  // covers toggle
        }
    }
    return hits;
}
// Repaint only the union of hover rects that gained/lost the pointer;
// nothing at all when the hovered set is unchanged.
void invalidateHoverChange(POINT oldP, POINT newP) {
    std::vector<HoverHit> before = hoverHits(oldP);
    std::vector<HoverHit> after = hoverHits(newP);
    auto sameIds = [](const std::vector<HoverHit>& a,
                      const std::vector<HoverHit>& b) {
        if (a.size() != b.size()) return false;
        for (size_t i = 0; i < a.size(); i++)
            if (a[i].id != b[i].id) return false;
        return true;
    };
    if (sameIds(before, after)) return;
    bool have = false;
    RECT dirty{};
    for (const auto& list : {before, after})
        for (const auto& hit : list) {
            RECT r = expandRect(hit.r, 3);
            if (!have) {
                dirty = r;
                have = true;
            } else {
                UnionRect(&dirty, &dirty, &r);
            }
        }
    if (have) invalidateDesignRect(dirty);
}

void setSliderFromPoint(int which, POINT p) {
    int pct = std::clamp((int)(p.x - 834) * 100 / 386, 0, 100);
    int& value = which == 1 ? g_brightness : g_speed;
    if (pct == value) return;  // drag within same percent: no change
    value = pct;
    // Slider + its value label; brightness also shows in the preview.
    invalidateDesignRect(which == 1 ? RECT{826, 396, 1228, 456}
                                    : RECT{826, 468, 1228, 528});
    if (which == 1) invalidateDesignRect({826, 526, 1228, 602});
    if (!g_selectedChannels.empty() && g_effectsEnabled) scheduleApply();
}
void setColourFromPoint(POINT p) {
    RECT bar = colourBarRect();
    double hue = std::clamp((double)(p.x - bar.left) /
                                std::max(1, (int)(bar.right - bar.left)),
                            0.0, 1.0);
    double oldHue = g_hue;
    bool wasWhite = g_colorIsWhite;
    RgbColor before = currentColor();
    g_hue = hue;
    g_colorIsWhite = false;
    RgbColor after = currentColor();
    if (!wasWhite && before.r == after.r && before.g == after.g &&
        before.b == after.b) {
        g_hue = oldHue;  // same sent colour: nothing visibly changed
        return;
    }
    // Colour bar + white swatch, and the selected-colour preview.
    invalidateDesignRect({826, 316, 1228, 392});
    invalidateDesignRect({826, 526, 1228, 602});
    if (!g_selectedChannels.empty() && g_effectsEnabled) scheduleApply();
}

LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (g_taskbarCreatedMsg && m == g_taskbarCreatedMsg) {
        trayAdd(h);  // Explorer restarted; put the icon back
        return 0;
    }
    switch (m) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        if (rc.right > 0 && rc.bottom > 0) {
            View v = viewFor(rc);
            // Supersample 2x, then downscale with HALFTONE: GDI shapes
            // have no anti-aliasing, this is what makes rounded
            // corners, icons and text look smooth instead of jagged.
            const int SS = 2;
            static HDC mem = nullptr;
            static HBITMAP bmp = nullptr;
            static int bmpW = 0, bmpH = 0;
            int needW = v.w * SS, needH = v.h * SS;
            if (!mem) mem = CreateCompatibleDC(dc);
            if (!bmp || bmpW != needW || bmpH != needH) {
                if (bmp) DeleteObject(bmp);
                bmp = CreateCompatibleBitmap(dc, needW, needH);
                bmpW = needW;
                bmpH = needH;
            }
            HGDIOBJ ob = SelectObject(mem, bmp);
            SetMapMode(mem, MM_ANISOTROPIC);
            SetWindowExtEx(mem, DW, DH, nullptr);
            SetViewportExtEx(mem, needW, needH, nullptr);
            // Repaint only the update region: clip the supersampled
            // canvas to the design rect it covers (padded for scale
            // rounding) and blit just that part. The 2:1 source/
            // destination ratio is exact, so pixels match a full
            // repaint. Hover/drag/animation invalidations are small
            // rects, so most repaints now rasterise a fraction of
            // the window instead of all of it.
            RECT viewRc{v.ox, v.oy, v.ox + v.w, v.oy + v.h};
            RECT dest{};
            bool inView = IntersectRect(&dest, &ps.rcPaint, &viewRc) != FALSE;
            if (inView) {
                int dl = std::max(
                    0, (int)std::floor((dest.left - v.ox) / v.scale) - 2);
                int dt = std::max(
                    0, (int)std::floor((dest.top - v.oy) / v.scale) - 2);
                int dr = std::min(
                    DW, (int)std::ceil((dest.right - v.ox) / v.scale) + 2);
                int db = std::min(
                    DH, (int)std::ceil((dest.bottom - v.oy) / v.scale) + 2);
                IntersectClipRect(mem, dl, dt, dr, db);
                paint(mem);
                SelectClipRgn(mem, nullptr);
            }
            // Update region only in the letterbox margin: background
            // fill below is the whole job, no canvas repaint needed.
            fillRectC(dc, ps.rcPaint, BG);
            if (inView) {
                SetStretchBltMode(dc, HALFTONE);
                SetBrushOrgEx(dc, 0, 0, nullptr);
                StretchBlt(dc, dest.left, dest.top, dest.right - dest.left,
                           dest.bottom - dest.top, mem,
                           (dest.left - v.ox) * SS, (dest.top - v.oy) * SS,
                           (dest.right - dest.left) * SS,
                           (dest.bottom - dest.top) * SS, SRCCOPY);
            }
            SelectObject(mem, ob);
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_SIZE:
        invalidate();
        return 0;
    case WM_ENTERSIZEMOVE:
        GetWindowRect(h, &g_sizingStart);
        g_sizing = true;
        return DefWindowProcA(h, m, w, l);
    case WM_EXITSIZEMOVE:
        g_sizing = false;
        return DefWindowProcA(h, m, w, l);
    case WM_SIZING: {
        // Auto-scale both ways: whichever edge/corner is dragged,
        // the other dimension follows so the client area always
        // keeps the design ratio. The UI therefore grows when the
        // window grows, shrinks when it shrinks, always fills the
        // window (no empty margins) and is never stretched.
        RECT* r = (RECT*)l;
        SIZE f = frameDelta(dpiForWindow(h));
        int clientW = std::max(1, (int)(r->right - r->left) - (int)f.cx);
        int clientH = std::max(1, (int)(r->bottom - r->top) - (int)f.cy);
        bool fromLeft = w == WMSZ_LEFT || w == WMSZ_TOPLEFT ||
                        w == WMSZ_BOTTOMLEFT;
        bool fromTop = w == WMSZ_TOP || w == WMSZ_TOPLEFT ||
                       w == WMSZ_TOPRIGHT;
        bool widthDriven = w == WMSZ_LEFT || w == WMSZ_RIGHT;
        bool heightDriven = w == WMSZ_TOP || w == WMSZ_BOTTOM;
        double scale;
        if (widthDriven)
            scale = (double)clientW / DW;
        else if (heightDriven)
            scale = (double)clientH / DH;
        else if (g_sizing) {
            // Corner: follow whichever dimension the user actually
            // moved most since the drag began. (max() here made a
            // corner drag unable to shrink the window at all.)
            double startW = std::max(1.0, (double)(g_sizingStart.right -
                                                   g_sizingStart.left - f.cx));
            double startH = std::max(1.0, (double)(g_sizingStart.bottom -
                                                   g_sizingStart.top - f.cy));
            double moveW = std::fabs(std::log(clientW / startW));
            double moveH = std::fabs(std::log(clientH / startH));
            scale = moveW >= moveH ? (double)clientW / DW
                                   : (double)clientH / DH;
        } else
            scale = std::min((double)clientW / DW, (double)clientH / DH);
        SIZE minWin = minWindowSize(h);
        double minScale = (double)(minWin.cx - f.cx) / DW;
        if (scale < minScale) scale = minScale;
        int winW = (int)std::lround(DW * scale) + f.cx;
        int winH = (int)std::lround(DH * scale) + f.cy;
        if (fromLeft) r->left = r->right - winW; else r->right = r->left + winW;
        if (fromTop) r->top = r->bottom - winH; else r->bottom = r->top + winH;
        return TRUE;
    }
    case WM_DPICHANGED: {
        // Moved to a display with different Windows scaling: take
        // Windows' suggested rectangle (same logical size at the
        // new DPI) so the UI stays the same physical size and
        // sharp, instead of shrinking or going blurry.
        RECT* suggested = (RECT*)l;
        if (suggested)
            SetWindowPos(h, nullptr, suggested->left, suggested->top,
                         suggested->right - suggested->left,
                         suggested->bottom - suggested->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
        invalidate();
        return 0;
    }
    case WM_GETMINMAXINFO: {
        auto* mm = (MINMAXINFO*)l;
        SIZE minWin = minWindowSize(h);
        mm->ptMinTrackSize = {minWin.cx, minWin.cy};
        return 0;
    }
    case WM_SETCURSOR:
        if (LOWORD(l) == HTCLIENT) {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(h, &pt);
            RECT rc;
            GetClientRect(h, &rc);
            View v = viewFor(rc);
            POINT p{(int)std::lround((pt.x - v.ox) / v.scale),
                    (int)std::lround((pt.y - v.oy) / v.scale)};
            SetCursor(LoadCursorA(nullptr,
                                  isClickable(p) ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        return DefWindowProcA(h, m, w, l);
    case WM_LBUTTONDOWN: {
        POINT p = designPoint(h, l);
        rebuildRows();
        for (int i = 0; i < 3; i++)
            if (inRect(p, {12, 128 + i * 68, SW - 12, 182 + i * 68})) {
                g_page = i;
                g_effectOpen = false;
                g_profileOpen = false;
                g_profileEdit = 0;
                invalidate();
                return 0;
            }
        if (g_page == 0) {
            if (inRect(p, profileBoxRect())) {
                g_profileOpen = !g_profileOpen;
                g_effectOpen = false;
                g_profileDeleteArmed = false;
                if (g_profileOpen) refreshProfileList();
                invalidate();
                return 0;
            }
            if (g_profileOpen) {
                if (!g_profileEdit) {
                    int shown = 0;
                    for (const auto& info : g_profileList) {
                        if (shown >= 5) break;
                        if (inRect(p, profileItemRect(shown++))) {
                            loadProfileByName(info.name);
                            return 0;
                        }
                    }
                }
                for (int i = 0; i < PROFILE_ACTIONS; i++) {
                    if (!inRect(p, profileActionRect(i))) continue;
                    if (i != 4) g_profileDeleteArmed = false;
                    if (i == 0) saveActiveProfile();
                    else if (i == 1) {
                        g_profileEdit = 1;
                        g_profileEditText.clear();
                        invalidate();
                    } else if (i == 2) {
                        g_profileEdit = 2;
                        g_profileEditText = g_activeProfile;
                        invalidate();
                    } else if (i == 3) {
                        g_profileEdit = 3;
                        g_profileEditText = g_activeProfile + " copy";
                        invalidate();
                    } else if (i == 4) deleteActiveProfile();
                    else if (i == 5) importProfileUi();
                    else if (i == 6) exportProfileUi();
                    else setActiveAsDefault();
                    return 0;
                }
                if (!inRect(p, profilePanelRect())) {
                    g_profileOpen = false;
                    g_profileEdit = 0;
                    invalidate();
                    return 0;
                }
                return 0;  // clicks inside the panel stay in the panel
            }
            if (inRect(p, checkAgainRect())) {
                checkAgain();
                return 0;
            }
            if (resetVisible() && inRect(p, resetButtonRect())) {
                resetControl();
                return 0;
            }
            if (inRect(p, selectAllRect())) {
                toggleSelectAll();
                return 0;
            }
            for (int i = 0; i < (int)g_rows.size(); i++) {
                const Row row = g_rows[i];
                if (row.isHeader && row.toggleEnabled) {
                    if (inRect(p, stepperMinusRect(i)) ||
                        inRect(p, stepperPlusRect(i))) {
                        g_stepperKey = row.key;
                        g_stepperDir =
                            inRect(p, stepperMinusRect(i)) ? -1 : 1;
                        changeLedCount(row.key, row.name, g_stepperDir);
                        SetCapture(h);
                        SetTimer(h, TIMER_STEPPER, 400, nullptr);
                        return 0;
                    }
                }
                if (row.toggleEnabled &&
                    inRect(p, expandRect(rowToggleRect(i), 8))) {
                    toggleChannel(row);
                    return 0;
                }
            }
            if (g_effectOpen) {
                int shown = 0;
                for (const auto& name : effectOrder()) {
                    if (!findAuraEffect(name)) continue;
                    if (inRect(p, effectItemRect(shown++))) {
                        pickEffect(name);
                        return 0;
                    }
                }
                if (!inRect(p, effectRect())) {
                    g_effectOpen = false;  // click outside closes it
                    invalidate();
                    return 0;
                }
            }
            if (inRect(p, effectRect())) {
                g_effectOpen = !g_effectOpen;
                invalidate();
                return 0;
            }
            for (int i = 0; i < COLOUR_PRESET_COUNT; i++)
                if (inRect(p, expandRect(presetRect(i), 3))) {
                    pickColourPreset(i);
                    return 0;
                }
            if (inRect(p, whiteSwatchRect())) {
                pickColourPreset(-1);
                return 0;
            }
            if (inRect(p, colourBarRect())) {
                g_drag = 3;
                SetCapture(h);
                setColourFromPoint(p);
                return 0;
            }
            for (int s = 1; s <= 2; s++)
                if (inRect(p, sliderHitRect(s))) {
                    g_drag = s;
                    SetCapture(h);
                    setSliderFromPoint(s, p);
                    return 0;
                }
        } else if (g_page == 1) {
            for (int i = 0; i < 7; i++)
                if (inRect(p, expandRect(settingsToggleRect(i), 8))) {
                    toggleSetting(i);
                    return 0;
                }
        } else if (inRect(p, aboutLinkRect())) {
            ShellExecuteA(h, "open", "https://github.com/dawoodmusa01/NRGB",
                          nullptr, nullptr, SW_SHOWNORMAL);
            return 0;
        }
        return 0;
    }
    case WM_MOUSEMOVE: {
        POINT p = designPoint(h, l);
        if (!g_trackingMouse) {
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, h, 0};
            TrackMouseEvent(&tme);
            g_trackingMouse = true;
        }
        POINT oldHover = g_hover;
        g_hover = p;
        if (!g_drag) {
            std::string tip = tooltipForPoint(p);
            RECT tipRect = tip.empty() ? RECT{0, 0, 0, 0}
                                       : tooltipRectFor(tip, p);
            bool movedFar =
                std::abs(tipRect.left - g_tooltipRect.left) > 24 ||
                std::abs(tipRect.top - g_tooltipRect.top) > 24;
            if (tip != g_tooltipText || (!tip.empty() && movedFar)) {
                RECT oldRect = g_tooltipRect;
                g_tooltipText = tip;
                g_tooltipRect = tipRect;
                if (oldRect.right > oldRect.left)
                    invalidateDesignRect(expandRect(oldRect, 12));
                if (!tip.empty())
                    invalidateDesignRect(expandRect(tipRect, 12));
            }
        }
        if (g_drag == 1 || g_drag == 2) {
            setSliderFromPoint(g_drag, p);
        } else if (g_drag == 3) {
            setColourFromPoint(p);
        } else {
            // Repaint only when the hovered element set changes, and
            // only those elements' rects (see invalidateHoverChange).
            invalidateHoverChange(oldHover, p);
        }
        return 0;
    }
    case WM_MOUSELEAVE: {
        g_trackingMouse = false;
        POINT oldHover = g_hover;
        g_hover = {-1000, -1000};
        if (!g_tooltipText.empty()) {
            invalidateDesignRect(expandRect(g_tooltipRect, 12));
            g_tooltipText.clear();
            g_tooltipRect = {0, 0, 0, 0};
        }
        invalidateHoverChange(oldHover, g_hover);
        return 0;
    }
    case WM_CHAR:
        if (g_profileOpen && g_profileEdit) {
            if (w == VK_BACK) {
                if (!g_profileEditText.empty())
                    g_profileEditText.pop_back();
            } else if (w == VK_RETURN) {
                confirmProfileEdit();
                return 0;
            } else if (w >= 32 && w < 127 &&
                       g_profileEditText.size() < 64) {
                g_profileEditText += (char)w;
            }
            invalidate();
            return 0;
        }
        return DefWindowProcA(h, m, w, l);
    case WM_KEYDOWN: {
        if (w == VK_ESCAPE && (g_effectOpen || g_profileOpen)) {
            g_effectOpen = false;
            if (g_profileEdit) g_profileEdit = 0;
            else g_profileOpen = false;
            invalidate();
            return 0;
        }
        // Keyboard access (Phase 4): the custom-drawn UI has no native
        // tab stops, so the main actions get explicit shortcuts.
        // Ctrl+1/2/3 switch page, F5 runs Check Again (read-only
        // detection; it never sends a colour and never auto-resumes
        // control), Ctrl+Q closes through the normal WM_CLOSE path so
        // background-mode/tray rules still apply. Shortcuts are inert
        // while a profile name is being typed.
        if (!g_profileEdit) {
            const bool ctrl =
                (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            if (ctrl && w >= '1' && w <= '3') {
                g_page = (int)(w - '1');
                g_effectOpen = false;
                g_profileOpen = false;
                invalidate();
                return 0;
            }
            if (w == VK_F5 && !g_checking && !g_quitting) {
                checkAgain();
                return 0;
            }
            if (ctrl && w == 'Q') {
                PostMessageA(h, WM_CLOSE, 0, 0);
                return 0;
            }
            // New in v0.11 UI merge: Ctrl+Left/Right cycles the
            // colour preset swatches; plain arrows adjust
            // brightness (Up/Down) and speed (Left/Right) by 5.
            // Same apply path as dragging the sliders.
            if (g_page == 0 && ctrl &&
                (w == VK_LEFT || w == VK_RIGHT)) {
                int current = -1;
                if (!g_colorIsWhite)
                    for (int i = 0; i < COLOUR_PRESET_COUNT; i++)
                        if (std::fabs(g_hue - COLOUR_PRESETS[i].hue) <
                            0.01)
                            current = i;
                int next = current < 0
                               ? (w == VK_RIGHT ? 0
                                                : COLOUR_PRESET_COUNT - 1)
                               : (current +
                                  (w == VK_RIGHT ? 1 : -1) +
                                  COLOUR_PRESET_COUNT) %
                                     COLOUR_PRESET_COUNT;
                pickColourPreset(next);
                return 0;
            }
            if (g_page == 0 && !ctrl &&
                (w == VK_UP || w == VK_DOWN || w == VK_LEFT ||
                 w == VK_RIGHT)) {
                if (w == VK_UP || w == VK_DOWN)
                    g_brightness = std::clamp(
                        g_brightness + (w == VK_UP ? 5 : -5), 0, 100);
                else
                    g_speed = std::clamp(
                        g_speed + (w == VK_RIGHT ? 5 : -5), 0, 100);
                invalidate();
                if (!g_selectedChannels.empty() && g_effectsEnabled)
                    scheduleApply();
                return 0;
            }
        }
        return DefWindowProcA(h, m, w, l);
    }
    case WM_MOUSEWHEEL: {
        if (g_page == 0 && maxRowScroll() > 0) {
            int delta = GET_WHEEL_DELTA_WPARAM(w);
            g_rowScroll = std::clamp(g_rowScroll - delta / 2, 0,
                                     maxRowScroll());
            invalidateDesignRect({246, 176, 786, 788});
            return 0;
        }
        return DefWindowProcA(h, m, w, l);
    }
    case WM_DEVICECHANGE:
        // Event-driven detection: hardware arrived/left, ek hi
        // re-check. Burst coalesce hota hai (adaptive policy):
        // pehla event 250 ms settle, events aate rahen to bhi
        // deadline pehle event se 2 s se aage nahi jaati, scan
        // hamesha ke liye talta nahi. Manual Check again aur
        // safety gates par koi asar nahi. Musalsal scanning nahi hai.
        if (g_settings.automaticDetection && g_settings.eventDriven &&
            !g_quitting) {
            int delay = g_pollPolicy.onDeviceEvent(
                (int64_t)GetTickCount64(), 250, 2000);
            SetTimer(h, TIMER_DEVICE, (UINT)std::max(1, delay), nullptr);
        }
        return TRUE;
    case WM_LBUTTONUP:
        if (g_stepperDir != 0) {
            g_stepperDir = 0;
            g_stepperKey.clear();
            KillTimer(h, TIMER_STEPPER);
            ReleaseCapture();
        }
        if (g_drag) {
            g_drag = 0;
            ReleaseCapture();
            if (g_applyDirty) {
                cancelPendingApply();
                applyCurrent();
            }
        }
        return 0;
    case WM_TIMER:
        if (w == TIMER_APPLY) {
            KillTimer(h, TIMER_APPLY);
            g_applyTimerRunning = false;
            if (g_applyDirty) {
                g_applyDirty = false;
                applyCurrent();
            }
        } else if (w == TIMER_TOAST) {
            KillTimer(h, TIMER_TOAST);
            g_toast.clear();
            invalidate();
        } else if (w == TIMER_DEVICE) {
            KillTimer(h, TIMER_DEVICE);
            g_pollPolicy.onDeviceCheckDone();
            if (IsWindowVisible(h) && !g_checking && !g_quitting)
                checkAgain();
        } else if (w == TIMER_STEPPER && g_stepperDir != 0) {
            for (const auto& row : g_rows)
                if (row.key == g_stepperKey) {
                    changeLedCount(row.key, row.name, g_stepperDir);
                    break;
                }
            SetTimer(h, TIMER_STEPPER, 70, nullptr);  // hold to repeat
        } else if (w == TIMER_ANIM) {
            // Ease every toggle knob toward its target; stop when all
            // have arrived so the app idles at zero CPU again. Rows
            // are already current (mutators rebuild them), and only
            // the toggles that actually moved this tick repaint.
            std::map<std::string, bool> targets;
            std::map<std::string, RECT> toggleRects;
            for (int i = 0; i < (int)g_rows.size(); i++) {
                targets["row:" + g_rows[i].key] = g_rows[i].toggleOn;
                toggleRects["row:" + g_rows[i].key] =
                    expandRect(rowToggleRect(i), 6);
            }
            bool settingValues[7] = {g_settings.startWithWindows,
                                     g_settings.startMinimized,
                                     g_settings.minimizeToTray,
                                     g_settings.backgroundMode,
                                     g_settings.automaticDetection,
                                     g_settings.automaticProfileLoading,
                                     g_settings.eventDriven};
            for (int i = 0; i < 7; i++) {
                targets["setting:" + std::to_string(i)] = settingValues[i];
                toggleRects["setting:" + std::to_string(i)] =
                    expandRect(settingsToggleRect(i), 6);
            }
            bool busy = false;
            for (auto& [key, pos] : g_toggleAnim) {
                auto it = targets.find(key);
                if (it == targets.end()) continue;
                double target = it->second ? 1.0 : 0.0;
                if (std::fabs(pos - target) > 0.001) {
                    pos += (target - pos) * 0.38;
                    if (std::fabs(pos - target) < 0.02) pos = target;
                    else busy = true;
                    invalidateDesignRect(toggleRects[key]);
                }
            }
            if (!busy) {
                KillTimer(h, TIMER_ANIM);
                g_animTimerRunning = false;
            }
        }
        return 0;
    case WM_TRAY:
        if (l == WM_LBUTTONDBLCLK) {
            showMainWindow(h);
        } else if (l == WM_RBUTTONUP || l == WM_CONTEXTMENU) {
            trayMenu(h);
        }
        return 0;
    case WM_SYSCOMMAND:
        if ((w & 0xFFF0) == SC_MINIMIZE &&
            onMinimize(g_settings, g_trayAvailable) ==
                TrayWindowAction::HideToTray) {
            ShowWindow(h, SW_HIDE);
            return 0;
        }
        return DefWindowProcA(h, m, w, l);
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
        // Cancellation: saare timers band, pending apply cancel,
        // device burst saaf. Band hotay waqt koi scan/apply nahi
        // chalega; logger WinMain mein drain ho kar band hota hai.
        g_quitting = true;
        cancelPendingApply();
        g_pollPolicy.onDeviceCheckDone();
        KillTimer(h, TIMER_APPLY);
        KillTimer(h, TIMER_STEPPER);
        KillTimer(h, TIMER_ANIM);
        KillTimer(h, TIMER_TOAST);
        KillTimer(h, TIMER_DEVICE);
        g_animTimerRunning = false;
        trayRemove();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(h, m, w, l);
}

}  // namespace

int WINAPI WinMain(HINSTANCE hi, HINSTANCE, LPSTR cmdLine, int show) {
    // DLL search hardening for the whole process: only the app
    // directory and System32 are searched, never the current
    // directory or PATH (DLL sideloading protection).
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_APPLICATION_DIR |
                             LOAD_LIBRARY_SEARCH_SYSTEM32);
    // Per-monitor DPI awareness where available, so the window is
    // sharp instead of bitmap-stretched on scaled displays.
    using SetDpiContextFn = BOOL(WINAPI*)(HANDLE);
    if (HMODULE user32 = GetModuleHandleA("user32.dll")) {
        SetDpiContextFn setContext = nullptr;
        FARPROC proc = GetProcAddress(user32,
                                      "SetProcessDpiAwarenessContext");
        static_assert(sizeof(setContext) == sizeof(proc));
        std::memcpy(&setContext, &proc, sizeof(setContext));
        if (!setContext ||
            !setContext(reinterpret_cast<HANDLE>(-4)))  // per-monitor v2
            SetProcessDPIAware();
    } else {
        SetProcessDPIAware();
    }
    // One instance only: two copies writing to the same controller
    // would fight each other. A second launch just opens the first.
    g_singleInstanceMutex =
        CreateMutexA(nullptr, FALSE, "Local\\NRGBSingleInstance");
    if (g_singleInstanceMutex &&
        GetLastError() == ERROR_ALREADY_EXISTS) {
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

    // Core (aur us ka async logger) settings se pehle, taake shuru
    // ki warnings bhi nrgb.log mein jayen. Database/scan initCore
    // mein hi hota hai.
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
    // Registry is only re-applied when the user has saved a choice
    // before. On first run (defaults) an installer's Start-with-
    // Windows tick is left exactly as it is, and nothing is added.
    if (!g_settingsUsedDefaults) {
        std::string error;
        if (!applyStartWithWindowsPlan(
                planStartWithWindows(g_settings, g_exePath), error)) {
            g_settingsStatus =
                "Start with Windows could not be applied in the Windows "
                "registry. Open Settings and tick it again to retry.";
        }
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
    // Open large and centred: most of the work area at the design
    // ratio, so it looks like a full app on any screen. The user
    // can drag it smaller or bigger; the UI auto-scales with it.
    RECT want = defaultWindowRect();
    HWND h = CreateWindowA("NRGBWindow", "N/RGB", WS_OVERLAPPEDWINDOW,
                           want.left, want.top, want.right - want.left,
                           want.bottom - want.top, nullptr, nullptr, hi,
                           nullptr);
    if (!h) return 1;
    g_hwnd = h;
    trayAdd(h);
    switch (onStartup(g_settings, minimizedFlag, g_trayAvailable)) {
        case TrayWindowAction::HideToTray:
            ShowWindow(h, SW_HIDE);
            break;
        case TrayWindowAction::MinimizeNormal:
            ShowWindow(h, SW_SHOWMINIMIZED);
            break;
        default:
            ShowWindow(h, show == SW_HIDE ? SW_SHOWNORMAL : show);
            break;
    }
    UpdateWindow(h);
    MSG msg;
    while (GetMessageA(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    core().drivers.shutdown();
    core().logger.shutdown(true);  // queued lines likh kar band
    if (g_singleInstanceMutex) CloseHandle(g_singleInstanceMutex);
    return (int)msg.wParam;
}
