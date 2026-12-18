#pragma once
#include "urgb/app_settings.hpp"
#include <string>
#include <vector>

namespace urgb {

// System tray ka core faisla-layer (Qt/Windows se alag, test ho sakta hai).
// Dawood ka order: startup/tray OPTIONAL hai, default OFF. Install
// honay se kuch khud on nahi hota; jo user Settings mein tick kare
// sirf wahi hota hai, tick hatane par band (registry bhi hat jati hai).

enum class TrayState { Running, SafeMode, Stopped };

// Icon ka rang halat batata hai: hara chal raha, narangi safe mode/ruka,
// surkh band.
const char* trayStateColorHex(TrayState state);
std::string trayTooltip(TrayState state, bool effectsEnabled);

struct TrayMenuItem {
    std::string key;    // open / effects / exit
    std::string label;
    bool checkable = false;
    bool checked = false;
};
std::vector<TrayMenuItem> trayMenu(bool effectsEnabled);

// Window ke saath kya ho: minimize/close/startup/double-click par faisla.
enum class TrayWindowAction {
    HideToTray,      // taskbar se gayab, tray mein halki chalti rahe
    MinimizeNormal,  // aam minimize, taskbar par rahe
    ShowWindow,      // tray se wapas kholo
    QuitApp          // asal band
};

TrayWindowAction onMinimize(const AppSettings& settings, bool trayAvailable);
TrayWindowAction onClose(const AppSettings& settings, bool trayAvailable);
TrayWindowAction onTrayDoubleClick();
TrayWindowAction onTrayOpen();
// Startup par: --minimized flag ya settings, dono mein se koi bhi ho to
// seedha tray (tray ho to), warna minimized/normal.
TrayWindowAction onStartup(const AppSettings& settings, bool minimizedFlag,
                           bool trayAvailable);

// Tray mein baithe resource policy: animation timer band, polling sust.
// resourcePolicy() ka tray wala roop, taake UI ek hi jagah se poochay.
ResourcePolicy trayResourcePolicy(const AppSettings& settings);

// Windows registry par start-with-Windows plan lagao (HKCU Run key).
// Windows ke ilawa platform par false + error mein wajah; registry ko
// kabhi chupke se nahi chhedta, sirf plan ke mutabiq.
bool applyStartWithWindowsPlan(const StartWithWindowsPlan& plan,
                               std::string& error);

} // namespace urgb
