// N/RGB Generic Conflict Guard Tests — Version 1.00
// Copyright (C) 2026 Dawood Musa. Licensed under GPL-3.0.

#include "urgb/conflict_guard.hpp"
#include "urgb/conflict.hpp"
#include <cassert>
#include <iostream>
#include <string>
#include <vector>

int main() {
    using namespace urgb;

    // 1. Device-lock detection (Win32 error 32 / 5, sharing violation / access denied)
    {
        int streamStopCalls = 0;
        ConflictGuard guard(2);
        guard.setStopStreamingCallback([&](const std::string& id) {
            assert(id == "asus-board-lighting-0B05:19AF");
            ++streamStopCalls;
        });

        auto lockProbe = [](const std::string&) {
            return classifyLockError(
                false, "CreateFile(HID) failed, Win32 error 32");
        };

        auto dec = guard.checkBeforeWrite("asus-board-lighting-0B05:19AF", lockProbe);
        assert(!dec.allowed);
        assert(dec.enteredSafeMode);
        assert(dec.stoppedStreaming);
        assert(dec.reason == GuardReason::DeviceLocked);
        assert(dec.warning.find("Another lighting controller") !=
               std::string::npos);
        assert(streamStopCalls == 1);
        assert(!guard.mayWrite("asus-board-lighting-0B05:19AF"));
        assert(guard.isInSafeMode("asus-board-lighting-0B05:19AF"));
        assert(guard.stateFor("asus-board-lighting-0B05:19AF")->retriesAttempted == 0);

        // Subsequent write attempt stays refused without retrying
        auto dec2 = guard.checkBeforeWrite("asus-board-lighting-0B05:19AF", lockProbe);
        assert(!dec2.allowed);
        assert(guard.stateFor("asus-board-lighting-0B05:19AF")->retriesAttempted == 0);
        assert(streamStopCalls == 1);
    }

    // 2. Access denied (Win32 error 5) also triggers Safe Mode
    {
        auto r = classifyLockError(false, "CreateFile(HID) failed, Win32 error 5");
        assert(!r.accessible && r.lockedByAnotherController);
    }

    // 3. Behaviour detection: repeated unexpected state change stops streaming
    {
        int streamStopCalls = 0;
        ConflictGuard guard(2);
        guard.setStopStreamingCallback([&](const std::string&) {
            ++streamStopCalls;
        });

        const std::string dev = "asus-board-lighting-0B05:19AF";
        auto freeProbe = [](const std::string&) {
            return classifyLockError(true, "");
        };
        assert(guard.checkBeforeWrite(dev, freeProbe).allowed);

        // N/RGB applies red (255, 0, 0)
        const std::vector<uint8_t> applied = {255, 0, 0};
        guard.recordAppliedState(dev, applied);

        // Matching state -> stays clear
        assert(guard.observeDeviceState(dev, {255, 0, 0}).allowed);
        assert(!guard.isInSafeMode(dev));

        // 1st unexpected change -> tracked, not yet tripped (threshold=2)
        auto obs1 = guard.observeDeviceState(dev, {0, 255, 0});
        assert(obs1.allowed);
        assert(!obs1.enteredSafeMode);
        assert(guard.stateFor(dev)->unexpectedChanges == 1);

        // 2nd unexpected change -> concludes another controller is active
        auto obs2 = guard.observeDeviceState(dev, {0, 0, 255});
        assert(!obs2.allowed);
        assert(obs2.enteredSafeMode);
        assert(obs2.stoppedStreaming);
        assert(obs2.reason == GuardReason::UnexpectedStateChange);
        assert(obs2.warning.find("close the other lighting software") !=
               std::string::npos);
        assert(streamStopCalls == 1);
        assert(!guard.mayWrite(dev));

        // Explicit user reset restores eligibility when device is free
        guard.resetDevice(dev);
        assert(guard.mayWrite(dev));
        assert(!guard.isInSafeMode(dev));
        assert(guard.checkBeforeWrite(dev, freeProbe).allowed);
    }

    // 4. Hash-only process match (clean2 wiring-bug regression):
    // a real controller process name exists nowhere in source --
    // the candidate is assembled from fragments here, matches only
    // through the hashed fingerprint table, and must surface as a
    // generic category through matchVendorProcesses AND
    // assessOwnershipProbe (primaryApplication), never by name.
    {
        const std::string candidate = std::string("arm") + "ourycrate.exe";
        const auto matches = matchVendorProcesses({candidate});
        assert(matches.size() == 1);
        assert(matches[0].application == "Motherboard Lighting Service");
        assert(matches[0].controlsRgb);
        assert(matches[0].process.find("arm") == std::string::npos);
        OwnershipProbeInputs inputs;
        inputs.processScanComplete = true;
        inputs.probeComplete = true;
        inputs.identityProbeResponded = true;
        inputs.runningProcesses = {candidate};
        const auto assessed = assessOwnershipProbe(inputs);
        assert(assessed.facts.vendorAppRunning);
        assert(assessed.primaryApplication ==
               "Motherboard Lighting Service");
        assert(assessed.evidence ==
               OwnershipEvidence::VendorAppRunningOnly);
        // Companion fingerprint: telemetry category, never a conflict.
        const std::string companion =
            std::string("msi") + "after" + "burner.exe";
        assert(isCompanionApp(companion));
        inputs.runningProcesses = {companion};
        const auto assessed2 = assessOwnershipProbe(inputs);
        assert(!assessed2.facts.vendorAppRunning);
        assert(assessed2.evidence == OwnershipEvidence::VerifiedFree);
    }

    std::cout << "test_conflict_guard: ALL PASSED (lock + behaviour guard verified)\n";
    return 0;
}
