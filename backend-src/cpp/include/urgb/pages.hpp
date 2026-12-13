#pragma once
#include "urgb/app_settings.hpp"
#include "urgb/backend_registry.hpp"
#include "urgb/effects.hpp"
#include "urgb/profiles.hpp"
#include "urgb/ui_model.hpp"
#include <string>
#include <vector>

namespace urgb {

// Stage 6 — Pages view-model.
//
// Photo wala layout barqarar hai: sidebar Home / Settings / About, top
// status, left Devices toggles, right Lighting Control. Ye page models
// us layout ko badalte nahi; ye sirf compact data hain jo Qt UI unhi
// jagahon par dikha sakti hai (Dashboard/Devices/Lighting/Effects Home
// par, Profiles/Compatibility/Settings/Logs Settings ke andar, About
// waisa hi). Koi naya sidebar item, chart ya decorative card nahi.
//
// Sachhai ke usool yahan bhi wahi hain: naam N/RGB, device naam saada
// generic (model naam kabhi nahi), ARGB headers utne hi jitne detect
// hon, RGB ON sirf asal CONTROL ACTIVE par.

enum class PageId {
    Dashboard,
    Devices,
    Lighting,
    Effects,
    Profiles,
    Compatibility,
    Settings,
    Logs
};

struct PageDescriptor {
    PageId id = PageId::Dashboard;
    std::string title;           // "Dashboard", "Devices", ...
    std::string sidebarSection;  // "Home" ya "Settings" (layout wala)
};

// Saaray pages aur woh kis sidebar section ke andar aate hain.
const std::vector<PageDescriptor>& pageDescriptors();

// --- Dashboard (Home, top status + ginati) ------------------------------
struct DashboardPage {
    std::string appName = "N/RGB";
    std::vector<std::string> sidebar = {"Home", "Settings", "About"};
    std::string systemStatus;
    std::string systemStatusSub;
    bool running = true;
    int detectedCount = 0;    // asal detected device rows (headers samet)
    int selectedCount = 0;    // tick ON wale
    int activeCount = 0;      // asal CONTROL ACTIVE wale
    int safeModeCount = 0;
    int unsupportedCount = 0;
    int detectedHeaderCount = 0;  // sirf detect shuda headers
    std::string headersStateText; // detect na hon to saaf line
    std::string activeProfile = "Default";
    std::string currentEffect = "rainbow";
    int quickBrightness = 100;    // top se fori brightness (0..100)
};

DashboardPage buildDashboardPage(const NrgbDashboard& dashboard);

// --- Devices (Home, left card) ------------------------------------------
struct DevicesPage {
    std::vector<NrgbDeviceRow> rows;  // sirf asal detected, generic naam
    std::string headersStateText;
    int selectedCount = 0;
    int totalCount = 0;
    bool empty() const { return rows.empty(); }
};

DevicesPage buildDevicesPage(const NrgbDashboard& dashboard);

// --- Lighting (Home, right card) ----------------------------------------
struct LightingPage {
    std::vector<std::string> effects;
    std::string currentEffect = "rainbow";
    RgbColor color{};
    int brightness = 100;
    int speed = 50;
    int selectedCount = 0;
    // Apply tabhi mumkin jab kam az kam ek device selected ho; warna UI
    // controls dikha sakti hai lekin hardware write ka dawa nahi.
    bool canApply = false;
};

LightingPage buildLightingPage(const NrgbDashboard& dashboard);

// --- Effects -------------------------------------------------------------
struct EffectRow {
    std::string name;          // "rainbow"
    std::string displayName;   // "Rainbow"
    bool isCurrent = false;
    // Kitne detected devices ke verified record mein ye effect hai.
    // 0 ka matlab hai kisi par verified nahi — UI ye sach dikhaye.
    int supportedDeviceCount = 0;
};

struct EffectsPage {
    std::vector<EffectRow> effects;
    std::string currentEffect;
};

// devices sirf ginati ke liye hain; model naam page par kabhi nahi aata.
EffectsPage buildEffectsPage(const std::string& currentEffect,
                             const std::vector<DeviceRecord>& devices);

// --- Profiles -------------------------------------------------------------
struct ProfilesPage {
    std::vector<ProfileInfo> profiles;
    std::string activeProfile;
    std::string defaultProfile;
    std::vector<std::string> warnings;  // corrupt profiles ki wajah
};

ProfilesPage buildProfilesPage(const ProfileStore& store,
                               const std::string& activeProfile);

// --- Compatibility ---------------------------------------------------------
struct CompatibilityRow {
    std::string displayName;   // generic naam hi, model naam kabhi nahi
    std::string category;
    std::string statusText;    // "FULLY SUPPORTED" / "UNSUPPORTED" ...
    std::string stateText;     // blueprint state ("SAFE MODE" waghera)
    bool present = false;
    bool selectable = false;
    std::string reason;        // selectable na ho to wajah
};

struct CompatibilityPage {
    std::vector<CompatibilityRow> rows;
    int supportedCount = 0;
    int unsupportedCount = 0;
};

CompatibilityPage buildCompatibilityPage(const SelectionManager& selection);

// --- Backend status (Compatibility page, Phase 3) ---------------------
// One honest row per modular backend, grouped for display by category
// and brand. RAM never appears. The label is the registry label
// verbatim: identification is never dressed up as support, and the
// voltage legend keeps 5V ARGB and 12V RGB visibly separate.
struct BackendStatusRow {
    std::string brand;
    std::string ecosystem;
    std::string category;      // first category, for grouping
    std::string labelText;     // SUPPORTED / DETECTED ONLY / UNKNOWN...
    std::string protocolText;
    std::string sdkText;       // "No SDK bundled" / SDK name + gate state
    bool mayCommand = false;
    bool hardwareVerified = false;
    std::string note;
};
struct BackendStatusPage {
    std::vector<BackendStatusRow> rows;  // RAM excluded, always
    BackendCounts counts;
    std::string voltageLegend =
        "5V ARGB (3-pin, addressable) and 12V RGB (4-pin, analog) "
        "are different interfaces and are never interchanged.";
    std::string honestyNote =
        "Identification is not support: only a verified-protocol "
        "SUPPORTED / PARTIALLY SUPPORTED backend may receive a "
        "hardware command.";
};
BackendStatusPage buildBackendStatusPage();

// --- Settings ---------------------------------------------------------------
enum class SettingKind { Toggle, Choice, Number };

struct SettingRow {
    std::string key;        // "startWithWindows" waghera (andar ka)
    std::string label;      // UI par dikhne wala saada naam
    SettingKind kind = SettingKind::Toggle;
    bool boolValue = false;
    int intValue = 0;
    std::string textValue;
    std::vector<std::string> options;  // Choice ke liye
    int minValue = 0;                  // Number ke liye
    int maxValue = 0;
    std::string note;                  // chhoti wazahat, jhoota dawa nahi
};

struct SettingsPage {
    std::vector<SettingRow> rows;
    // Reset button ka label; asal reset AppSettingsManager::reset karta hai.
    std::string resetLabel = "Reset Settings";
};

SettingsPage buildSettingsPage(const AppSettings& settings);

// Setting row ki tabdeeli wapas AppSettings par lagao. Unknown key ya
// hadd se bahar value par false (settings normalize bhi ho jati hai).
bool applySettingRow(AppSettings& settings, const SettingRow& row,
                     std::string& error);

// --- Logs -------------------------------------------------------------------
struct LogRow {
    std::string timestamp;  // "2026-12-12 11:43:01" ya khaali
    std::string level;      // DEBUG / INFO / WARN / ERROR
    std::string module;
    std::string message;
};

struct LogsPage {
    std::vector<LogRow> rows;  // purani se nayi, capped tail
    int totalLines = 0;        // cap se pehle kul lines
};

// Logger ki lines ("2026-12-12 11:43:01 [INFO] [module] message") parse
// karo; jo line is shakl mein na ho woh message ke tor par rehti hai.
// maxRows se zyada hon to sirf aakhri maxRows (tail) rehti hain.
LogsPage buildLogsPage(const std::vector<std::string>& lines, int maxRows = 200);

} // namespace urgb
