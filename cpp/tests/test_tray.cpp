// N/RGB tray + startup tests (Dawood ka order: startup/tray OPTIONAL,
// default OFF; sirf user tick kare to on, tick hataye to band).
#include "urgb/app_settings.hpp"
#include "urgb/tray.hpp"
#include <cstdio>
#include <string>

using namespace urgb;
static int checks = 0, failures = 0;
#define CHECK(cond, msg)                                       \
    do {                                                       \
        ++checks;                                              \
        if (!(cond)) {                                         \
            ++failures;                                        \
            std::printf("FAIL: %s\n", msg);                    \
        }                                                      \
    } while (0)

int main() {
    AppSettings defaults = defaultAppSettings();
    // Default: sab OFF — install honay se kuch khud on nahi hota.
    CHECK(!defaults.startWithWindows, "default start with windows OFF");
    CHECK(!defaults.startMinimized, "default start minimized OFF");
    CHECK(!defaults.minimizeToTray, "default minimize to tray OFF");
    CHECK(!defaults.backgroundMode, "default background mode OFF");
    CHECK(startupWindowMode(defaults) == StartupWindowMode::Normal,
          "default startup normal window");
    // Default par registry entry nahi lagegi.
    auto defaultPlan = planStartWithWindows(defaults, "C:\\NRGB\\NRGB.exe");
    CHECK(!defaultPlan.shouldRegister && defaultPlan.complete(),
          "default par registry nahi lagti");

    // User tick kare to: startup ON + minimized, --minimized flag ke saath.
    AppSettings opted = defaults;
    opted.startWithWindows = true;
    opted.startMinimized = true;
    opted.minimizeToTray = true;
    opted.backgroundMode = true;
    auto plan = planStartWithWindows(opted, "C:\\NRGB\\NRGB.exe");
    CHECK(plan.shouldRegister && plan.complete() &&
              plan.command.find("--minimized") != std::string::npos,
          "tick par startup plan minimized flag ke saath");
    // Tick hataye to register nahi hoga (registry entry hat jayegi).
    AppSettings off = opted;
    off.startWithWindows = false;
    auto offPlan = planStartWithWindows(off, "C:\\NRGB\\NRGB.exe");
    CHECK(!offPlan.shouldRegister && offPlan.complete(),
          "tick hatane par register nahi");
    // Sirf startup tick, minimized tick na ho to flag nahi lagega.
    AppSettings plainStart = defaults;
    plainStart.startWithWindows = true;
    auto plainPlan = planStartWithWindows(plainStart, "C:\\NRGB\\NRGB.exe");
    CHECK(plainPlan.shouldRegister &&
              plainPlan.command.find("--minimized") == std::string::npos,
          "minimized tick na ho to flag nahi");

    // Minimize: default par aam minimize; tick ho aur tray ho to chhupa do.
    CHECK(onMinimize(defaults, true) == TrayWindowAction::MinimizeNormal,
          "default minimize aam, tray mein nahi");
    CHECK(onMinimize(opted, true) == TrayWindowAction::HideToTray,
          "tick ho to minimize tray mein jaye");
    CHECK(onMinimize(opted, false) == TrayWindowAction::MinimizeNormal,
          "tray na ho to aam minimize");
    AppSettings noTray = defaults;
    CHECK(onMinimize(noTray, true) == TrayWindowAction::MinimizeNormal,
          "minimize to tray band ho to aam minimize");

    // Close (X): default par asal band; background tick ho to tray.
    CHECK(onClose(defaults, true) == TrayWindowAction::QuitApp,
          "default close par asal band");
    CHECK(onClose(opted, true) == TrayWindowAction::HideToTray,
          "background tick ho to close par tray mein rahe");
    CHECK(onClose(noTray, true) == TrayWindowAction::QuitApp,
          "background band ho to close par quit");
    CHECK(onClose(opted, false) == TrayWindowAction::QuitApp,
          "tray na ho to close par quit");

    // Tray se wapas: double click / Open dono window kholte hain.
    CHECK(onTrayDoubleClick() == TrayWindowAction::ShowWindow,
          "double click window wapas");
    CHECK(onTrayOpen() == TrayWindowAction::ShowWindow, "menu Open window wapas");

    // Startup faisla: default normal; tick/flag ho tab hi tray/minimized.
    CHECK(onStartup(defaults, false, true) == TrayWindowAction::ShowWindow,
          "default startup normal window");
    CHECK(onStartup(opted, false, true) == TrayWindowAction::HideToTray,
          "tick ho to startup tray mein");
    AppSettings normal = defaults;
    CHECK(onStartup(normal, true, true) == TrayWindowAction::MinimizeNormal,
          "--minimized flag, tray tick na ho to aam minimized");
    AppSettings flagTray = defaults;
    flagTray.minimizeToTray = true;
    CHECK(onStartup(flagTray, true, true) == TrayWindowAction::HideToTray,
          "--minimized flag + tray tick to tray");
    CHECK(onStartup(opted, false, false) ==
              TrayWindowAction::MinimizeNormal,
          "tray na ho to startup minimized");

    // Icon rang + tooltip halat batate hain.
    CHECK(std::string(trayStateColorHex(TrayState::Running)) == "#2ee66b",
          "running hara");
    CHECK(std::string(trayStateColorHex(TrayState::SafeMode)) == "#ff9f2e",
          "safe mode narangi");
    CHECK(std::string(trayStateColorHex(TrayState::Stopped)) == "#ff4d4d",
          "stopped surkh");
    CHECK(trayTooltip(TrayState::SafeMode, true).find("SAFE MODE") !=
              std::string::npos,
          "tooltip safe mode bataye");
    CHECK(trayTooltip(TrayState::Running, false).find("effects band") !=
              std::string::npos,
          "tooltip effects band bataye");

    // Right-click menu: Open, Effects (tick wala), Exit.
    auto menu = trayMenu(true);
    CHECK(menu.size() == 3 && menu[0].key == "open" &&
              menu[1].key == "effects" && menu[1].checkable &&
              menu[1].checked && menu[2].key == "exit",
          "tray menu open/effects/exit");
    CHECK(!trayMenu(false)[1].checked, "effects band tick hata");

    // Tray mein resource halka: animation timer band, polling sust.
    ResourcePolicy pol = trayResourcePolicy(defaults);
    CHECK(pol.animationFpsCap == 0 && pol.animationFrameIntervalMs == 0,
          "tray mein animation timer band");
    CHECK(pol.pollingIntervalMs >= kBackgroundPollingIntervalMs,
          "tray mein polling sust");

#ifndef _WIN32
    // Registry sirf Windows par; yahan saaf wajah ke saath refuse.
    std::string error;
    CHECK(!applyStartWithWindowsPlan(plan, error) && !error.empty(),
          "non-Windows registry refuse wajah ke saath");
#endif

    std::printf("tray tests: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
