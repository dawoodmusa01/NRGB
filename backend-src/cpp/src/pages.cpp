#include "urgb/pages.hpp"
#include <algorithm>
#include <cctype>

namespace urgb {

const std::vector<PageDescriptor>& pageDescriptors() {
    static const std::vector<PageDescriptor> pages = {
        {PageId::Dashboard, "Dashboard", "Home"},
        {PageId::Devices, "Devices", "Home"},
        {PageId::Lighting, "Lighting", "Home"},
        {PageId::Effects, "Effects", "Home"},
        {PageId::Profiles, "Profiles", "Settings"},
        {PageId::Compatibility, "Compatibility", "Settings"},
        {PageId::Settings, "Settings", "Settings"},
        {PageId::Logs, "Logs", "Settings"},
    };
    return pages;
}

DashboardPage buildDashboardPage(const NrgbDashboard& dash) {
    DashboardPage page;
    page.appName = dash.appName;  // "N/RGB"
    page.sidebar = dash.sidebar;  // Home / Settings / About, layout wala
    page.systemStatus = dash.systemStatus;
    page.systemStatusSub = dash.systemStatusSub;
    page.running = dash.running;
    page.detectedCount = dash.totalCount;
    page.selectedCount = dash.selectedCount;
    page.activeProfile = dash.activeProfile;
    page.currentEffect = dash.currentEffect;
    page.quickBrightness = std::clamp(dash.brightness, 0, 100);
    page.headersStateText = dash.headersStateText;
    for (const auto& row : dash.devices) {
        if (row.rgbOn) ++page.activeCount;  // sirf asal CONTROL ACTIVE
        if (row.safeMode) ++page.safeModeCount;
        if (row.state == DeviceUiState::Unsupported) ++page.unsupportedCount;
        if (row.category == "argb-header") ++page.detectedHeaderCount;
    }
    return page;
}

DevicesPage buildDevicesPage(const NrgbDashboard& dash) {
    DevicesPage page;
    page.rows = dash.devices;
    page.headersStateText = dash.headersStateText;
    page.selectedCount = dash.selectedCount;
    page.totalCount = dash.totalCount;
    return page;
}

LightingPage buildLightingPage(const NrgbDashboard& dash) {
    LightingPage page;
    page.effects = dash.effects;
    page.currentEffect = dash.currentEffect;
    page.color = dash.color;
    page.brightness = std::clamp(dash.brightness, 0, 100);
    page.speed = std::clamp(dash.speed, 0, 100);
    page.selectedCount = dash.selectedCount;
    page.canApply = dash.selectedCount > 0;
    return page;
}

namespace {
std::string displayEffectName(const std::string& name) {
    std::string out;
    bool capNext = true;
    for (char c : name) {
        if (c == '-' || c == '_') {
            out += ' ';
            capNext = true;
        } else if (capNext) {
            out += (char)std::toupper((unsigned char)c);
            capNext = false;
        } else {
            out += c;
        }
    }
    return out;
}
} // namespace

EffectsPage buildEffectsPage(const std::string& currentEffect,
                             const std::vector<DeviceRecord>& devices) {
    EffectsPage page;
    page.currentEffect = currentEffect;
    for (const auto& name : effectCatalogue()) {
        EffectRow row;
        row.name = name;
        row.displayName = displayEffectName(name);
        row.isCurrent = name == currentEffect;
        for (const auto& device : devices) {
            if (!device.present) continue;
            if (std::find(device.effects.begin(), device.effects.end(), name) !=
                device.effects.end())
                ++row.supportedDeviceCount;
        }
        page.effects.push_back(std::move(row));
    }
    return page;
}

ProfilesPage buildProfilesPage(const ProfileStore& store,
                               const std::string& activeProfile) {
    ProfilesPage page;
    page.activeProfile = activeProfile;
    page.defaultProfile = store.defaultProfile();
    store.list(page.profiles, page.warnings, activeProfile);
    return page;
}

CompatibilityPage buildCompatibilityPage(const SelectionManager& selection) {
    CompatibilityPage page;
    for (const auto& view : selection.views()) {
        // Screen par sirf asal detect hue devices; RAM scope se bahar
        // hai aur unknown hardware extra bila wajah nahi dikhta.
        if (!view.present || view.category == "ram" ||
            view.status == CompatibilityStatus::UnknownHardware)
            continue;
        CompatibilityRow row;
        row.displayName = genericDisplayName(view.category);  // model naam kabhi nahi
        row.category = view.category;
        row.statusText = toString(view.status);
        row.stateText = toString(view.state);
        row.present = view.present;
        row.selectable = view.selectable;
        row.reason = view.reason;
        if (mayReceiveCommands(view.status)) ++page.supportedCount;
        else ++page.unsupportedCount;
        page.rows.push_back(std::move(row));
    }
    return page;
}

BackendStatusPage buildBackendStatusPage() {
    BackendStatusPage page;
    page.counts = backendCounts();
    for (const auto& b : backendRegistry()) {
        if (b.ramOutOfScope) continue;  // RAM screen par kabhi nahi
        BackendStatusRow row;
        row.brand = b.brand;
        row.ecosystem = b.ecosystem;
        row.category = b.categories.empty() ? "other" : b.categories[0];
        row.labelText = toString(b.label);
        row.protocolText = toString(b.protocol);
        row.sdkText = b.sdk.bundled
                          ? b.sdk.sdkName + " (bundled)"
                          : (b.sdk.officialSdkExists
                                 ? b.sdk.sdkName +
                                       " exists; not bundled "
                                       "(licence gate)"
                                 : "No official SDK verified; "
                                   "nothing bundled");
        row.mayCommand = b.maySendHardwareCommand();
        row.hardwareVerified = b.implementation.hardwareVerified;
        row.note = b.note;
        page.rows.push_back(std::move(row));
    }
    // Group by category, then brand, so the page reads as sections.
    std::stable_sort(page.rows.begin(), page.rows.end(),
                     [](const BackendStatusRow& a,
                        const BackendStatusRow& b) {
                         if (a.category != b.category)
                             return a.category < b.category;
                         return a.brand < b.brand;
                     });
    return page;
}

SettingsPage buildSettingsPage(const AppSettings& settings) {
    AppSettings s = settings;
    normalizeAppSettings(s);
    SettingsPage page;
    auto toggle = [&](const char* key, const char* label, bool value,
                      const char* note) {
        SettingRow row;
        row.key = key;
        row.label = label;
        row.kind = SettingKind::Toggle;
        row.boolValue = value;
        row.note = note;
        page.rows.push_back(std::move(row));
    };
    toggle("startWithWindows", "Start with Windows", s.startWithWindows,
           "Open N/RGB automatically when Windows starts");
    toggle("minimizeToTray", "Minimize to tray", s.minimizeToTray,
           "Minimizing hides the window in the system tray");
    toggle("startMinimized", "Start minimized", s.startMinimized,
           "Open minimized in the system tray on startup");
    toggle("automaticDetection", "Automatic detection", s.automaticDetection,
           "Detect connected devices automatically");
    toggle("automaticProfileLoading", "Automatic profile loading",
           s.automaticProfileLoading, "Load the saved profile automatically");
    toggle("backgroundMode", "Background mode", s.backgroundMode,
           "Closing the window keeps N/RGB in the tray. Exit from the tray menu.");
    toggle("eventDriven", "Event-driven detection", s.eventDriven,
           "Use hot-plug events first; polling only as a fallback");
    {
        SettingRow row;
        row.key = "logLevel";
        row.label = "Logging level";
        row.kind = SettingKind::Choice;
        row.textValue = s.logLevel;
        row.options = {"debug", "info", "warning", "error"};
        page.rows.push_back(std::move(row));
    }
    {
        SettingRow row;
        row.key = "pollingIntervalMs";
        row.label = "Polling interval (ms)";
        row.kind = SettingKind::Number;
        row.intValue = s.pollingIntervalMs;
        row.minValue = kMinPollingIntervalMs;
        row.maxValue = kMaxPollingIntervalMs;
        row.note = "Never goes below the safe minimum";
        page.rows.push_back(std::move(row));
    }
    {
        SettingRow row;
        row.key = "animationFpsCap";
        row.label = "Animation FPS Cap";
        row.kind = SettingKind::Number;
        row.intValue = s.animationFpsCap;
        row.minValue = kMinAnimationFps;
        row.maxValue = kMaxAnimationFps;
        page.rows.push_back(std::move(row));
    }
    return page;
}

bool applySettingRow(AppSettings& settings, const SettingRow& row,
                     std::string& error) {
    AppSettings next = settings;
    const std::string& k = row.key;
    if (k == "startWithWindows") next.startWithWindows = row.boolValue;
    else if (k == "minimizeToTray") next.minimizeToTray = row.boolValue;
    else if (k == "startMinimized") next.startMinimized = row.boolValue;
    else if (k == "automaticDetection") next.automaticDetection = row.boolValue;
    else if (k == "automaticProfileLoading")
        next.automaticProfileLoading = row.boolValue;
    else if (k == "backgroundMode") next.backgroundMode = row.boolValue;
    else if (k == "eventDriven") next.eventDriven = row.boolValue;
    else if (k == "logLevel") {
        LogLevel level;
        if (!parseLogLevel(row.textValue, level)) {
            error = "unknown log level: " + row.textValue;
            return false;
        }
        next.logLevel = toString(level);
    } else if (k == "pollingIntervalMs") {
        if (row.intValue < kMinPollingIntervalMs ||
            row.intValue > kMaxPollingIntervalMs) {
            error = "polling interval hadd se bahar hai";
            return false;
        }
        next.pollingIntervalMs = row.intValue;
    } else if (k == "animationFpsCap") {
        if (row.intValue < kMinAnimationFps || row.intValue > kMaxAnimationFps) {
            error = "animation FPS cap hadd se bahar hai";
            return false;
        }
        next.animationFpsCap = row.intValue;
    } else {
        error = "unknown setting: " + k;
        return false;
    }
    normalizeAppSettings(next);
    settings = next;
    return true;
}

LogsPage buildLogsPage(const std::vector<std::string>& lines, int maxRows) {
    LogsPage page;
    page.totalLines = (int)lines.size();
    int cap = std::max(0, maxRows);
    size_t start = lines.size() > (size_t)cap ? lines.size() - (size_t)cap : 0;
    for (size_t i = start; i < lines.size(); ++i) {
        const std::string& line = lines[i];
        LogRow row;
        // Logger ki shakl: "2026-12-12 11:43:01 [INFO] [module] message"
        size_t levelOpen = line.find(" [");
        size_t levelClose =
            levelOpen == std::string::npos ? std::string::npos
                                           : line.find(']', levelOpen);
        size_t moduleOpen =
            levelClose == std::string::npos ? std::string::npos
                                            : line.find(" [", levelClose);
        size_t moduleClose =
            moduleOpen == std::string::npos ? std::string::npos
                                            : line.find(']', moduleOpen);
        if (levelOpen != std::string::npos && levelClose != std::string::npos &&
            moduleOpen != std::string::npos && moduleClose != std::string::npos) {
            row.timestamp = line.substr(0, levelOpen);
            row.level = line.substr(levelOpen + 2, levelClose - levelOpen - 2);
            row.module = line.substr(moduleOpen + 2, moduleClose - moduleOpen - 2);
            size_t msgStart = moduleClose + 1;
            if (msgStart < line.size() && line[msgStart] == ' ') ++msgStart;
            row.message = line.substr(msgStart);
        } else {
            row.level = "INFO";
            row.message = line;
        }
        page.rows.push_back(std::move(row));
    }
    return page;
}

} // namespace urgb
