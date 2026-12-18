// N/RGB Generic Conflict Guard (urgb_core) — Version 1.00
// Copyright (C) 2026 Dawood Musa. Licensed under GPL-3.0.

#include "urgb/conflict_guard.hpp"
#include <algorithm>
#include <cctype>

namespace urgb {
namespace {

std::string lowerText(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

}  // namespace

DeviceLockProbeResult classifyLockError(bool openOk,
                                        const std::string& errorText) {
    if (openOk) return {true, false, {}};
    if (isExclusiveAccessErrorText(errorText)) {
        return {false, true, errorText};
    }
    const std::string low = lowerText(errorText);
    if (low.find("sharing violation") != std::string::npos ||
        low.find("access denied") != std::string::npos ||
        low.find("in use by another") != std::string::npos) {
        return {false, true, errorText};
    }
    return {false, false, errorText};
}

ConflictGuard::ConflictGuard(int behaviourThreshold)
    : threshold_(std::max(1, behaviourThreshold)) {}

GuardDeviceState& ConflictGuard::ensure(const std::string& deviceId) {
    auto& st = devices_[deviceId];
    if (st.deviceId.empty()) st.deviceId = deviceId;
    return st;
}

void ConflictGuard::enterSafeMode(GuardDeviceState& st, GuardReason reason,
                                  const std::string& warning,
                                  bool stopStream) {
    st.safeMode = true;
    st.reason = reason;
    st.warning = warning;
    st.retriesAttempted = 0;  // Never retry against an active controller.
    if (stopStream && !st.streamingStopped) {
        st.streamingStopped = true;
        if (stopStreaming_) stopStreaming_(st.deviceId);
    }
}

GuardDecision ConflictGuard::checkBeforeWrite(const std::string& deviceId,
                                              const LockCheckFn& lockProbe) {
    auto& st = ensure(deviceId);
    if (st.safeMode) {
        return {false, true, st.streamingStopped, st.reason, st.warning};
    }
    if (!lockProbe) {
        return {false, false, false, GuardReason::Clear,
                "Device lock probe unavailable; write refused."};
    }
    const DeviceLockProbeResult probe = lockProbe(deviceId);
    if (probe.lockedByAnotherController) {
        const std::string msg =
            "Another lighting controller is using this device. "
            "N/RGB refused the write and entered Safe Mode.";
        enterSafeMode(st, GuardReason::DeviceLocked, msg, true);
        return {false, true, st.streamingStopped, GuardReason::DeviceLocked,
                msg};
    }
    if (!probe.accessible) {
        const std::string msg =
            probe.rawError.empty()
                ? "Device is not accessible; write refused."
                : probe.rawError;
        return {false, false, false, GuardReason::Clear, msg};
    }
    return {true, false, false, GuardReason::Clear, {}};
}

void ConflictGuard::recordAppliedState(
    const std::string& deviceId, const std::vector<uint8_t>& expectedState) {
    auto& st = ensure(deviceId);
    st.expectedState = expectedState;
    st.unexpectedChanges = 0;
}

GuardDecision ConflictGuard::observeDeviceState(
    const std::string& deviceId, const std::vector<uint8_t>& observedState) {
    auto& st = ensure(deviceId);
    if (st.safeMode) {
        return {false, true, st.streamingStopped, st.reason, st.warning};
    }
    if (st.expectedState.empty()) {
        return {true, false, false, GuardReason::Clear, {}};
    }
    if (observedState == st.expectedState) {
        return {true, false, false, GuardReason::Clear, {}};
    }
    ++st.unexpectedChanges;
    if (st.unexpectedChanges >= threshold_) {
        const std::string msg =
            "Device lighting changed on its own without an N/RGB command. "
            "Another lighting controller appears active; please close the "
            "other lighting software and click Check Again.";
        enterSafeMode(st, GuardReason::UnexpectedStateChange, msg, true);
        return {false, true, st.streamingStopped,
                GuardReason::UnexpectedStateChange, msg};
    }
    return {true, false, false, GuardReason::Clear, {}};
}

bool ConflictGuard::mayWrite(const std::string& deviceId) const {
    auto it = devices_.find(deviceId);
    if (it == devices_.end()) return true;
    return !it->second.safeMode;
}

bool ConflictGuard::isInSafeMode(const std::string& deviceId) const {
    auto it = devices_.find(deviceId);
    return it != devices_.end() && it->second.safeMode;
}

const GuardDeviceState* ConflictGuard::stateFor(
    const std::string& deviceId) const {
    auto it = devices_.find(deviceId);
    return it == devices_.end() ? nullptr : &it->second;
}

void ConflictGuard::resetDevice(const std::string& deviceId) {
    devices_.erase(deviceId);
}

void ConflictGuard::clearAll() {
    devices_.clear();
}

}  // namespace urgb
