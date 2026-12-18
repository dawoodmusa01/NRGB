#pragma once
#include "urgb/board_lighting_driver.hpp"
#include "urgb/selection.hpp"
#include <set>
#include <string>
#include <vector>

namespace urgb {

// Layout-ready UI view-model (Stage 3). Dawood apna layout bhejne wala hai;
// ye model layout se alag hai taake us ka layout aane par sirf presentation
// badle, selection/hardware logic na chhede.
//
// Dawood ki hidayat:
// - UI mein specific model naam kabhi nahi. Sirf generic naam:
//   "Motherboard", "Mouse", "Keyboard", "ARGB Header 1"...
//   Asal model naam sirf database/logs ke andar rehte hain.
// - Screen par sirf asal detect hue devices: jo detect na ho wo bilkul
//   na aaye, khaali jagah ya band tick bhi nahi. RAM scope se bahar hai,
//   screen par nahi dikhti jab tak Dawood khud na kahe.
// - ARGB headers utne hi jitne asal mein detect hon. Detect na hon to
//   ek bhi header card nahi, sirf saaf halat wali line.
std::string genericDisplayName(const std::string& category);

struct UiZoneCard {
    std::string key;           // "onboard", "argb1", ...
    std::string displayName;   // "Motherboard", "ARGB Header 1"
    std::string note;          // "test baaki"
    std::string detectStatus;  // "laga hua hai" / "detect nahi ho saka"
};

struct UiDeviceCard {
    std::string key;           // device id (andar ka, UI par naam nahi)
    std::string displayName;   // generic naam hi UI par jayega
    std::string category;
    std::string statusText;    // compatibility status
    bool present = false;
    bool desiredOn = false;    // tick ki halat, saaf ON/OFF
    bool active = false;
    bool selectable = false;
    std::string reason;        // selectable na ho to wajah (generic alfaz)
    std::vector<UiZoneCard> zones;
};

struct UiModel {
    std::vector<UiDeviceCard> cards;
    // Headers detect na hon to ye line UI dikhayegi; detect hon to khaali.
    std::string headersStateText;
    int detectedHeaderCount = 0;
};

// boardLightingChannels BoardLightingDriver::channels() se aate hain (detect shuda ginati).
// headersDetected = probe.discovered.
UiModel buildUiModel(const SelectionManager& selection,
                     const std::vector<BoardLightingChannel>& boardLightingChannels,
                     bool headersDetected);

// --- N/RGB minimal dashboard (Dawood ka approved layout, photo wala) ---
// Sidebar Home/Settings/About, top status bar, left Devices, right
// Lighting Control. Is se zyada koi element nahi: no charts, analytics,
// decorative cards, news ya cloud. Naam har jagah N/RGB hai.
struct NrgbDeviceRow {
    std::string key;           // device id ya header key (andar ka)
    std::string displayName;   // "Motherboard", "Keyboard", "Mouse"...
    std::string subtitle;      // "ARGB Header", "USB"...
    std::string category;
    DeviceUiState state = DeviceUiState::Detected;
    std::string statusText;    // blueprint state ka text
    bool toggleOn = false;
    bool toggleEnabled = false;
    bool rgbOn = false;        // sirf asal CONTROL ACTIVE par true
    std::string note;          // wajah / test baaki / safe mode tafseel
    // Safe mode panel (sirf safe mode par bhara hota hai)
    bool safeMode = false;
    std::string safeModeTitle;        // "SAFE MODE — MSI CONFLICT"
    std::string safeModeControl;      // "N/RGB control: Released"
    std::string safeModeHardware;     // "Hardware status: Ownership conflict"
    std::string safeModeRestoration;  // "RGB restoration: Confirmed/..."
    std::string safeModeAction;       // "Check Again"
};

struct NrgbDashboard {
    std::string appName = "N/RGB";
    std::vector<std::string> sidebar = {"Home", "Settings", "About"};
    std::string systemStatus;       // "All Systems OK" / "SAFE MODE" ...
    std::string systemStatusSub;    // "RGB Controller Ready" ...
    bool running = true;
    int selectedCount = 0;
    int totalCount = 0;
    std::string activeProfile = "Default";
    std::vector<NrgbDeviceRow> devices;  // sirf asal detected devices
    std::string headersStateText;        // headers detect na hon to saaf line
    // Right panel — Lighting Control
    std::vector<std::string> effects;
    std::string currentEffect = "rainbow";
    RgbColor color{};
    int brightness = 100;
    int speed = 50;
};

// selectedChannels BoardLightingDriver ke tick wale channels hain; header rows
// utni hi banti hain jitne headers asal mein detect hue hon.
NrgbDashboard buildNrgbDashboard(const SelectionManager& selection,
                                 const std::vector<BoardLightingChannel>& boardLightingChannels,
                                 bool headersDetected,
                                 const std::set<std::string>& selectedChannels,
                                 const std::string& activeProfile,
                                 const EffectSettings& settings);

} // namespace urgb
