#include "urgb/tray.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace urgb {

const char* trayStateColorHex(TrayState state) {
    switch (state) {
        case TrayState::Running: return "#2ee66b";   // hara: chal raha hai
        case TrayState::SafeMode: return "#ff9f2e";  // narangi: ruka/safe mode
        case TrayState::Stopped: return "#ff4d4d";   // surkh: band
    }
    return "#9aa3c7";
}

std::string trayTooltip(TrayState state, bool effectsEnabled) {
    std::string tip = "N/RGB — ";
    switch (state) {
        case TrayState::Running:
            tip += effectsEnabled ? "chal raha hai" : "chal raha hai, effects band";
            break;
        case TrayState::SafeMode: tip += "SAFE MODE, control ruka hua hai"; break;
        case TrayState::Stopped: tip += "band hai"; break;
    }
    return tip;
}

std::vector<TrayMenuItem> trayMenu(bool effectsEnabled) {
    return {
        {"open", "Open N/RGB", false, false},
        {"effects", "Effects", true, effectsEnabled},
        {"exit", "Exit", false, false},
    };
}

TrayWindowAction onMinimize(const AppSettings& settings, bool trayAvailable) {
    // Minimize = tray mein chhupa do, taskbar se gayab, app halki chalti rahe.
    if (settings.minimizeToTray && trayAvailable)
        return TrayWindowAction::HideToTray;
    return TrayWindowAction::MinimizeNormal;
}

TrayWindowAction onClose(const AppSettings& settings, bool trayAvailable) {
    // Background mode mein X dabane par bhi tray mein rehti hai;
    // asal band sirf tray menu ke Exit se hota hai.
    if (settings.backgroundMode && settings.minimizeToTray && trayAvailable)
        return TrayWindowAction::HideToTray;
    return TrayWindowAction::QuitApp;
}

TrayWindowAction onTrayDoubleClick() { return TrayWindowAction::ShowWindow; }
TrayWindowAction onTrayOpen() { return TrayWindowAction::ShowWindow; }

TrayWindowAction onStartup(const AppSettings& settings, bool minimizedFlag,
                           bool trayAvailable) {
    bool minimized = minimizedFlag || settings.startMinimized;
    if (!minimized) return TrayWindowAction::ShowWindow;
    if (settings.minimizeToTray && trayAvailable)
        return TrayWindowAction::HideToTray;
    return TrayWindowAction::MinimizeNormal;
}

ResourcePolicy trayResourcePolicy(const AppSettings& settings) {
    // Window chhupa hai: animation timer band, polling sust (10s fallback).
    return resourcePolicy(settings, /*windowVisible=*/false,
                          /*animationActive=*/false);
}

bool applyStartWithWindowsPlan(const StartWithWindowsPlan& plan,
                               std::string& error) {
    error.clear();
    if (!plan.complete()) {
        error = "startup plan is incomplete, executable path not found";
        return false;
    }
#ifdef _WIN32
    HKEY key = nullptr;
    LONG rc = RegCreateKeyExA(HKEY_CURRENT_USER,
                              "Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                              0, nullptr, 0, KEY_SET_VALUE, nullptr, &key,
                              nullptr);
    if (rc != ERROR_SUCCESS) {
        error = "registry Run key could not be opened";
        return false;
    }
    if (plan.shouldRegister) {
        rc = RegSetValueExA(key, plan.valueName.c_str(), 0, REG_SZ,
                            reinterpret_cast<const BYTE*>(plan.command.c_str()),
                            static_cast<DWORD>(plan.command.size() + 1));
    } else {
        rc = RegDeleteValueA(key, plan.valueName.c_str());
        if (rc == ERROR_FILE_NOT_FOUND) rc = ERROR_SUCCESS;  // pehle se band
    }
    RegCloseKey(key);
    if (rc != ERROR_SUCCESS) {
        error = "startup setting could not be written to the registry";
        return false;
    }
    return true;
#else
    (void)plan;
    error = "start with Windows only applies on Windows";
    return false;
#endif
}

} // namespace urgb
