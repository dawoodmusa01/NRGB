#include "urgb/reliability.hpp"
#include <algorithm>
#include <cctype>

namespace urgb {

PowerAction PowerStateMachine::onEvent(PowerEvent event,
                                       bool wasStreaming,
                                       bool controlActive) {
    PowerAction action;
    switch (event) {
    case PowerEvent::Suspend:
        if (suspended_) return action;  // duplicate broadcast
        suspended_ = true;
        resumeStreaming_ = wasStreaming;
        resumeControl_ = controlActive;
        // Streaming must stop before the machine sleeps: a worker
        // writing to a suspended USB device is the classic
        // "lights stuck after wake" failure.
        action.pauseStreaming = wasStreaming;
        action.turnOff = sleepTurnOff_ && controlActive;
        return action;
    case PowerEvent::Resume:
        if (!suspended_) {
            // Resume without a suspend we saw (e.g. app started
            // while asleep): still re-probe, handles may be stale.
            action.reprobe = true;
            return action;
        }
        suspended_ = false;
        action.reprobe = true;  // stale HID handles are dropped here
        action.reapply = resumeStreaming_ || resumeControl_;
        resumeStreaming_ = false;
        resumeControl_ = false;
        return action;
    case PowerEvent::Shutdown:
        action.pauseStreaming = wasStreaming;
        suspended_ = false;
        resumeStreaming_ = false;
        resumeControl_ = false;
        return action;
    }
    return action;
}

std::string AutoProfileSwitcher::normalizeProcessName(
    const std::string& name) {
    size_t slash = name.find_last_of("\\/");
    std::string base =
        slash == std::string::npos ? name : name.substr(slash + 1);
    std::transform(base.begin(), base.end(), base.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    return base;
}

void AutoProfileSwitcher::configure(
    bool enabled, std::map<std::string, std::string> mapping,
    int64_t debounceMs) {
    enabled_ = enabled;
    mapping_.clear();
    for (auto& [process, profile] : mapping) {
        std::string key = normalizeProcessName(process);
        if (!key.empty() && !profile.empty()) mapping_[key] = profile;
    }
    debounceMs_ = std::max<int64_t>(0, debounceMs);
    reset();
}

void AutoProfileSwitcher::reset() {
    candidateProcess_.clear();
    candidateSinceMs_ = 0;
    lastRequestedProfile_.clear();
}

std::optional<std::string> AutoProfileSwitcher::poll(
    int64_t nowMs, const std::string& processName) {
    if (!enabled_) return std::nullopt;
    std::string process = normalizeProcessName(processName);
    auto it = mapping_.find(process);
    if (it == mapping_.end()) {
        candidateProcess_.clear();
        return std::nullopt;
    }
    if (process != candidateProcess_) {
        candidateProcess_ = process;
        candidateSinceMs_ = nowMs;
        return std::nullopt;
    }
    if (nowMs - candidateSinceMs_ < debounceMs_) return std::nullopt;
    if (it->second == lastRequestedProfile_) return std::nullopt;
    lastRequestedProfile_ = it->second;
    return it->second;
}

int nextFocusIndex(int current, int delta, int stopCount) {
    if (stopCount <= 0) return -1;
    if (current < 0 || current >= stopCount)
        return delta < 0 ? stopCount - 1 : 0;
    int next = (current + delta) % stopCount;
    if (next < 0) next += stopCount;
    return next;
}

int adjustPercent(int value, int delta) {
    return std::clamp(value + delta, 0, 100);
}

const char* uiString(UiString key, const std::string& locale) {
    (void)locale;  // English is the only shipped locale today; the
                   // table shape is ready for translations.
    switch (key) {
    case UiString::AppName: return "N/RGB";
    case UiString::EffectsPaused:
        return "Effects are paused, so nothing was sent.";
    case UiString::TickDeviceFirst:
        return "Tick a device first - changes apply only to "
               "selected channels.";
    case UiString::ControlStoppedSafety:
        return "Control has stopped for motherboard safety. Nothing "
               "will be sent until you press Reset control.";
    case UiString::ControllerNotVerified:
        return "The controller reply could not be verified, so no "
               "command was sent.";
    case UiString::ControllerNotFound:
        return "The motherboard RGB controller was not found, so no "
               "command was sent.";
    case UiString::SleepPaused:
        return "PC is going to sleep - streaming paused.";
    case UiString::SleepResumed:
        return "PC woke up - devices checked again and the active "
               "look re-applied.";
    case UiString::AutoProfileSwitched:
        return "Profile switched automatically for the foreground "
               "app.";
    }
    return "";
}

} // namespace urgb
