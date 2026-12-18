#include "urgb/ui_model.hpp"

namespace urgb {

std::string genericDisplayName(const std::string& category) {
    if (category == "motherboard") return "Motherboard";
    if (category == "mouse") return "Mouse";
    if (category == "ram") return "RAM";
    if (category == "keyboard") return "Keyboard";
    if (category == "gpu") return "Graphics Card";
    if (category == "fan") return "Fans";
    if (category == "headset") return "Headset";
    if (category == "mousepad") return "Mousepad";
    if (category == "strip") return "LED Strip";
    if (category == "aio") return "AIO";
    if (category == "speaker") return "Speakers";
    if (category == "usb-controller") return "USB RGB Controller";
    if (category == "argb-header") return "ARGB Header";
    return "Device";
}

namespace {
// Dawood ka order: screen par sirf asal detect hue devices. Jo detect
// na ho wo bilkul na aaye — khaali jagah ya band tick bhi nahi. RAM
// scope se bahar hai, detect ho tab bhi screen par nahi aayegi jab tak
// Dawood khud na kahe. Unknown hardware bhi extra bila wajah nahi dikhta.
bool visibleOnScreen(const DeviceSelectionView& v) {
    return v.present && v.category != "ram" &&
           v.status != CompatibilityStatus::UnknownHardware;
}
} // namespace

UiModel buildUiModel(const SelectionManager& selection,
                     const std::vector<BoardLightingChannel>& boardLightingChannels,
                     bool headersDetected) {
    UiModel model;
    for (const auto& v : selection.views()) {
        if (!visibleOnScreen(v)) continue;
        UiDeviceCard card;
        card.key = v.deviceId;
        card.displayName = genericDisplayName(v.category);
        card.category = v.category;
        card.statusText = toString(v.status);
        card.present = v.present;
        card.desiredOn = v.desired == SelectionState::On;
        card.active = v.active;
        card.selectable = v.selectable;
        card.reason = v.reason;
        if (v.category == "motherboard") {
            for (const auto& ch : boardLightingChannels) {
                // Headers detect na hon to header zone bilkul nahi;
                // onboard motherboard zone asal detect par hi hai.
                if (!headersDetected && ch.key.rfind("argb", 0) == 0) continue;
                card.zones.push_back({ch.key, ch.label, ch.note, ch.detectStatus});
            }
        }
        model.cards.push_back(std::move(card));
    }
    bool motherboardShown = false;
    for (const auto& card : model.cards)
        if (card.category == "motherboard") motherboardShown = true;
    if (headersDetected && motherboardShown) {
        int count = 0;
        for (const auto& ch : boardLightingChannels)
            if (ch.key.rfind("argb", 0) == 0) ++count;
        model.detectedHeaderCount = count;
    } else if (!headersDetected) {
        model.detectedHeaderCount = 0;
        model.headersStateText = "ARGB headers could not be detected";
    }
    return model;
}

namespace {
std::string subtitleFor(const DeviceSelectionView& v) {
    if (v.category == "motherboard") return "Onboard RGB";
    if (v.category == "keyboard" || v.category == "mouse" ||
        v.category == "mousepad" || v.category == "headset" ||
        v.category == "speaker" || v.category == "usb-controller")
        return "USB";
    if (v.category == "gpu") return "PCIe";
    if (v.category == "fan") return "ARGB";
    if (v.category == "aio") return "Pump";
    if (v.category == "strip") return "LED Strip";
    return "";
}
} // namespace

NrgbDashboard buildNrgbDashboard(const SelectionManager& selection,
                                 const std::vector<BoardLightingChannel>& boardLightingChannels,
                                 bool headersDetected,
                                 const std::set<std::string>& selectedChannels,
                                 const std::string& activeProfile,
                                 const EffectSettings& settings) {
    NrgbDashboard dash;
    dash.activeProfile = activeProfile;
    dash.currentEffect = settings.effect;
    dash.color = settings.color;
    dash.brightness = settings.brightness;
    dash.speed = settings.speed;
    dash.effects = {"rainbow", "static", "breathing", "wave", "spectrum-cycle",
                    "flashing", "chase", "music", "off"};

    bool anySafeMode = false, anyConflict = false;
    for (const auto& v : selection.views()) {
        // Sirf asal detected devices: Motherboard, Mouse agar detect ho,
        // Keyboard agar detect ho. Jo detect na ho wo row hi nahi banti.
        // RAM Dawood ne scope se bahar kar di hai — screen par bilkul
        // nahi, jab tak wo khud na kahe.
        if (!visibleOnScreen(v)) continue;
        NrgbDeviceRow row;
        row.key = v.deviceId;
        row.displayName = genericDisplayName(v.category);
        row.subtitle = subtitleFor(v);
        row.category = v.category;
        row.state = v.state;
        // Keyboard unsupported ho to saaf UNSUPPORTED, mouse ka write
        // test baaki ho to DETECTED ONLY — jhoota RGB ON kabhi nahi.
        row.statusText =
            (v.status == CompatibilityStatus::Unsupported ||
             v.status == CompatibilityStatus::DetectedOnly)
                ? toString(v.status)
                : toString(v.state);
        row.toggleOn = v.desired == SelectionState::On;
        row.toggleEnabled = v.selectable || row.toggleOn;
        row.rgbOn = v.state == DeviceUiState::ControlActive;  // sachhai: sirf asal control
        row.note = v.reason;
        if (v.safeMode.active) {
            anySafeMode = true;
            row.safeMode = true;
            row.toggleOn = false;
            row.toggleEnabled = false;  // safe mode mein controls disable
            row.rgbOn = false;
            row.safeModeTitle = !v.safeMode.title.empty()
                                    ? v.safeMode.title
                                    : v.safeMode.unknownOwnership
                                          ? "SAFE MODE — UNKNOWN OWNERSHIP"
                                          : "SAFE MODE — MSI CONFLICT";
            row.safeModeControl = "N/RGB control: Released";
            // Galti wale safe mode mein issue ki saaf wajah dikhegi.
            row.safeModeHardware = v.safeMode.title.empty()
                                       ? "Hardware status: Ownership conflict"
                                       : "Issue: " + v.safeMode.reason;
            row.safeModeRestoration =
                std::string("RGB restoration: ") + toString(v.safeMode.restoration);
            row.safeModeAction = v.safeMode.title.empty() ? "Check Again"
                                                          : "Reset manually";
        }
        if (v.state == DeviceUiState::ConflictDetected) anyConflict = true;
        dash.devices.push_back(row);

        // ARGB headers: utne hi jitne detect hue, har ek alag row/tick.
        if (v.category == "motherboard" && headersDetected) {
            for (const auto& ch : boardLightingChannels) {
                if (ch.key.rfind("argb", 0) != 0) continue;
                NrgbDeviceRow h;
                h.key = ch.key;
                h.displayName = ch.label;  // "ARGB Header 1"...
                h.subtitle = "ARGB";
                h.category = "argb-header";
                h.state = v.state;
                h.statusText = toString(v.state);
                h.toggleOn = row.toggleOn && selectedChannels.count(ch.key) != 0;
                h.toggleEnabled = row.toggleEnabled && !row.safeMode;
                h.rgbOn = row.rgbOn && h.toggleOn;
                h.note = ch.detectStatus;  // honest: occupancy cannot be detected
                dash.devices.push_back(h);
            }
        }
    }
    if (!headersDetected) dash.headersStateText = "ARGB headers could not be detected";

    dash.totalCount = (int)dash.devices.size();
    dash.selectedCount = 0;
    for (const auto& r : dash.devices)
        if (r.toggleOn) ++dash.selectedCount;

    if (selection.controlHalted()) {
        dash.systemStatus = "CONTROL STOPPED";
        dash.systemStatusSub =
            "Motherboard protection: an error was detected and all control "
            "has stopped. Check the issue, then reset manually.";
    } else if (anySafeMode) {
        dash.systemStatus = "SAFE MODE";
        dash.systemStatusSub = "One device is paused. Other devices keep working.";
    } else if (anyConflict) {
        dash.systemStatus = "CONFLICT DETECTED";
        dash.systemStatusSub = "One device is controlled by vendor software.";
    } else if (dash.totalCount == 0) {
        dash.systemStatus = "No devices detected";
        dash.systemStatusSub = "Connect a supported device to get started.";
    } else {
        dash.systemStatus = "All Systems OK";
        dash.systemStatusSub = "Controller detected. Lighting is not verified yet.";
    }
    return dash;
}

} // namespace urgb
