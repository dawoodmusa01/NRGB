#pragma once
#include "urgb/board_lighting_driver.hpp"
#include "urgb/conflict.hpp"
#include "urgb/conflict_guard.hpp"
#include "urgb/device_database.hpp"
#include "urgb/driver.hpp"
#include "urgb/hid_transport.hpp"
#include "urgb/logger.hpp"
#include "urgb/ownership.hpp"
#include "urgb/selection.hpp"
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace urgb {

// Shared application session: the one core wiring both front ends
// (Win32 GUI and Electron console backend) run on. Extracted
// 2026-12-14 from the duplicated Core struct + embedded records +
// database load + process scan + SMBIOS baseboard read that each
// main carried its own copy of (255 identical lines). Behaviour is
// unchanged: same managers, same safety/selection/ownership gate,
// same embedded records (the backend's superset: VERIFIED status
// and the driver-implemented software effect names).
struct AppSession {
    Logger logger;
    DeviceDatabase database;
    std::shared_ptr<IHidTransport> transport;
    std::shared_ptr<BoardLightingDriver> boardLighting;
    OwnershipManager ownership;
    DriverManager drivers;
    SelectionManager selection;
    ConflictManager conflicts;
    // Generic conflict guard, wired into the real apply/streaming
    // path of both front ends: pre-write device-lock probe from the
    // real HID open result, applied-state record after a successful
    // apply, streaming-stop callback, Safe Mode. Behaviour
    // observation is NOT fed: the verified ASUS path has no
    // lighting-state read-back (firmware/config queries only), so
    // protection there is lock probe + hashed process fingerprints.
    ConflictGuard guard;

    AppSession();

    bool halted() const { return selection.controlHalted(); }
    bool safeMode(const std::string& deviceId) const {
        return selection.safeMode(deviceId) != nullptr ||
               guard.isInSafeMode(deviceId);
    }
    // One real pre-write lock check. No retries: a locked device
    // refuses the write, stops streaming and enters Safe Mode.
    GuardDecision guardBeforeWrite(const std::string& deviceId) {
        return guard.checkBeforeWrite(
            deviceId, [this](const std::string&) {
                std::string error;
                const bool openOk = boardLighting->probeDeviceLock(error);
                return classifyLockError(openOk, error);
            });
    }
    // Record what N/RGB itself just applied (effect + colour +
    // channels). This is our own applied state, never a device
    // read-back claim.
    void recordApplied(const std::string& deviceId,
                       const EffectSettings& settings,
                       const std::vector<std::string>& channels);
    // Explicit user re-check only, on verified-free evidence.
    void resetGuard(const std::string& deviceId) {
        guard.resetDevice(deviceId);
    }
    // Usable only after a successful probe AND selection sees the
    // device present; anything else refuses before the gate.
    bool controllerUsable(const std::string& deviceId, bool probeOk) const {
        return probeOk && selection.view(deviceId).present;
    }
};

// Built-in copies of the verified records, used only when
// device-database.json is not beside the executable.
DeviceRecord embeddedMotherboardRecord();
DeviceRecord embeddedMouseRecord();
DeviceRecord embeddedKeyboardRecord();

struct DatabaseLoadResult {
    bool fromFile = false;
    std::string motherboardId = "asus-board-lighting-0b05-19af";
};
// Load device-database.json from the first candidate that parses,
// guarantee the embedded records exist for any missing category,
// and amend the motherboard record with driver-implemented effect
// names the database omits (an unlisted effect would be refused by
// the safety gate and trip the motherboard halt).
DatabaseLoadResult loadDeviceDatabase(DeviceDatabase& database,
                                      const std::filesystem::path& exeDir);

// Running process names (names only; nothing is opened, stopped or
// closed - vendor apps are never terminated). Windows reads a
// Toolhelp32 snapshot; elsewhere the scan is honestly incomplete,
// so ownership can never become verified-free from an unread list.
struct ProcessScan {
    bool complete = false;
    std::vector<std::string> names;  // vendor RGB processes only
};
ProcessScan enumerateProcessNames();

// Real motherboard manufacturer + model from firmware, never a
// dummy: SMBIOS Type 2 (Baseboard) strings on Windows through the
// read-only GetSystemFirmwareTable path; DMI board_vendor /
// board_name on Linux. OEM filler strings and any failure give ""
// (unknown) per field.
struct BaseboardInfo {
    std::string manufacturer;
    std::string model;
};
bool isOemFillerString(const std::string& value);
BaseboardInfo motherboardBaseboard();

// Directory of the running executable (argv0 fallback).
std::filesystem::path executableDirectory(const char* argv0);

}  // namespace urgb
