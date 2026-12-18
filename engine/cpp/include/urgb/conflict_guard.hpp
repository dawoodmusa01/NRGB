#pragma once
// N/RGB Generic Conflict Guard (urgb_core) — Version 1.00
// Copyright (C) 2026 Dawood Musa. Licensed under GPL-3.0.
//
// Detects active competing lighting controllers without naming or
// inspecting any third-party software:
//   1. Device-lock detection: checks exclusive HID access before
//      writing; access denied / sharing violation immediately refuses
//      the write and enters Safe Mode with zero retries.
//   2. Behaviour detection: after N/RGB applies a colour, watches
//      read-only device state; repeated unexpected state changes
//      without an N/RGB command stop streaming and enter Safe Mode.
//      Wiring honesty: this runs ONLY where a real lighting-state
//      read-back exists. The verified ASUS path has none (its only
//      reads are firmware identity + config table queries), so the
//      app records applied state but never feeds observations --
//      no fake behaviour detection. There, protection is the
//      device-lock probe plus hashed process fingerprints.
//   3. No fighting: never retries against an active controller, never
//      terminates processes, and never injects or hooks anything.

#include "urgb/conflict.hpp"
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

namespace urgb {

struct DeviceLockProbeResult {
    bool accessible = false;
    bool lockedByAnotherController = false;
    std::string rawError;
};

enum class GuardReason {
    Clear = 0,
    DeviceLocked,
    UnexpectedStateChange,
};

struct GuardDeviceState {
    std::string deviceId;
    bool safeMode = false;
    bool streamingStopped = false;
    GuardReason reason = GuardReason::Clear;
    int unexpectedChanges = 0;
    int retriesAttempted = 0;  // Always 0: N/RGB never fights.
    std::vector<uint8_t> expectedState;
    std::string warning;
};

struct GuardDecision {
    bool allowed = false;
    bool enteredSafeMode = false;
    bool stoppedStreaming = false;
    GuardReason reason = GuardReason::Clear;
    std::string warning;
};

class ConflictGuard {
public:
    using StopStreamingFn = std::function<void(const std::string& deviceId)>;
    using LockCheckFn = std::function<DeviceLockProbeResult(const std::string& deviceId)>;

    explicit ConflictGuard(int behaviourThreshold = 2);

    void setStopStreamingCallback(StopStreamingFn cb) {
        stopStreaming_ = std::move(cb);
    }

    // 1. Pre-write exclusive-access check. Refuses write and enters
    //    Safe Mode immediately if another controller holds the device.
    GuardDecision checkBeforeWrite(const std::string& deviceId,
                                   const LockCheckFn& lockProbe);

    // Records the expected device state right after N/RGB's own apply
    // succeeded (resets transient mismatch counter).
    void recordAppliedState(const std::string& deviceId,
                            const std::vector<uint8_t>& expectedState);

    // 2. Read-only behaviour check after apply. If the device state
    //    changes on its own >= threshold times without our command,
    //    stops streaming and enters Safe Mode.
    GuardDecision observeDeviceState(const std::string& deviceId,
                                     const std::vector<uint8_t>& observedState);

    bool mayWrite(const std::string& deviceId) const;
    bool isInSafeMode(const std::string& deviceId) const;
    const GuardDeviceState* stateFor(const std::string& deviceId) const;

    // Clears Safe Mode only when the user explicitly requests re-check.
    void resetDevice(const std::string& deviceId);
    void clearAll();

private:
    int threshold_ = 2;
    StopStreamingFn stopStreaming_;
    std::unordered_map<std::string, GuardDeviceState> devices_;

    GuardDeviceState& ensure(const std::string& deviceId);
    void enterSafeMode(GuardDeviceState& st, GuardReason reason,
                       const std::string& warning, bool stopStream);
};

// Helper: classifies a transport open/access error string into a
// DeviceLockProbeResult without naming any external software.
DeviceLockProbeResult classifyLockError(bool openOk,
                                        const std::string& errorText);

}  // namespace urgb
