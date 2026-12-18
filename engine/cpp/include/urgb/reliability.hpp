#pragma once
#include <cstdint>
#include <map>
#include <optional>
#include <string>

namespace urgb {

// Reliability helpers (2026-12-14): pure, unit-testable logic for
// Windows power events, optional auto-profile switching, keyboard
// focus movement and UI string lookup. The Win32 layer only feeds
// events in and executes the returned actions; every safety gate
// (selection, ownership, conflict) still runs on the apply path.

// --- Power events ---------------------------------------------------
enum class PowerEvent { Suspend, Resume, Shutdown };

struct PowerAction {
    bool pauseStreaming = false;  // stop the streaming worker now
    bool turnOff = false;         // only when the user opted in
    bool reprobe = false;         // drop stale handles, probe again
    bool reapply = false;         // re-apply the active look
};

class PowerStateMachine {
public:
    // sleepTurnOff is a user setting, default OFF: suspend never
    // turns lights off unless the user asked for that behaviour.
    explicit PowerStateMachine(bool sleepTurnOff = false)
        : sleepTurnOff_(sleepTurnOff) {}
    void setSleepTurnOff(bool on) { sleepTurnOff_ = on; }

    // wasStreaming / controlActive describe the moment of the event.
    PowerAction onEvent(PowerEvent event, bool wasStreaming,
                        bool controlActive);
    bool suspended() const { return suspended_; }

private:
    bool sleepTurnOff_ = false;
    bool suspended_ = false;
    bool resumeStreaming_ = false;
    bool resumeControl_ = false;
};

// --- Auto-profile switching ----------------------------------------
// Optional, OFF by default. The watcher only reads the foreground
// process name (GetForegroundWindow + process image name on
// Windows); no DLL injection, no game-memory access, no hooks.
class AutoProfileSwitcher {
public:
    // mapping: process image name ("game.exe") -> profile/preset
    // name ("Gaming"). Keys are matched case-insensitively and a
    // full path is reduced to its file name.
    void configure(bool enabled,
                   std::map<std::string, std::string> mapping,
                   int64_t debounceMs = 1500);
    bool enabled() const { return enabled_; }

    // Feed the foreground process name at nowMs. Returns the
    // profile to switch to once the same mapped process has stayed
    // in the foreground for the debounce window, and only when it
    // differs from the last profile this switcher requested.
    std::optional<std::string> poll(int64_t nowMs,
                                    const std::string& processName);
    void reset();

    static std::string normalizeProcessName(const std::string& name);

private:
    bool enabled_ = false;
    std::map<std::string, std::string> mapping_;
    int64_t debounceMs_ = 1500;
    std::string candidateProcess_;
    int64_t candidateSinceMs_ = 0;
    std::string lastRequestedProfile_;
};

// --- Keyboard navigation -------------------------------------------
// Focus ring over N stops; delta +1 Tab, -1 Shift+Tab. Returns -1
// when there are no stops. Arrow keys adjust a 0..100 value.
int nextFocusIndex(int current, int delta, int stopCount);
int adjustPercent(int value, int delta);

// --- UI strings ------------------------------------------------------
// Clean English source strings with an optional locale table.
// Unknown locales and missing keys fall back to English; a locale
// can never produce an empty label.
enum class UiString {
    AppName,
    EffectsPaused,
    TickDeviceFirst,
    ControlStoppedSafety,
    ControllerNotVerified,
    ControllerNotFound,
    SleepPaused,
    SleepResumed,
    AutoProfileSwitched,
};
const char* uiString(UiString key, const std::string& locale = "en");

} // namespace urgb
