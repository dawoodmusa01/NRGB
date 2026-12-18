// N/RGB backend - console process behind the Electron UI.
//
// Protocol: one JSON request per line on stdin, one JSON response
// per line on stdout, flushed after every response. The process
// stays alive so selection / ownership / safety state persists
// across requests, exactly like the Win32 app session it mirrors.
// Nothing but protocol JSON ever goes to stdout; diagnostics go to
// the core logger (memory ring, plus nrgb-backend.log beside the
// executable when that folder is writable).
//
// Commands:
//   {"cmd":"ping"}
//     -> {"ok":true,"version":"1.00","protocolVersion":"1.1",
//         "operations":[...]}
//   {"cmd":"detect"}
//     -> read-only detection pass (database scan + read-only
//        controller probe + vendor-process scan + SMBIOS RAM /
//        baseboard read). No lighting command is ever sent.
//   {"cmd":"apply","channels":["onboard","argb1"],
//    "effect":"static","color":"#FF0000","brightness":80,"speed":55,
//    "saturation":100,"illumination":50}
//     -> through the same safety/conflict/selection gate as the
//        Win32 app's applyCurrent(). Only the listed channels are
//        written; a channel that is not listed receives no
//        command at all (deselect is never RGB off).
//   {"cmd":"restore","channels":[...]}
//     -> firmware-default rainbow on exactly those channels,
//        through the same gate (the Win32 restoreChannels path,
//        never BoardLightingDriver::restore, which would touch every
//        header). Restore is NOT lights-off: a master lighting
//        toggle turning off must send apply with effect "off"
//        (EC35 mode 0x00 on exactly the listed channels), never
//        restore. Animated effects (rainbow, spectrum-cycle, wave,
//        chase, custom-rainbow, multi-colour, and breathing/chase
//        on any speed/saturation/illumination deviation) are
//        rendered in software and streamed as EC40 direct frames
//        at ~20 fps, because EC35/EC36 carry no brightness, speed,
//        saturation or illumination byte. Static/off/restore/music
//        and identity breathing stay firmware modes. Saturation
//        100 and illumination 50 are the identity.
//   {"cmd":"custom-apply","channels":[...],
//    "colors":["#FF0000","#0000FF"],"brightness":80,"speed":50,
//    "saturation":100,"illumination":50,"effect":"custom"}
//     -> gradient (2..8 stops) on exactly those channels, through
//        the same gate. Effect is "custom" (static gradient,
//        default), "custom-rainbow" (scrolling gradient, streamed)
//        or "multi-colour" (stepping colour blocks, streamed).
//        Malformed stops/channels are refused before the gate.
//   {"cmd":"driver-apply","driverId":"msi-board",
//    "zoneId":"jrainbow1","effect":"static","color":"#FF0000",
//    "brightness":80,"speed":50,"ledCount":30,
//    "ownerPresentConfirmed":true,"experimentalOptIn":true}
//     -> EXPERIMENTAL motherboard/device drivers only. Both
//        confirmations must be true, the enumerated HID identity
//        must match exactly, and the conflict-guard lock probe,
//        safe-mode and halt checks mirror the apply gate. Writes
//        are volatile only, stop on the first error, and are
//        never retried. PENDING CAPTURE and BLOCKED (RAM/GPU)
//        drivers refuse with a reason and zero writes; the
//        VERIFIED motherboard driver refuses here and directs
//        the caller to the existing apply command. Detect also
//        reports a "drivers" array (id, name, family, vid, pid,
//        present, state, active, note, zones) for every
//        motherboard family, every own device driver, and the
//        BLOCKED RAM/GPU entries; present means an exact VID/PID
//        match in the enumerated HID list.
//   {"cmd":"stream-stop"}
//     -> stops the streaming worker (sleep/conflict path). Sends no
//        lighting command; the last frame stays lit.
//   {"cmd":"profile-save","name":"...","channels":[...],
//    "effect":"static","color":"#FF0000","brightness":80,
//    "speed":50,"saturation":100,"illumination":50}
//     (gradient effects also take "colors":[...])
//   {"cmd":"profile-list"} / {"cmd":"profile-load","name":"..."}
//   {"cmd":"profile-apply","name":"..."}  (through the same gate)
//   {"cmd":"getCapabilities"} / {"cmd":"getDevices"} /
//   {"cmd":"getEffects"} / {"cmd":"getStatus"} /
//   {"cmd":"getConflicts"}
//     -> read-only views of the last detection pass (the first
//        call runs that same read-only pass). They never send a
//        lighting command and never clear a halt or safe mode;
//        run "detect" to refresh or re-check ownership.
//   {"cmd":"getResearchCatalog"}
//     -> tier-3 research catalogue entries (all NOT VERIFIED /
//        UNKNOWN HARDWARE, naming only, never commands). The
//        catalogue file is parsed lazily on the first such request
//        only; startup, ping and detect never read it.
//   {"cmd":"releaseOwnership"}
//     -> drops local selection/ownership state and cancels queued
//        writes. Sends no lighting command (lighting is left
//        exactly as it is) and does not clear a halt/safe mode.
//   {"cmd":"profile-delete","name":"..."}
//     -> profiles in nrgb-profiles.json under NRGB_DATA_DIR when
//        set, otherwise beside the executable; atomic writes,
//        corrupt file is a clear error, never a fake success.
//
// Detect also reports motherboard manufacturer/vendor, the 12V
// header count with status "detected-only" (no verified 12V
// write; keep grey), a vendors support array, a ramBrands
// support array, and the drivers array described above. The
// vendors/ramBrands arrays are naming/status only; experimental
// drivers receive commands only through driver-apply with both
// confirmations, and RAM/GPU writes stay blocked.
//
// Safety rules are inherited, not re-invented: unknown hardware
// never receives a command, RAM is detection-only (no SMBus
// write exists here), vendor apps are never closed, and a
// motherboard error halts all control until the process is
// restarted by the user (the in-memory halt has no auto-recovery,
// same as the Win32 app). An ownership safe mode clears through
// detect (the explicit re-check) only on verified-free evidence,
// with the device left deselected - the Win32 Check Again rule. Request-shape errors (unknown channel
// name, unknown effect, bad colour, out-of-range brightness) are
// refused before the gate so a malformed UI request can never
// trip the motherboard halt.
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <tlhelp32.h>
#endif

#include "urgb/app_session.hpp"
#include "urgb/board_lighting_driver.hpp"
#include "urgb/errors.hpp"
#include "urgb/backend_info.hpp"
#include "urgb/backend_profiles.hpp"
#include "urgb/conflict.hpp"
#include "urgb/detection.hpp"
#include "urgb/device_database.hpp"
#include "urgb/driver.hpp"
#include "urgb/hid_transport.hpp"
#include "urgb/json.hpp"
#include "urgb/lamparray_driver.hpp"
#include "urgb/neuro_sdk.hpp"
#include "urgb/device_catalogue.hpp"
#include "urgb/motherboard_drivers.hpp"
#include "urgb/own_drivers.hpp"
#include "urgb/logger.hpp"
#include "urgb/ownership.hpp"
#include "urgb/ram_backend.hpp"
#include "urgb/sdk_drivers.hpp"
#include "urgb/selection.hpp"
#include "urgb/streaming.hpp"
#include "urgb/universal_engine.hpp"
#include "urgb/gpu_backend.hpp"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#ifndef _WIN32
#include <limits.h>
#include <unistd.h>
#endif

using namespace urgb;
namespace fs = std::filesystem;

#ifndef NRGB_VERSION
#define NRGB_VERSION "1.00"
#endif

namespace {

const char* kVersion = NRGB_VERSION;

// Shared core wiring lives in urgb_core (AppSession); both front
// ends run the identical session/safety/selection stack.
using Core = AppSession;
std::unique_ptr<Core> g_core;
Core& core() { return *g_core; }

// Session state, mirroring the Win32 app's globals.
fs::path g_exeDir;
std::string g_moboId = "asus-board-lighting-0b05-19af";
BoardLightingProbeResult g_probe;
bool g_probeOk = false;
bool g_controllerPresent = false;
OwnershipProbeFacts g_lastFacts;
OwnershipEvidence g_lastEvidence = OwnershipEvidence::UnknownOwnership;
std::string g_vendorAppRunning;
std::set<std::string> g_selectedChannels;  // last applied selection
std::set<std::string> g_appliedChannels;   // written at least once
bool g_controlActive = false;
// Last confirmed non-restore settings, so a partial restore can
// restart the stream on the channels that stay synced instead of
// leaving them frozen on the last frame.
bool g_hasLastSettings = false;
EffectSettings g_lastSettings;
std::string g_status = "Not checked yet.";
std::vector<DeviceRecord> g_lastDevices;   // last detection result
// Raw HID enumeration from the last detection pass, kept so the
// drivers array can report exact VID/PID presence without a
// second enumeration. Empty (with the flag false) when the last
// enumeration failed or no transport exists: presence is then
// honestly false for every driver, never guessed.
std::vector<HidDeviceInfo> g_lastEnumerated;
bool g_enumerationOk = false;
// VID/PID pairs whose LampArray collection (usage page 0x59,
// usage 0x01) the last enumeration actually saw. Yehi woh raasta
// hai jahan Peripheral Lighting Service/vendor peripheral lighting service/vendor system utility ki zaroorat nahi padti.
std::set<std::pair<int, int>> g_lampArrayKeys;
// Har woh LampArray device jo enumeration mein asal mili, brand
// jo bhi ho -- database record ho ya na ho. Kind/lampCount sirf
// attributes report parh kar aata hai (koi lighting command
// nahi). Yehi universal pehchan hai: Logitech, HyperX,
// SteelSeries, Keychron, Corsair peripheral, Razer, HP -- jo
// bhi documented collection de, hub mein aayega.
struct LampArrayDevice {
    int vid = 0;
    int pid = 0;
    uint32_t kind = 0;
    uint32_t lampCount = 0;
};
std::vector<LampArrayDevice> g_lampArrayDevices;
bool g_detectedOnce = false;               // a detection pass has run
// Streaming worker HID failure, set from the worker thread through
// the BoardLightingDriver callback (atomic flag + message only). The
// protocol thread turns it into a safety halt on the next request:
// unsolicited stdout would desync the FIFO protocol, and the safety
// managers are single-threaded by design. The worker itself has
// already stopped with no retry when this is set.
std::atomic<bool> g_streamFailed{false};
std::mutex g_streamFailMutex;
std::string g_streamFailMessage;
// Diagnostics counters (getDiagnostics): measured, never estimated.
// Queue depth is written by the reader/executor threads, the rest
// by the executor; all atomic so the handler can read them safely.
std::atomic<uint64_t> g_commandsReceived{0};
std::atomic<uint64_t> g_commandsAnswered{0};
std::atomic<uint64_t> g_commandsSuperseded{0};
std::atomic<uint64_t> g_commandsCancelled{0};
std::atomic<uint64_t> g_commandsTimedOut{0};
std::atomic<size_t> g_queueDepth{0};
const auto g_processStart = std::chrono::steady_clock::now();

bool halted() { return g_core && core().halted(); }
bool safeMode() { return g_core && core().safeMode(g_moboId); }
bool controllerUsable() {
    return g_core && core().controllerUsable(g_moboId, g_probeOk);
}

std::string trim(const std::string& s) {
    const size_t b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return "";
    const size_t e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

// englishReason(), embedded records, database load, process scan
// and the SMBIOS baseboard read live in urgb_core
// (urgb/errors.hpp, urgb/app_session.hpp), shared with the Win32
// app. One implementation, no drift.
void loadDatabase() {
    DatabaseLoadResult loaded =
        loadDeviceDatabase(core().database, g_exeDir);
    g_moboId = loaded.motherboardId;
}

// One detection pass, mirroring the Win32 app's scanAndProbe():
// one HID enumeration shared by detection and the read-only
// controller probe, then real ownership facts to the core. It
// never sends a lighting command and never clears a halt or safe
// mode on its own.
void scanAndProbe() {
    DetectionEngine detection(core().database, core().transport);
    std::vector<HidDeviceInfo> enumerated;
    bool enumerationOk = false;
    if (core().transport) {
        try {
            enumerated = core().transport->enumerate();
            enumerationOk = true;
        } catch (...) {
            enumerationOk = false;
        }
    }
    g_lastEnumerated = enumerated;
    g_enumerationOk = enumerationOk;
    g_lampArrayKeys.clear();
    g_lampArrayDevices.clear();
    if (enumerationOk) {
        for (const auto& hid : enumerated)
            if (hid.usagePage == lamparray::kUsagePage &&
                hid.usage == lamparray::kUsageLampArray)
                g_lampArrayKeys.insert({hid.vid, hid.pid});
        // Attributes sirf parho taake kind maloom ho; parhna fail
        // ho to device hub mein nahi aata, andaza nahi lagta.
        LampArrayDriver lampArray(core().transport);
        for (const auto& key : g_lampArrayKeys) {
            LampArrayInfo info;
            std::string attrError;
            if (lampArray.readAttributes((uint16_t)key.first,
                                         (uint16_t)key.second, info,
                                         attrError)) {
                g_lampArrayDevices.push_back(
                    {key.first, key.second, info.kind, info.lampCount});
            }
        }
    }
    DetectionResult result =
        enumerationOk ? detection.scan(enumerated) : detection.scan();
    g_lastDevices = result.devices;
    core().selection.refresh(result);
    std::string error;
    bool ok = core().boardLighting->probeHardware(
        g_probe, error, enumerationOk ? &enumerated : nullptr);
    g_probeOk = ok && g_probe.discovered;
    // No header LED-count resize is pushed here: BoardLightingDriver then
    // mirrors the controller-configured count for direct frames,
    // falling back to the header ceiling.
    g_controllerPresent =
        g_probe.present || core().selection.view(g_moboId).present;
    if (!g_controllerPresent) {
        g_status =
            "Motherboard RGB controller not detected. ARGB headers are "
            "hidden and no commands will be sent.";
    } else if (!g_probeOk) {
        g_status =
            "The controller was found, but its reply could not be "
            "verified. ARGB headers are hidden and no commands will "
            "be sent.";
    } else {
        g_status = "Controller detected with " +
                   std::to_string(g_probe.argbChannels) +
                   (g_probe.argbChannels == 1 ? " ARGB header. "
                                               : " ARGB headers. ") +
                   "Tick a device, then choose an effect.";
    }
    {
        ProcessScan scan = enumerateProcessNames();
        bool exclusive = !ok && isExclusiveAccessErrorText(error);
        OwnershipProbeInputs inputs;
        inputs.processScanComplete = scan.complete;
        inputs.runningProcesses = std::move(scan.names);
        inputs.exclusiveAccessError = exclusive;
        inputs.identityProbeResponded = g_probeOk;
        inputs.probeComplete = scan.complete && (g_probeOk || exclusive);
        OwnershipProbeAssessment assessed = assessOwnershipProbe(inputs);
        g_lastFacts = assessed.facts;
        g_lastEvidence = assessed.evidence;
        g_vendorAppRunning = assessed.primaryApplication;
        if (exclusive) {
            // Real exclusive-access evidence from the probe open:
            // guard enters Safe Mode and stops streaming, no retry.
            core().guard.checkBeforeWrite(
                g_moboId, [&error](const std::string&) {
                    return classifyLockError(false, error);
                });
        }
        if (g_controllerPresent || exclusive) {
            ConflictObservation obs;
            obs.application = assessed.primaryApplication;
            obs.processOrService = assessed.primaryProcess;
            obs.deviceId = g_moboId;
            obs.evidence = assessed.evidence;
            obs.detail = exclusive ? error : std::string();
            core().conflicts.observe(obs);
            core().selection.assessOwnershipWithFacts(
                g_moboId, assessed.facts,
                assessed.primaryApplication.empty()
                    ? "Unknown ownership"
                    : assessed.primaryApplication);
        }
        if (safeMode()) {
            g_selectedChannels.clear();
            g_appliedChannels.clear();
            g_controlActive = false;
            g_status =
                "Safe mode: " +
                (g_lastEvidence ==
                         OwnershipEvidence::ExclusiveAccessConflict
                     ? std::string("another program holds the controller "
                                   "exclusively")
                     : std::string("controller ownership could not be "
                                   "verified")) +
                (g_vendorAppRunning.empty()
                     ? std::string()
                     : " (" + g_vendorAppRunning + " is running)") +
                ", so N/RGB will not send commands. Close the other "
                "RGB program, then press Check again. N/RGB never "
                "closes another program for you.";
        } else if (!g_vendorAppRunning.empty() && g_probeOk) {
            g_status += " " + g_vendorAppRunning +
                        " is running; that alone is not a conflict, "
                        "so control stays available.";
        }
    }
    std::set<std::string> valid;
    if (g_probeOk && g_probe.mainboardLeds > 0) valid.insert("onboard");
    if (g_probeOk)
        for (int i = 1; i <= g_probe.argbChannels; ++i)
            valid.insert("argb" + std::to_string(i));
    for (auto it = g_selectedChannels.begin();
         it != g_selectedChannels.end();) {
        if (!valid.count(*it)) {
            g_appliedChannels.erase(*it);
            it = g_selectedChannels.erase(it);
        } else ++it;
    }
    if (g_selectedChannels.empty()) g_controlActive = false;
}

// SMBIOS baseboard read: urgb/app_session.hpp (shared).

std::vector<RamModuleInfo> detectRam() {
#ifdef _WIN32
    return detectRamModulesWindows();  // SMBIOS read-only, no writes
#else
    return {};  // no SMBIOS reader on this platform: honest empty
#endif
}

// Canonical five compatibility labels only, everywhere.
const char* ramStatusText(RamStatus s) {
    switch (s) {
        case RamStatus::Compatible: return "COMPATIBLE";
        case RamStatus::Verified: return "VERIFIED";
        case RamStatus::DetectedOnly: return "DETECTED ONLY";
        case RamStatus::Unsupported: return "UNSUPPORTED";
    }
    return "UNSUPPORTED";
}
const char* peripheralStatusText(CompatibilityStatus s) {
    return toString(s);
}

// Peripheral control ka sachaa raasta: LampArray collection asal
// mein mili ho to vendor app ke baghair control (COMPATIBLE,
// physical test baaki); Razer par vendor peripheral lighting SDK fallback (Peripheral Lighting Service
// lazmi); warna jo status record ka hai wahi, koi dawa nahi.
struct PeripheralPath {
    bool sdkApply = false;
    bool lampArray = false;
    std::string status;
    std::string controlPath;
};
PeripheralPath peripheralPath(const DeviceRecord& d) {
    PeripheralPath path;
    path.lampArray = d.present &&
        g_lampArrayKeys.count({d.vid, d.pid}) > 0;
    const bool razerSdk =
        d.present && d.vid == RazerRestDriver::kVid;
    path.sdkApply = path.lampArray || razerSdk;
    path.status = path.sdkApply ? "COMPATIBLE"
                                : peripheralStatusText(d.status);
    path.controlPath =
        path.lampArray
            ? "HID LampArray (Windows Dynamic Lighting, no vendor "
              "app needed)"
            : razerSdk ? "vendor peripheral lighting SDK (Peripheral Lighting Service required)"
                       : "";
    return path;
}

// Database mein na hone wala LampArray device bhi hub mein:
// pehchan descriptor se hai, brand list se nahi. Naam mein asal
// kind + VID/PID saaf hai; brand ka dawa nahi kyun ke HID string
// descriptors yahan parhe hi nahi gaye.
void appendGenericLampArrayPeripherals(
    Json::Array& peripherals,
    std::set<std::pair<int, int>>& seenPeripheral) {
    auto hex4 = [](int value) {
        const char* digits = "0123456789ABCDEF";
        std::string out = "0000";
        for (int i = 3; i >= 0; --i) {
            out[i] = digits[value & 0xF];
            value >>= 4;
        }
        return out;
    };
    for (const auto& dev : g_lampArrayDevices) {
        if (!seenPeripheral.insert({dev.vid, dev.pid}).second)
            continue;
        const char* category = lampArrayKindCategory(dev.kind);
        if (!category[0]) continue;
        Json::Object p;
        p["name"] = Json(std::string("LampArray ") +
                         lampArrayKindName(dev.kind) + " (" +
                         hex4(dev.vid) + ":" + hex4(dev.pid) + ", " +
                         std::to_string(dev.lampCount) + " lamps)");
        p["category"] = Json(std::string(category));
        p["present"] = Json(true);
        p["status"] = Json("COMPATIBLE");
        p["sdkApply"] = Json(true);
        p["lampArray"] = Json(true);
        p["controlPath"] =
            Json("HID LampArray (Windows Dynamic Lighting, no "
                 "vendor app needed)");
        peripherals.push_back(Json(p));
    }
}

// Universal engine truth, in-band: independent adapters, board
// profiles (PRIME X570 family COMPATIBLE, never VERIFIED without
// a physical test), protocol selection order, safety contract and
// the P1-P10 roadmap. Detection and controllability stay separate.
Json universalJson() {
    Json::Object universal;
    Json::Array adapters;
    for (const auto& a : universalAdapters()) {
        Json::Object row;
        row["id"] = Json(a.id);
        row["vendor"] = Json(a.vendor);
        row["ecosystem"] = Json(a.ecosystem);
        row["status"] = Json(toString(a.status));
        row["detection"] = Json(a.detection);
        row["controllable"] = Json(a.controllable);
        row["protocol"] = Json(a.protocol);
        row["note"] = Json(a.note);
        adapters.push_back(Json(row));
    }
    // Every merged Neuro module is visible with its honest status:
    // detected hardware stays on top in the UI, the rest is the
    // collapsed catalogue list.
    for (const auto& m : neuro::neuroDriverModules()) {
        Json::Object row;
        row["id"] = Json("neuro-" + m.familyId);
        row["vendor"] = Json(m.manufacturer);
        row["ecosystem"] = Json(m.displayName);
        row["status"] = Json(m.controllableToday ? "VERIFIED" :
            m.state == neuro::OwnDriverState::OfficialSdkClient ? "COMPATIBLE" :
            m.state == neuro::OwnDriverState::UnsupportedScope ? "UNSUPPORTED" : "DETECTED ONLY");
        row["detection"] = Json(false);
        row["controllable"] = Json(m.controllableToday);
        row["protocol"] = Json(m.transport);
        row["note"] = Json(std::string(neuro::toString(m.state)) + " - " + m.mechanism + " Next: " + m.nextStep);
        adapters.push_back(Json(row));
    }
    universal["adapters"] = Json(adapters);
    universal["catalogueModules"] = Json(catalogue::totalModules());
    universal["catalogueSignatures"] = Json(catalogue::totalSignatures());
    universal["motherboardFamilies"] = Json(static_cast<int>(motherboard::families().size()));
    Json::Array profiles;
    for (const auto& profile : boardProfiles()) {
        Json::Object row;
        row["id"] = Json(profile.id);
        row["manufacturer"] = Json(profile.manufacturer);
        row["model"] = Json(profile.model);
        row["controllerType"] = Json(profile.controllerType);
        row["argbHeaders"] = Json(profile.argbHeaders);
        row["rgb12vHeaders"] = Json(profile.rgb12vHeaders);
        row["onboardZones"] = Json(profile.onboardZones);
        row["protocol"] = Json(profile.protocol);
        row["status"] = Json(toString(profile.status));
        row["controllable"] = Json(profile.controllable);
        row["physicalTestVerified"] =
            Json(profile.physicalTestVerified);
        row["note"] = Json(profile.note);
        profiles.push_back(Json(row));
    }
    universal["boardProfiles"] = Json(profiles);
    Json::Object protocol;
    protocol["preference"] = Json(
        "USB HID > verified SMBus > licensed SDK > DETECTED ONLY");
    protocol["blindSmbusWrites"] = Json(false);
    universal["protocolEngine"] = Json(protocol);
    Json::Object safety;
    safety["unknownHardware"] = Json("READ-ONLY / SAFE MODE");
    safety["vendorAppsNeverTerminated"] = Json(true);
    safety["simultaneousWritesPrevented"] = Json(true);
    safety["rollback"] = Json(
        "restore previous confirmed lighting where verified");
    universal["safetyManager"] = Json(safety);
    Json::Array roadmap;
    for (const auto& phase : universalRoadmap()) {
        Json::Object row;
        row["id"] = Json(phase.id);
        row["title"] = Json(phase.title);
        row["status"] = Json(toString(phase.status));
        row["note"] = Json(phase.note);
        roadmap.push_back(Json(row));
    }
    universal["roadmap"] = Json(roadmap);
    return Json(universal);
}

Json gpusJson() {
    Json::Array gpus;
    for (const auto& gpu : detectGpus()) {
        Json::Object row;
        row["name"] = Json(gpu.name);
        row["vendor"] = Json(gpu.vendor);
        row["model"] = Json(gpu.model);
        row["hardwareId"] = Json(gpu.hardwareId);
        row["status"] = Json(gpu.status);
        row["present"] = Json(gpu.present);
        row["controllable"] = Json(gpu.controllable);
        row["rgbVerified"] = Json(gpu.rgbVerified);
        row["note"] = Json(gpu.note);
        gpus.push_back(Json(row));
    }
    return Json(gpus);
}

// Driver activation catalogue for the detect response. One row
// per motherboard family, per own device driver, plus BLOCKED
// RAM/GPU rows. "present" is exact VID/PID presence in the last
// enumerated HID list (a PID of 0 is never present); "active"
// means driver-apply may attempt a write (VERIFIED/EXPERIMENTAL),
// never that a physical test has passed. Motherboard rows report
// the present identity when one matches, otherwise the first
// catalogue identity, otherwise 0/0.
Json driversJson() {
    auto presentInfo = [](uint16_t vid, uint16_t pid)
        -> const HidDeviceInfo* {
        if (!g_enumerationOk || pid == 0) return nullptr;
        const HidDeviceInfo* best = nullptr;
        for (const auto& hid : g_lastEnumerated) {
            if (hid.vid != vid || hid.pid != pid) continue;
            if (!best ||
                hid.featureReportLength > best->featureReportLength ||
                (hid.featureReportLength == best->featureReportLength &&
                 hid.outputReportLength > best->outputReportLength))
                best = &hid;
        }
        return best;
    };
    Json::Array drivers;
    for (const auto& family : motherboard::families()) {
        const HidDeviceInfo* present = nullptr;
        const motherboard::ControllerIdentity* shown = nullptr;
        for (const auto& identity :
             motherboard::identitiesFor(family.id)) {
            if (!shown) shown = &identity;
            if (const HidDeviceInfo* info =
                    presentInfo(identity.vid, identity.pid)) {
                present = info;
                shown = &identity;
                break;
            }
        }
        Json::Object row;
        row["id"] = Json(family.id);
        row["name"] = Json(family.vendor + " motherboard");
        row["family"] = Json("motherboard");
        row["vid"] = Json(shown ? (int)shown->vid : 0);
        row["pid"] = Json(shown ? (int)shown->pid : 0);
        row["present"] = Json(present != nullptr);
        row["state"] = Json(motherboard::stateLabel(family.state));
        row["active"] = Json(family.state !=
                             motherboard::DriverState::PendingCapture);
        row["note"] = Json(family.gateReason);
        Json::Array zones;
        for (const auto& zone : motherboard::zonesFor(
                 family.id,
                 present ? (int)present->featureReportLength : 0))
            zones.push_back(Json(zone.id));
        row["zones"] = Json(zones);
        drivers.push_back(Json(row));
    }
    for (const auto& device : own::deviceDrivers()) {
        Json::Object row;
        row["id"] = Json(device.id);
        row["name"] = Json(device.displayName);
        row["family"] = Json("device");
        row["vid"] = Json((int)device.vid);
        row["pid"] = Json((int)device.pid);
        row["present"] =
            Json(presentInfo(device.vid, device.pid) != nullptr);
        row["state"] = Json(motherboard::stateLabel(device.state));
        row["active"] = Json(device.state !=
                             motherboard::DriverState::PendingCapture);
        row["note"] = Json(device.note);
        Json::Array zones;
        if (device.id == "hp-omen-30l") {
            for (const char* zone : {"logo", "bar", "fan", "cpu",
                                     "bot-fan", "mid-fan", "top-fan"})
                zones.push_back(Json(zone));
        } else {
            // Whole-device zone; driver-apply maps "main" to the
            // empty zone id the device drivers use for the whole
            // device.
            zones.push_back(Json("main"));
        }
        row["zones"] = Json(zones);
        drivers.push_back(Json(row));
    }
    auto blockedRow = [&drivers](const char* id, const char* name,
                                 const char* note) {
        Json::Object row;
        row["id"] = Json(id);
        row["name"] = Json(name);
        row["family"] = Json(id);
        row["vid"] = Json(0);
        row["pid"] = Json(0);
        row["present"] = Json(false);
        row["state"] = Json("BLOCKED");
        row["active"] = Json(false);
        row["note"] = Json(note);
        row["zones"] = Json(Json::Array{});
        drivers.push_back(Json(row));
    };
    blockedRow("ram", "RAM lighting",
               "BLOCKED: RAM lighting writes are refused. The "
               "memory bus also carries module identity data, so "
               "no write path is active; RAM stays detection "
               "only.");
    blockedRow("gpu", "GPU lighting",
               "BLOCKED: GPU lighting writes are refused. The "
               "lighting bus is shared with power and thermal "
               "control, so no write path is active; GPUs stay "
               "detection only.");
    return Json(drivers);
}

Json detectResponse() {
    const bool wasStreaming = core().boardLighting->streaming();
    core().boardLighting->stopStreaming();
    scanAndProbe();
    if (wasStreaming)
        g_status += " Streaming was stopped for detection; apply "
                    "again to restart it.";
    g_detectedOnce = true;
    // Detection is the protocol's explicit re-check, so it carries
    // the Win32 Check Again semantics: an ownership safe mode
    // clears only on verified-free evidence (no RGB vendor app
    // running and the controller identity probe answering), the
    // device stays deselected, and nothing resumes on its own.
    // A motherboard halt or a tripped device never clears here;
    // the core's checkAgain refuses both.
    if (!halted() && g_probeOk &&
        g_lastEvidence == OwnershipEvidence::VerifiedFree)
        core().resetGuard(g_moboId);
    if (!halted() && (safeMode() || core().ownership.hasConflict(g_moboId)) &&
        core().selection.checkAgainWithFacts(g_moboId, g_lastFacts)) {
        core().conflicts.clear(g_moboId);
        g_selectedChannels.clear();
        g_appliedChannels.clear();
        g_controlActive = false;
        g_status = "Ownership is verified free and safe mode is "
                   "cleared; nothing is selected until you apply. " +
                   (g_probeOk
                        ? "Controller detected with " +
                              std::to_string(g_probe.argbChannels) +
                              (g_probe.argbChannels == 1
                                   ? " ARGB header."
                                   : " ARGB headers.")
                        : std::string("The controller was not detected."));
    }
    Json::Object root;
    root["ok"] = Json(true);
    root["version"] = Json(kVersion);
    root["protocolVersion"] = Json(backendProtocolVersion());
    root["controllerPresent"] = Json(g_controllerPresent);
    root["probeOk"] = Json(g_probeOk);
    root["firmware"] = Json(g_probeOk ? g_probe.firmware : std::string());
    root["argbChannels"] = Json(g_probeOk ? g_probe.argbChannels : 0);

    // Explicit controllable capability (0.14.2): detection alone is
    // never proof of a writable path. Channels are listed only when
    // the controller identity probe verified (probeOk) and control
    // is neither in ownership safe mode nor halted. Onboard is
    // listed only when the probe counted mainboard LEDs; a board
    // with none exposes just its ARGB headers. Otherwise the array
    // is empty and every header reports controllable:false, so the
    // UI cannot enable Apply from detection alone.
    const bool capability = g_probeOk && !safeMode() && !halted();
    Json::Array controllableChannels;
    for (const auto& channel : controllableChannelsFor(
             g_probeOk, safeMode(), halted(), g_probe.mainboardLeds,
             g_probe.argbChannels))
        controllableChannels.push_back(Json(channel));
    root["controllableChannels"] = Json(controllableChannels);

    Json::Array headers;
    if (g_probeOk) {
        for (int i = 1; i <= g_probe.argbChannels; ++i) {
            Json::Object h;
            h["key"] = Json("argb" + std::to_string(i));
            h["label"] = Json("ARGB Header " + std::to_string(i));
            h["configuredLeds"] = Json(
                i - 1 < (int)g_probe.headerConfiguredLeds.size()
                    ? g_probe.headerConfiguredLeds[i - 1] : 0);
            h["maxLeds"] = Json(
                i - 1 < (int)g_probe.headerMaxLeds.size()
                    ? g_probe.headerMaxLeds[i - 1] : 0);
            h["controllable"] = Json(capability);
            h["status"] = Json(capability ? "VERIFIED"
                                          : "DETECTED ONLY");
            headers.push_back(Json(h));
        }
    }
    root["headers"] = Json(headers);

    Json::Object motherboard;
    motherboard["present"] = Json(g_controllerPresent);
    const BaseboardInfo baseboard = motherboardBaseboard();
    motherboard["manufacturer"] = Json(baseboard.manufacturer);
    motherboard["model"] = Json(baseboard.model);
    // Naming only: vendor classification never grants control.
    motherboard["vendor"] = Json(classifyMotherboardVendor(
        baseboard.manufacturer, baseboard.model));
    motherboard["onboardLeds"] =
        Json(g_probeOk ? g_probe.mainboardLeds : 0);
    // 12V RGB headers: counted by the probe when it succeeds
    // (0 when the probe fails), but no 12V write is verified, so
    // the status stays detected-only and the UI keeps them grey.
    motherboard["rgb12vHeaders"] =
        Json(g_probeOk ? g_probe.rgbHeaders : 0);
    motherboard["rgb12vStatus"] = Json(rgb12vStatusText());
    motherboard["status"] = Json(g_probeOk ? "VERIFIED"
                                 : g_controllerPresent
                                     ? "DETECTED ONLY"
                                     : "NOT VERIFIED");
    root["motherboard"] = Json(motherboard);

    Json::Array vendors;
    for (const auto& v : motherboardVendorSupport()) {
        Json::Object row;
        row["name"] = Json(v.name);
        row["status"] = Json(v.status);
        row["note"] = Json(v.note);
        vendors.push_back(Json(row));
    }
    root["vendors"] = Json(vendors);

    Json::Array ramBrands;
    for (const auto& b : ramBrandSupport()) {
        Json::Object row;
        row["brand"] = Json(b.brand);
        row["family"] = Json(b.family);
        row["status"] = Json(b.status);
        row["note"] = Json(b.note);
        ramBrands.push_back(Json(row));
    }
    root["ramBrands"] = Json(ramBrands);

    Json::Array ram;
    for (const auto& m : detectRam()) {
        Json::Object r;
        r["locator"] = Json(m.locator);
        r["manufacturer"] = Json(m.manufacturer);
        r["partNumber"] = Json(m.partNumber);
        r["capacityMb"] = Json((int)m.capacityMb);
        r["brand"] = Json(toString(m.brand));
        r["status"] = Json(ramStatusText(m.status));
        r["rgbCapable"] = Json(m.rgbCapable);
        r["statusNote"] = Json(m.statusNote);
        ram.push_back(Json(r));
    }
    root["ram"] = Json(ram);

    // Known mouse/keyboard records (present or not, honestly
    // flagged) plus any exact-identified peripheral the scan
    // actually found. Unknown HID hardware has no proven
    // category and is never listed as a peripheral.
    Json::Array peripherals;
    std::set<std::pair<int, int>> seenPeripheral;
    for (const auto& d : g_lastDevices) {
        if (d.category != "mouse" && d.category != "keyboard" &&
            d.category != "headset" && d.category != "mousepad")
            continue;
        if (!seenPeripheral.insert({d.vid, d.pid}).second) continue;
        Json::Object p;
        std::string name = trim(d.manufacturer + " " + d.model);
        p["name"] = Json(name.empty() ? d.model : name);
        p["category"] = Json(d.category);
        p["present"] = Json(d.present);
        const PeripheralPath path = peripheralPath(d);
        p["status"] = Json(path.status);
        p["sdkApply"] = Json(path.sdkApply);
        p["lampArray"] = Json(path.lampArray);
        p["controlPath"] = Json(path.controlPath);
        peripherals.push_back(Json(p));
    }
    appendGenericLampArrayPeripherals(peripherals, seenPeripheral);
    root["peripherals"] = Json(peripherals);

    Json::Object conflict;
    conflict["safeMode"] = Json(safeMode());
    conflict["vendorApp"] = Json(g_vendorAppRunning);
    conflict["message"] = Json(
        safeMode() ? g_status
        : !g_vendorAppRunning.empty() && g_probeOk
            ? g_vendorAppRunning +
                  " is running; that alone is not a conflict, so "
                  "control stays available."
            : std::string());
    root["conflict"] = Json(conflict);

    root["statusMessage"] = Json(g_status);

    Json::Array effects;
    for (const auto& e : boardLightingEffects()) effects.push_back(Json(e.name));
    effects.push_back(Json("custom"));  // via custom-apply / profiles
    effects.push_back(Json("custom-rainbow"));
    effects.push_back(Json("multi-colour"));
    effects.push_back(Json("comet"));
    effects.push_back(Json("gradient"));
    effects.push_back(Json("color-cycle"));
    for (const char* e : {"aurora-drift","meteor-rain","ocean-pulse","aurora","plasma","fire","ocean","nebula","comet-tail","ember-glow","crystal-rain","solar-flare","forest-mist","velvet-night"}) effects.push_back(Json(e));
    effects.push_back(Json("per-led"));
    root["effects"] = Json(effects);
    root["gpus"] = gpusJson();
    root["drivers"] = driversJson();
    root["universal"] = universalJson();
    return Json(root);
}


// ---- read-only protocol views + ownership release (v1.0.0) ----
// These reuse the exact facts the last detection pass gathered.
// The first call runs that same read-only pass; later calls report
// the cached facts until "detect" refreshes them. None of them
// sends a lighting command, closes a vendor app, or clears a
// motherboard halt / ownership safe mode.

void ensureDetected() {
    if (!g_detectedOnce) {
        scanAndProbe();
        g_detectedOnce = true;
    }
}

Json::Object protocolRoot() {
    Json::Object root;
    root["ok"] = Json(true);
    root["version"] = Json(kVersion);
    root["protocolVersion"] = Json(backendProtocolVersion());
    root["error"] = Json("");
    return root;
}

Json operationsJson() {
    Json::Array ops;
    for (const auto& op : backendOperations()) ops.push_back(Json(op));
    // driver-apply is implemented in this backend file; list it
    // here so ping/getCapabilities stay honest about the protocol.
    ops.push_back(Json("driver-apply"));
    return Json(ops);
}

Json controllableJson() {
    Json::Array channels;
    for (const auto& channel : controllableChannelsFor(
             g_probeOk, safeMode(), halted(), g_probe.mainboardLeds,
             g_probe.argbChannels))
        channels.push_back(Json(channel));
    return Json(channels);
}

Json vendorsJson() {
    Json::Array vendors;
    for (const auto& v : motherboardVendorSupport()) {
        Json::Object row;
        row["name"] = Json(v.name);
        row["status"] = Json(v.status);
        row["note"] = Json(v.note);
        vendors.push_back(Json(row));
    }
    return Json(vendors);
}

Json ramBrandsJson() {
    Json::Array ramBrands;
    for (const auto& b : ramBrandSupport()) {
        Json::Object row;
        row["brand"] = Json(b.brand);
        row["family"] = Json(b.family);
        row["status"] = Json(b.status);
        row["note"] = Json(b.note);
        ramBrands.push_back(Json(row));
    }
    return Json(ramBrands);
}

Json effectsJson() {
    Json::Array effects;
    for (const auto& e : boardLightingEffects()) {
        const BoardLightingEffectCapabilities caps =
            boardLightingEffectCapabilities(e.name);
        Json::Object row;
        row["name"] = Json(e.name);
        row["usesColor"] = Json(caps.usesColor);
        row["usesGradient"] = Json(caps.usesGradient);
        row["brightnessApplies"] = Json(caps.brightnessApplies);
        // Speed is real where the software renderer runs; static /
        // off / music have no speed byte and none is claimed.
        row["speedVerified"] = Json(caps.speedVerified);
        row["saturationApplies"] = Json(caps.saturationApplies);
        row["illuminationApplies"] = Json(caps.illuminationApplies);
        row["directionApplies"] = Json(caps.directionApplies);
        row["brightnessHardware"] = Json(caps.brightnessHardware);
        row["streamed"] = Json(caps.streamed);
        row["hardwareSide"] = Json(caps.hardwareSide);
        // True only after visual confirmation on real hardware.
        row["visuallyVerified"] = Json(e.tested);
        effects.push_back(Json(row));
    }
    for (const char* software :
         {"custom", "custom-rainbow", "multi-colour", "comet",
          "gradient", "color-cycle", "per-led"}) {
        const BoardLightingEffectCapabilities caps =
            boardLightingEffectCapabilities(software);
        Json::Object row;
        row["name"] = Json(software);
        row["usesColor"] = Json(caps.usesColor);
        row["usesGradient"] = Json(caps.usesGradient);
        row["brightnessApplies"] = Json(caps.brightnessApplies);
        row["speedVerified"] = Json(caps.speedVerified);
        row["saturationApplies"] = Json(caps.saturationApplies);
        row["illuminationApplies"] = Json(caps.illuminationApplies);
        row["directionApplies"] = Json(caps.directionApplies);
        row["brightnessHardware"] = Json(caps.brightnessHardware);
        row["streamed"] = Json(caps.streamed);
        row["hardwareSide"] = Json(caps.hardwareSide);
        row["visuallyVerified"] = Json(false);
        effects.push_back(Json(row));
    }
    return Json(effects);
}

Json conflictJson() {
    Json::Object conflict;
    conflict["safeMode"] = Json(safeMode());
    conflict["halted"] = Json(halted());
    conflict["vendorApp"] = Json(g_vendorAppRunning);
    conflict["ownershipEvidence"] = Json(toString(g_lastEvidence));
    conflict["message"] = Json(
        safeMode() ? g_status
        : !g_vendorAppRunning.empty() && g_probeOk
            ? g_vendorAppRunning +
                  " is running; that alone is not a conflict, so "
                  "control stays available."
            : std::string());
    return Json(conflict);
}

Json handleGetCapabilities() {
    ensureDetected();
    Json::Object root = protocolRoot();
    root["operations"] = operationsJson();
    root["controllerPresent"] = Json(g_controllerPresent);
    root["probeOk"] = Json(g_probeOk);
    root["controllableChannels"] = controllableJson();
    root["effects"] = effectsJson();
    root["vendors"] = vendorsJson();
    root["ramBrands"] = ramBrandsJson();
    root["rgb12vStatus"] = Json(rgb12vStatusText());
    // Safety contract, stated in-band so no client has to guess:
    // RAM/SMBus writes do not exist, no vendor SDK is bundled, and
    // only the verified ASUS HID controller can receive commands.
    Json::Object safety;
    safety["ramWrite"] = Json(false);
    safety["smbusWrite"] = Json(false);
    safety["vendorSdkBundled"] = Json(false);
    safety["kernelDriver"] = Json(false);
    safety["vendorAppsNeverClosed"] = Json(true);
    root["safety"] = Json(safety);
    root["universal"] = universalJson();
    return Json(root);
}

Json handleGetDevices() {
    ensureDetected();
    Json::Object root = protocolRoot();
    root["controllerPresent"] = Json(g_controllerPresent);
    root["probeOk"] = Json(g_probeOk);
    root["firmware"] = Json(g_probeOk ? g_probe.firmware : std::string());
    root["argbChannels"] = Json(g_probeOk ? g_probe.argbChannels : 0);
    root["controllableChannels"] = controllableJson();
    const bool capability = g_probeOk && !safeMode() && !halted();
    Json::Array headers;
    if (g_probeOk) {
        for (int i = 1; i <= g_probe.argbChannels; ++i) {
            Json::Object h;
            h["key"] = Json("argb" + std::to_string(i));
            h["label"] = Json("ARGB Header " + std::to_string(i));
            h["configuredLeds"] = Json(
                i - 1 < (int)g_probe.headerConfiguredLeds.size()
                    ? g_probe.headerConfiguredLeds[i - 1] : 0);
            h["maxLeds"] = Json(
                i - 1 < (int)g_probe.headerMaxLeds.size()
                    ? g_probe.headerMaxLeds[i - 1] : 0);
            h["controllable"] = Json(capability);
            h["status"] = Json(capability ? "VERIFIED"
                                          : "DETECTED ONLY");
            headers.push_back(Json(h));
        }
    }
    root["headers"] = Json(headers);
    root["gpus"] = gpusJson();
    Json::Object motherboard;
    motherboard["present"] = Json(g_controllerPresent);
    const BaseboardInfo baseboard = motherboardBaseboard();
    motherboard["manufacturer"] = Json(baseboard.manufacturer);
    motherboard["model"] = Json(baseboard.model);
    motherboard["vendor"] = Json(classifyMotherboardVendor(
        baseboard.manufacturer, baseboard.model));
    motherboard["onboardLeds"] =
        Json(g_probeOk ? g_probe.mainboardLeds : 0);
    motherboard["rgb12vHeaders"] =
        Json(g_probeOk ? g_probe.rgbHeaders : 0);
    motherboard["rgb12vStatus"] = Json(rgb12vStatusText());
    motherboard["status"] = Json(g_probeOk ? "VERIFIED"
                                 : g_controllerPresent
                                     ? "DETECTED ONLY"
                                     : "NOT VERIFIED");
    root["motherboard"] = Json(motherboard);
    Json::Array ram;
    for (const auto& m : detectRam()) {
        Json::Object r;
        r["locator"] = Json(m.locator);
        r["manufacturer"] = Json(m.manufacturer);
        r["partNumber"] = Json(m.partNumber);
        r["capacityMb"] = Json((int)m.capacityMb);
        r["brand"] = Json(toString(m.brand));
        r["status"] = Json(ramStatusText(m.status));
        r["rgbCapable"] = Json(m.rgbCapable);
        r["statusNote"] = Json(m.statusNote);
        ram.push_back(Json(r));
    }
    root["ram"] = Json(ram);
    Json::Array peripherals;
    std::set<std::pair<int, int>> seenPeripheral;
    for (const auto& d : g_lastDevices) {
        if (d.category != "mouse" && d.category != "keyboard" &&
            d.category != "headset" && d.category != "mousepad")
            continue;
        if (!seenPeripheral.insert({d.vid, d.pid}).second) continue;
        Json::Object per;
        std::string name = trim(d.manufacturer + " " + d.model);
        per["name"] = Json(name.empty() ? d.model : name);
        per["category"] = Json(d.category);
        per["present"] = Json(d.present);
        const PeripheralPath path = peripheralPath(d);
        per["status"] = Json(path.status);
        per["sdkApply"] = Json(path.sdkApply);
        per["lampArray"] = Json(path.lampArray);
        per["controlPath"] = Json(path.controlPath);
        peripherals.push_back(Json(per));
    }
    appendGenericLampArrayPeripherals(peripherals, seenPeripheral);
    root["peripherals"] = Json(peripherals);
    root["statusMessage"] = Json(g_status);
    return Json(root);
}

Json handleGetEffects() {
    Json::Object root = protocolRoot();
    root["effects"] = effectsJson();
    return Json(root);
}

Json handleGetStatus() {
    Json::Object root = protocolRoot();
    root["detectedOnce"] = Json(g_detectedOnce);
    root["controllerPresent"] = Json(g_controllerPresent);
    root["probeOk"] = Json(g_probeOk);
    root["controlActive"] = Json(g_controlActive);
    root["halted"] = Json(halted());
    root["safeMode"] = Json(safeMode());
    Json::Array selected, applied;
    for (const auto& c : g_selectedChannels) selected.push_back(Json(c));
    for (const auto& c : g_appliedChannels) applied.push_back(Json(c));
    root["selectedChannels"] = Json(selected);
    root["appliedChannels"] = Json(applied);
    root["streaming"] = Json(core().boardLighting->streaming());
    root["streamingEffect"] = Json(core().boardLighting->streamingEffect());
    root["streamGeneration"] =
        Json((int)core().boardLighting->streamGeneration());
    root["controllableChannels"] = controllableJson();
    root["statusMessage"] = Json(g_status);
    return Json(root);
}

// Read-only diagnostics snapshot for support: measured counters
// and state only. Sends no lighting command, opens no device, and
// never clears a halt/safe mode. Log lines are the local memory
// ring (already control-character sanitised by the logger).
Json handleGetDiagnostics() {
    Json::Object root = protocolRoot();
    root["uptimeSeconds"] = Json((double)std::chrono::duration_cast<
                                  std::chrono::seconds>(
                                  std::chrono::steady_clock::now() -
                                  g_processStart)
                                  .count());
    root["detectedOnce"] = Json(g_detectedOnce);
    root["controllerPresent"] = Json(g_controllerPresent);
    root["probeOk"] = Json(g_probeOk);
    root["firmware"] = Json(g_probe.firmware);
    root["argbChannels"] = Json(g_probe.argbChannels);
    root["mainboardLeds"] = Json(g_probe.mainboardLeds);
    root["halted"] = Json(halted());
    root["safeMode"] = Json(safeMode());
    root["vendorAppRunning"] = Json(g_vendorAppRunning);
    root["streaming"] = Json(core().boardLighting->streaming());
    root["streamingEffect"] = Json(core().boardLighting->streamingEffect());
    root["streamGeneration"] =
        Json((double)core().boardLighting->streamGeneration());
    root["streamError"] = Json(core().boardLighting->streamError());
    root["sentPackets"] =
        Json((double)core().boardLighting->sentPacketCount());
    root["suppressedApplies"] =
        Json((double)core().boardLighting->suppressedApplyCount());
    root["commandsReceived"] =
        Json((double)g_commandsReceived.load());
    root["commandsAnswered"] =
        Json((double)g_commandsAnswered.load());
    root["commandsSuperseded"] =
        Json((double)g_commandsSuperseded.load());
    root["commandsCancelled"] =
        Json((double)g_commandsCancelled.load());
    root["commandsTimedOut"] =
        Json((double)g_commandsTimedOut.load());
    root["queueDepth"] = Json((double)g_queueDepth.load());
    root["logDropped"] = Json((double)core().logger.droppedCount());
    root["logCancelled"] =
        Json((double)core().logger.cancelledCount());
    root["logQueued"] = Json((double)core().logger.queuedLines());
    Json::Array recent;
    for (const auto& line : core().logger.recentEntries(20))
        recent.push_back(Json(line));
    root["recentLog"] = Json(recent);
    root["hardwareCommandSent"] = Json(false);
    return Json(root);
}

// Lazy research catalogue: constructed (and the file parsed) only
// on the first getResearchCatalog request, never at startup. The
// candidate paths mirror loadDeviceDatabase()'s search order.
std::unique_ptr<LazyResearchCatalog> g_researchCatalog;
Json handleGetResearchCatalog() {
    if (!g_researchCatalog) {
        const std::vector<fs::path> candidates = {
            g_exeDir / "data" / "research-catalog.json",
            g_exeDir / "research-catalog.json",
            g_exeDir / ".." / "data" / "research-catalog.json",
            fs::path("data") / "research-catalog.json",
            fs::path("..") / "data" / "research-catalog.json",
            fs::path("research-catalog.json"),
        };
        fs::path chosen = candidates.front();
        for (const auto& path : candidates) {
            std::error_code ec;
            if (fs::is_regular_file(path, ec)) { chosen = path; break; }
        }
        g_researchCatalog =
            std::make_unique<LazyResearchCatalog>(chosen);
    }
    const auto& entries = g_researchCatalog->entries();
    Json::Object root = protocolRoot();
    if (g_researchCatalog->failed()) {
        root["ok"] = Json(false);
        root["error"] = Json(g_researchCatalog->error());
    }
    root["count"] = Json((double)entries.size());
    Json::Array rows;
    for (const auto& e : entries) {
        Json::Object row;
        row["manufacturer"] = Json(e.manufacturer);
        row["ecosystem"] = Json(e.ecosystem);
        Json::Array categories;
        for (const auto& c : e.categories)
            categories.push_back(Json(c));
        row["categories"] = Json(categories);
        row["connection"] = Json(e.connection);
        row["status"] = Json(toString(e.status));
        row["researchNote"] = Json(e.researchNote);
        rows.push_back(Json(row));
    }
    root["entries"] = Json(rows);
    root["hardwareCommandSent"] = Json(false);
    return Json(root);
}

Json handleGetConflicts() {
    ensureDetected();
    Json::Object root = protocolRoot();
    root["conflict"] = conflictJson();
    return Json(root);
}

Json handleReleaseOwnership() {
    // Local state only: cancel anything queued, drop the ownership
    // selection and forget applied channels. No lighting command
    // is sent (the lights stay exactly as they are - release is
    // not restore and never RGB off), no vendor app is touched,
    // and a motherboard halt / safe mode is NOT cleared here.
    core().boardLighting->stopStreaming();
    const int cancelled = core().drivers.cancelQueued(g_moboId);
    std::string warning;
    core().ownership.deselect(g_moboId, warning);
    core().boardLighting->setSelectedChannels({});
    g_selectedChannels.clear();
    g_appliedChannels.clear();
    g_controlActive = false;
    Json::Object root = protocolRoot();
    root["released"] = Json(true);
    root["cancelledQueuedWrites"] = Json(cancelled);
    root["hardwareCommandSent"] = Json(false);
    root["halted"] = Json(halted());
    root["safeMode"] = Json(safeMode());
    root["message"] = Json(
        "Ownership released locally; no lighting command was sent "
        "and the current lighting was left as it is.");
    return Json(root);
}

// ---- apply / restore ----

struct ChannelRequest {
    std::vector<std::string> channels;  // request order, de-duplicated
    std::string error;
};

bool validChannelKey(const std::string& key) {
    if (key == "onboard") return true;
    if (key.rfind("argb", 0) != 0 || key.size() <= 4 || key.size() > 6)
        return false;
    if (key[4] == '0') return false;  // canonical: argb1, not argb01
    for (size_t i = 4; i < key.size(); ++i)
        if (!std::isdigit((unsigned char)key[i])) return false;
    int n = std::stoi(key.substr(4));
    return n >= 1 && n <= 64;
}

ChannelRequest parseChannels(const Json& req) {
    ChannelRequest out;
    const Json* channels = req.find("channels");
    if (!channels || !channels->isArray() || channels->asArray().empty()) {
        out.error = "No lighting channel is selected, so nothing was sent.";
        return out;
    }
    std::set<std::string> seen;
    for (const auto& c : channels->asArray()) {
        if (c.type() != Json::Type::String || !validChannelKey(c.asString())) {
            out.error = "Unknown channel \"" +
                        (c.type() == Json::Type::String ? c.asString()
                                                        : std::string("?")) +
                        "\", so nothing was sent.";
            out.channels.clear();
            return out;
        }
        if (seen.insert(c.asString()).second)
            out.channels.push_back(c.asString());
    }
    return out;
}

bool parseColor(const std::string& text, RgbColor& out) {
    std::string s = trim(text);
    if (!s.empty() && s[0] == '#') s = s.substr(1);
    if (s.size() != 6) return false;
    for (char c : s)
        if (!std::isxdigit((unsigned char)c)) return false;
    auto byteAt = [&](size_t i) {
        return (uint8_t)std::stoi(s.substr(i, 2), nullptr, 16);
    };
    out = {byteAt(0), byteAt(2), byteAt(4)};
    return true;
}

// Neuro Engine SDK (apna SDK, 2026-12-13): registry aur capture
// workbench. Dono read-only hain â€” hardware ko koi command nahi
// jata. Registry har brand ke apne driver module ki asal halat
// batati hai; analyze apne device ke captures ka tajziya karta hai.
Json handleNeuroSdk() {
    Json::Array modules;
    for (const neuro::NeuroDriverModule& m : neuro::neuroDriverModules()) {
        Json::Object row;
        row["familyId"] = Json(m.familyId);
        row["name"] = Json(m.displayName);
        row["manufacturer"] = Json(m.manufacturer);
        Json::Array categories;
        for (const std::string& c : m.categories) categories.push_back(Json(c));
        row["categories"] = Json(categories);
        row["transport"] = Json(m.transport);
        row["state"] = Json(std::string(neuro::toString(m.state)));
        row["risk"] = Json(std::string(neuro::toString(m.risk)));
        row["vendorAppRequired"] = Json(m.vendorAppRequired);
        row["controllableToday"] = Json(m.controllableToday);
        row["mechanism"] = Json(m.mechanism);
        row["nextStep"] = Json(m.nextStep);
        row["danger"] = Json(m.danger);
        modules.push_back(Json(row));
    }
    const neuro::NeuroSdkSummary s = neuro::neuroSdkSummary();
    Json::Object summary;
    summary["total"] = Json(s.total);
    summary["verifiedOwn"] = Json(s.verifiedOwn);
    summary["officialSdkClient"] = Json(s.officialSdkClient);
    summary["captureReady"] = Json(s.captureReady);
    summary["detectionOnly"] = Json(s.detectionOnly);
    summary["blockedDangerous"] = Json(s.blockedDangerous);
    summary["unsupportedScope"] = Json(s.unsupportedScope);
    summary["controllableToday"] = Json(s.controllableToday);
    Json::Object root;
    root["ok"] = Json(true);
    root["sdk"] = Json("Neuro Engine SDK");
    root["summary"] = Json(summary);
    root["modules"] = Json(modules);
    root["hardwareCommandSent"] = Json(false);
    root["error"] = Json("");
    return Json(root);
}

bool parseHexBytes(const std::string& text, std::vector<uint8_t>& out) {
    std::string s;
    for (char c : text)
        if (!std::isspace((unsigned char)c) && c != ':' && c != '-')
            s += c;
    if (s.size() < 2 || s.size() % 2 != 0 || s.size() > 8192) return false;
    for (char c : s)
        if (!std::isxdigit((unsigned char)c)) return false;
    out.clear();
    for (size_t i = 0; i < s.size(); i += 2)
        out.push_back((uint8_t)std::stoi(s.substr(i, 2), nullptr, 16));
    return true;
}

Json handleNeuroAnalyze(const Json& req) {
    auto refuse = [](const std::string& error) {
        Json::Object root;
        root["ok"] = Json(false);
        root["hardwareCommandSent"] = Json(false);
        root["error"] = Json(error);
        return Json(root);
    };
    const Json* samplesJson = req.find("samples");
    if (!samplesJson || !samplesJson->isArray())
        return refuse("samples array chahiye: [{label, color, hex}, ...]");
    if (samplesJson->asArray().size() > 64)
        return refuse("samples zyada hain (max 64)");
    std::vector<neuro::CaptureSample> samples;
    for (const Json& item : samplesJson->asArray()) {
        if (!item.isObject()) return refuse("har sample object hona chahiye");
        neuro::CaptureSample sample;
        const Json* label = item.find("label");
        if (label && label->type() == Json::Type::String)
            sample.label = label->asString();
        const Json* color = item.find("color");
        if (color && color->type() == Json::Type::String) {
            if (!parseColor(color->asString(), sample.requested))
                return refuse("color #RRGGBB hona chahiye");
            sample.hasColour = true;
        }
        const Json* hex = item.find("hex");
        if (!hex || hex->type() != Json::Type::String ||
            !parseHexBytes(hex->asString(), sample.bytes))
            return refuse("hex bytes sahi nahi hain (even hex, max 4096 bytes)");
        samples.push_back(std::move(sample));
    }
    const neuro::CaptureAnalysis analysis = neuro::analyzeCaptures(samples);
    Json::Object root;
    root["ok"] = Json(analysis.ok);
    root["hardwareCommandSent"] = Json(false);
    root["error"] = Json(analysis.error);
    if (analysis.ok) {
        root["packetLength"] = Json((int)analysis.packetLength);
        Json::Array roles;
        for (neuro::ByteRole role : analysis.roles)
            roles.push_back(Json(std::string(neuro::toString(role))));
        root["roles"] = Json(roles);
        root["colourOrder"] = Json(analysis.colourOrder);
        root["constantBytes"] = Json(analysis.constantBytes);
        root["colourBytes"] = Json(analysis.colourBytes);
        root["checksumBytes"] = Json(analysis.checksumBytes);
        root["unknownChangingBytes"] = Json(analysis.unknownChangingBytes);
        Json::Array warnings;
        for (const std::string& w : analysis.warnings)
            warnings.push_back(Json(w));
        root["warnings"] = Json(warnings);
        const neuro::PacketTemplate tmpl =
            neuro::buildTemplate(analysis, samples[0]);
        root["templateValid"] = Json(tmpl.valid);
        root["templateError"] = Json(tmpl.error);
    }
    return Json(root);
}

bool parsePercent(const Json& req, const char* key, int fallback, int& out,
                  std::string& error) {
    const Json* v = req.find(key);
    if (!v) { out = fallback; return true; }
    if (v->type() != Json::Type::Number ||
        std::floor(v->asNumber()) != v->asNumber() ||
        v->asNumber() < 0 || v->asNumber() > 100) {
        error = std::string(key) + " must be a whole number from 0 to 100, "
                "so nothing was sent.";
        return false;
    }
    out = (int)v->asNumber();
    return true;
}

bool parseRange(const Json& req, const char* key, int fallback,
                int lo, int hi, int& out, std::string& error) {
    const Json* v = req.find(key);
    if (!v) { out = fallback; return true; }
    if (v->type() != Json::Type::Number ||
        !std::isfinite(v->asNumber()) ||
        std::floor(v->asNumber()) != v->asNumber() ||
        v->asNumber() < lo || v->asNumber() > hi) {
        error = std::string(key) + " must be a whole number from " +
                std::to_string(lo) + " to " + std::to_string(hi) +
                ", so nothing was sent.";
        return false;
    }
    out = (int)v->asNumber();
    return true;
}

template <typename T>
bool parseColourEngine(const Json& req, T& target,
                       std::string& error) {
    return parseRange(req, "hueShift", 0, 0, 360, target.hueShift,
                      error) &&
           parsePercent(req, "colourSaturation", 50,
                        target.colourSaturation, error) &&
           parsePercent(req, "colourLightness", 50,
                        target.colourLightness, error) &&
           parseRange(req, "gamma", 100, 50, 150, target.gamma,
                      error) &&
           parseRange(req, "redGain", 100, 50, 150, target.redGain,
                      error) &&
           parseRange(req, "greenGain", 100, 50, 150,
                      target.greenGain, error) &&
           parseRange(req, "blueGain", 100, 50, 150, target.blueGain,
                      error);
}

Json applyResponse(bool ok, const std::vector<std::string>& applied,
                   const std::string& error,
                   const std::vector<std::string>& skipped = {}) {
    Json::Object root;
    root["ok"] = Json(ok);
    Json::Array channels;
    for (const auto& c : applied) channels.push_back(Json(c));
    root["appliedChannels"] = Json(channels);
    Json::Array skippedChannels;
    for (const auto& c : skipped) skippedChannels.push_back(Json(c));
    root["skippedChannels"] = Json(skippedChannels);
    root["error"] = Json(error);
    root["safeMode"] = Json(safeMode());
    root["halted"] = Json(halted());
    root["streaming"] = Json(core().boardLighting->streaming());
    root["streamingEffect"] = Json(core().boardLighting->streamingEffect());
    return Json(root);
}

// Defined below; gatedApply re-checks it at the gate so a stream
// failure that lands while a request is being parsed still halts
// control before that request can write.
void processStreamFailure();

// Shared gate for apply and restore, mirroring the Win32 app's
// applyCurrent() / restoreChannels(): halt and safe mode refuse
// first, the controller must be probe-verified and present, a
// vendor RGB app that appeared after the last detection pauses
// control instead of being fought, and only then does the
// selection/ownership/safety gate in the core see the command.
Json gatedApply(const std::vector<std::string>& channels,
                const EffectSettings& settings, bool isRestore) {
    processStreamFailure();
    if (!g_detectedOnce) {
        // Apply before any detection: run the same read-only pass
        // first, so the gate judges real presence/ownership facts
        // instead of an empty session.
        scanAndProbe();
        g_detectedOnce = true;
    }
    if (halted()) {
        core().boardLighting->stopStreaming();
        return applyResponse(
            false, {},
            "Control has stopped for motherboard safety. Nothing will "
            "be sent until the issue is fixed and the backend is "
            "restarted.");
    }
    if (safeMode()) {
        core().boardLighting->stopStreaming();
        return applyResponse(
            false, {},
            "Safe mode: controller ownership could not be verified, "
            "so nothing was sent. Close the other RGB program, then "
            "run detection again. N/RGB never closes another program "
            "for you.");
    }
    if (!controllerUsable()) {
        return applyResponse(
            false, {},
            g_controllerPresent
                ? "The controller reply could not be verified, so no "
                  "command was sent."
                : "The motherboard RGB controller was not found, so no "
                  "command was sent.");
    }
    // A channel with no lights (onboard zone absent on this board,
    // or a header the probe did not find) is skipped on its own;
    // it must never block the channels that do have lights. Only
    // when nothing selected can receive a command is this a
    // failure, and then the reason says exactly that.
    std::vector<std::string> effectiveChannels;
    std::vector<std::string> skippedChannels;
    for (const auto& key : channels) {
        bool hasLights = key == "onboard"
                             ? g_probe.mainboardLeds > 0
                             : std::stoi(key.substr(4)) <=
                                   g_probe.argbChannels;
        (hasLights ? effectiveChannels : skippedChannels).push_back(key);
    }
    if (effectiveChannels.empty()) {
        return applyResponse(
            false, {},
            "None of the selected channels has lights on this "
            "motherboard (no onboard lights were detected), so "
            "nothing was sent.",
            skippedChannels);
    }
    // Conflict guard pre-write lock probe (real HID open, no
    // report sent): a device held exclusively by another lighting
    // controller refuses here, streaming stops, Safe Mode enters,
    // and nothing is retried against it. Generic warning only.
    {
        GuardDecision decision = core().guardBeforeWrite(g_moboId);
        if (!decision.allowed) {
            if (decision.enteredSafeMode) {
                g_selectedChannels.clear();
                g_appliedChannels.clear();
                g_controlActive = false;
            }
            return applyResponse(
                false, {},
                decision.warning +
                    " Nothing was sent. Close the other lighting "
                    "software, then run detection again (Check "
                    "Again). N/RGB never closes another program "
                    "for you.",
                skippedChannels);
        }
    }
    // Vendor-app re-check on every apply: an app that started
    // after the last detection must not be fought over the
    // controller. One that was already running then is not by
    // itself a conflict. The other program is never closed.
    {
        ProcessScan scan = enumerateProcessNames();
        if (scan.complete) {
            OwnershipProbeInputs inputs;
            inputs.processScanComplete = true;
            inputs.runningProcesses = scan.names;
            inputs.identityProbeResponded = g_probeOk;
            inputs.probeComplete = g_probeOk;
            OwnershipProbeAssessment assessed =
                assessOwnershipProbe(inputs);
            // Generic categories only (hash-matched, nobody named):
            // an external or motherboard lighting controller pauses
            // motherboard apply; peripheral/fan/memory categories do
            // not own this controller.
            static const std::set<std::string> kMotherboardApps = {
                "External Lighting Controller",
                "Motherboard Lighting Service"};
            if (!assessed.primaryApplication.empty() &&
                kMotherboardApps.count(assessed.primaryApplication)) {
                g_vendorAppRunning = assessed.primaryApplication;
                g_selectedChannels.clear();
                g_appliedChannels.clear();
                g_controlActive = false;
                core().boardLighting->stopStreaming();
                core().boardLighting->setSelectedChannels({});
                return applyResponse(
                    false, {},
                    assessed.primaryApplication +
                        " is running, so N/RGB paused control "
                        "instead of fighting over the controller. "
                        "Close it, then apply yourself. Nothing "
                        "was sent.");
            }
        }
    }
    if (!core().selection.isActive(g_moboId)) {
        std::string reason;
        if (!core().selection.select(g_moboId, reason))
            return applyResponse(false, {},
                                 englishReason(reason) +
                                     " Nothing was sent.");
    }
    std::set<std::string> channelSet(effectiveChannels.begin(),
                                     effectiveChannels.end());
    core().boardLighting->setSelectedChannels(channelSet);
    std::string error;
    const bool applied = isRestore
        ? core().selection.restoreEffect(g_moboId, error)
        : core().selection.applyEffect(g_moboId, settings, error);
    if (!applied) {
        // The core has already stopped control on a real failure
        // (safe mode / motherboard halt). Mirror it honestly:
        // selection cleared, no automatic retry.
        g_controlActive = false;
        std::string message = englishReason(error);
        if (halted() || safeMode()) {
            g_selectedChannels.clear();
            g_appliedChannels.clear();
            message += halted()
                ? " All control has stopped and nothing will be sent "
                  "again until the backend is restarted."
                : " This device is paused in safe mode; run "
                  "detection again once the issue is fixed.";
        }
        return applyResponse(false, {}, message, skippedChannels);
    }
    // "off" is a real lighting command (EC35 mode 0x00 on exactly
    // the listed channels), but afterwards those channels are not
    // "applied/synced" and control is not active on them -- same
    // bookkeeping as restore, so getStatus never reports synced
    // lighting while the lights are off. The response still lists
    // the channels that received the off command.
    if (isRestore || settings.effect == "off") {
        for (const auto& key : effectiveChannels) {
            g_appliedChannels.erase(key);
            g_selectedChannels.erase(key);
        }
        if (g_selectedChannels.empty()) g_controlActive = false;
        if (settings.effect == "off" && g_appliedChannels.empty())
            g_hasLastSettings = false;
        // Partial restore stopped the stream; restart it on the
        // channels that remain synced with the last settings.
        if (isRestore && !g_appliedChannels.empty() &&
            g_hasLastSettings) {
            std::set<std::string> remaining = g_appliedChannels;
            core().boardLighting->setSelectedChannels(remaining);
            std::string restartError;
            if (!core().selection.applyEffect(g_moboId, g_lastSettings,
                                              restartError)) {
                g_appliedChannels.clear();
                g_selectedChannels.clear();
                g_controlActive = false;
                return applyResponse(
                    false, effectiveChannels,
                    "Restored, but the remaining channels could not "
                    "restart their effect: " +
                        englishReason(restartError),
                    skippedChannels);
            }
            g_selectedChannels = remaining;
            g_controlActive = true;
        }
    } else {
        g_selectedChannels = channelSet;
        for (const auto& key : effectiveChannels) g_appliedChannels.insert(key);
        g_controlActive = true;
        g_lastSettings = settings;
        g_hasLastSettings = true;
    }
    // Applied-state record for the guard (our own settings; the
    // ASUS path has no lighting read-back, so no behaviour
    // observation is ever fed from this).
    core().recordApplied(g_moboId, settings, effectiveChannels);
    return applyResponse(true, effectiveChannels, "",
                         skippedChannels);
}

bool parseStops(const Json& req, bool required,
                std::vector<RgbColor>& stops, std::string& error);

Json handleApply(const Json& req) {
    ChannelRequest parsed = parseChannels(req);
    if (!parsed.error.empty())
        return applyResponse(false, {}, parsed.error);

    EffectSettings settings;
    const Json* effect = req.find("effect");
    if (!effect)
        return applyResponse(
            false, {},
            "Effect is missing, so nothing was sent.");
    if (effect) {
        if (effect->type() != Json::Type::String ||
            (!findBoardLightingEffect(effect->asString()) &&
             !effectUsesGradient(effect->asString()) &&
             !isSoftwareAnimatedEffect(effect->asString())))
            return applyResponse(
                false, {},
                "That effect is not verified for this controller, so "
                "nothing was sent.");
        settings.effect = effect->asString();
    }
    const Json* color = req.find("color");
    if (!color && effectUsesColour(settings.effect) &&
        !effectUsesGradient(settings.effect))
        return applyResponse(
            false, {},
            "Colour is missing, so nothing was sent.");
    if (color) {
        if (color->type() != Json::Type::String ||
            !parseColor(color->asString(), settings.color))
            return applyResponse(
                false, {},
                "Colour must be in #RRGGBB form, so nothing was sent.");
    }
    std::string error;
    if (effectUsesGradient(settings.effect) &&
        !parseStops(req, true, settings.customStops, error))
        return applyResponse(false, {}, error);
    if (!parsePercent(req, "brightness", 100, settings.brightness,
                      error) ||
        !parsePercent(req, "speed", 50, settings.speed, error) ||
        !parsePercent(req, "saturation", 100, settings.saturation,
                      error) ||
        !parsePercent(req, "illumination", 50,
                      settings.illumination, error) ||
        !parseColourEngine(req, settings, error))
        return applyResponse(false, {}, error);
    {
        const Json* direction = req.find("direction");
        if (direction) {
            if (direction->type() != Json::Type::String ||
                (direction->asString() != "forward" &&
                 direction->asString() != "reverse"))
                return applyResponse(
                    false, {},
                    "Direction must be forward or reverse, so "
                    "nothing was sent.");
            settings.direction = direction->asString();
        } else {
            settings.direction = "forward";
        }
    }
    // Speed/saturation/illumination reach the hardware through the
    // streaming renderer for animated effects and through the EC36
    // colour for firmware effects; no unverified byte is sent.
    return gatedApply(parsed.channels, settings, false);
}

// Peripheral apply: pehle HID LampArray (documented standard,
// vendor app nahi chahiye), Razer ho aur LampArray na mile/fail
// ho to official vendor peripheral lighting SDK fallback (Peripheral Lighting Service lazmi). Sirf
// present device, sirf static/off. Dono raaste fail hon to dono
// wajahen saaf, fake success kabhi nahi. Motherboard gate se
// alag hai kyun ke ye us controller ko chhoota hi nahi.
Json handlePeripheralApply(const Json& req) {
    const Json* category = req.find("category");
    const Json* effect = req.find("effect");
    if (!category || category->type() != Json::Type::String ||
        !effect || effect->type() != Json::Type::String)
        return applyResponse(false, {},
                             "Peripheral category/effect missing hai, "
                             "so nothing was sent.");
    const std::string cat = category->asString();
    if (cat == "ram")
        return applyResponse(
            false, {},
            "RAM lighting has no documented direct path: Corsair "
            "modules need vendor peripheral lighting service and its SDK, and N/RGB never writes "
            "SMBus by guesswork, so nothing was sent.");
    if (cat != "keyboard" && cat != "mouse" && cat != "headset" &&
        cat != "mousepad")
        return applyResponse(false, {},
                             "Ye peripheral category apply ke liye "
                             "supported nahi hai, so nothing was "
                             "sent.");
    EffectSettings settings;
    settings.effect = effect->asString();
    if (settings.effect != "static" && settings.effect != "off" &&
        settings.effect != "none")
        return applyResponse(false, {},
                             "Peripheral par sirf static/off "
                             "implement hai, so nothing was sent.");
    const Json* color = req.find("color");
    if (color) {
        if (color->type() != Json::Type::String ||
            !parseColor(color->asString(), settings.color))
            return applyResponse(
                false, {},
                "Colour must be in #RRGGBB form, so nothing was sent.");
    }
    std::string error;
    if (!parsePercent(req, "brightness", 100, settings.brightness, error))
        return applyResponse(false, {}, error);
    // Fresh scan on every peripheral apply: an unplugged device
    // must not keep answering from a stale record.
    scanAndProbe();
    g_detectedOnce = true;
    // Is category ka present device: LampArray wala pehle, phir
    // Razer (SDK fallback), phir koi bhi present record taake
    // inkaar ki wajah exact device par ho.
    const DeviceRecord* found = nullptr;
    for (const auto& d : g_lastDevices) {
        if (!d.present || d.category != cat) continue;
        if (!found) found = &d;
        if (g_lampArrayKeys.count({d.vid, d.pid})) { found = &d; break; }
        if (d.vid == RazerRestDriver::kVid) found = &d;
    }
    // Database record na ho lekin LampArray device asal mein
    // maujood ho (koi bhi brand) to usi par apply: pehchan
    // descriptor se hai, brand list se nahi.
    DeviceRecord generic;
    if (!found ||
        !g_lampArrayKeys.count({found->vid, found->pid})) {
        for (const auto& dev : g_lampArrayDevices) {
            if (cat != lampArrayKindCategory(dev.kind)) continue;
            generic.vid = (uint16_t)dev.vid;
            generic.pid = (uint16_t)dev.pid;
            generic.category = cat;
            generic.present = true;
            generic.status = CompatibilityStatus::Compatible;
            found = &generic;
            break;
        }
    }
    if (!found)
        return applyResponse(false, {},
                             "Is category ka device detect nahi "
                             "hua, so nothing was sent.");
    {
        int sameCategory = 0;
        for (const auto& d : g_lastDevices)
            if (d.present && d.category == cat) ++sameCategory;
        if (sameCategory > 1 &&
            !g_lampArrayKeys.count({found->vid, found->pid}))
            return applyResponse(
                false, {},
                "More than one " + cat +
                    " is connected and N/RGB cannot tell which one "
                    "you mean, so nothing was sent.");
    }
    std::string lampError;
    {
        LampArrayDriver lampArray(core().transport);
        if (lampArray.apply(*found, settings, lampError))
            return applyResponse(
                true, {"peripheral-" + cat}, "");
    }
    if (found->vid == RazerRestDriver::kVid) {
        static RazerRestDriver razerDriver;
        std::string sdkError;
        if (razerDriver.apply(*found, settings, sdkError))
            return applyResponse(
                true, {"peripheral-" + cat}, "");
        return applyResponse(
            false, {},
            englishReason(lampError) + " vendor peripheral lighting SDK fallback: " +
                englishReason(sdkError));
    }
    return applyResponse(false, {}, englishReason(lampError));
}

// ---- experimental driver activation ----
//
// One gated write path for EXPERIMENTAL motherboard families and
// own device drivers. The order is deliberate: request shape,
// driver state and both confirmations are judged before any
// device is opened, so every refusal up to the lock probe sends
// zero writes and opens nothing. Then the halt / safe-mode checks
// mirror gatedApply, HID is enumerated fresh, the identity must
// match exactly, and the conflict guard's lock probe is the real
// session open (a locked device enters guard safe mode and is
// never retried). Packets are built by the driver module and sent
// in order through the HID transport; the first transport error
// stops the write with no retry and no save-to-flash anywhere.
Json driverApplyResponse(bool ok, const std::string& driverId,
                         const std::string& message,
                         int packetsSent = 0) {
    Json::Object root;
    root["ok"] = Json(ok);
    Json::Array applied;
    if (ok) applied.push_back(Json(driverId));
    root["applied"] = Json(applied);
    root["message"] = Json(message);
    root["error"] = Json(ok ? std::string() : message);
    root["packetsSent"] = Json(packetsSent);
    root["hardwareCommandSent"] = Json(packetsSent > 0);
    return Json(root);
}

Json handleDriverApply(const Json& req) {
    auto refuse = [](const std::string& driverId,
                     const std::string& message) {
        return driverApplyResponse(false, driverId, message);
    };
    const Json* driverIdJson = req.find("driverId");
    if (!driverIdJson ||
        driverIdJson->type() != Json::Type::String ||
        driverIdJson->asString().empty() ||
        driverIdJson->asString().size() > 64)
        return refuse("", "driverId is missing, so nothing was sent.");
    const std::string driverId = driverIdJson->asString();

    std::string zoneId;
    if (const Json* zone = req.find("zoneId")) {
        if (zone->type() != Json::Type::String ||
            zone->asString().size() > 64)
            return refuse(driverId,
                          "zoneId must be a short string, so nothing "
                          "was sent.");
        zoneId = zone->asString();
    }
    std::string effect = "static";
    if (const Json* effectJson = req.find("effect")) {
        if (effectJson->type() != Json::Type::String ||
            effectJson->asString().empty() ||
            effectJson->asString().size() > 32)
            return refuse(driverId,
                          "effect must be a short string, so nothing "
                          "was sent.");
        effect = effectJson->asString();
        for (char c : effect)
            if (!std::islower((unsigned char)c) &&
                !std::isdigit((unsigned char)c) && c != '-')
                return refuse(driverId,
                              "effect must use lowercase letters, "
                              "digits and dashes, so nothing was "
                              "sent.");
    }
    RgbColor color{0, 0, 0};
    if (const Json* colorJson = req.find("color")) {
        if (colorJson->type() != Json::Type::String ||
            !parseColor(colorJson->asString(), color))
            return refuse(driverId,
                          "Colour must be in #RRGGBB form, so "
                          "nothing was sent.");
    } else if (effect != "off") {
        return refuse(driverId,
                      "Colour is missing, so nothing was sent.");
    }
    std::string error;
    int brightness = 100, speed = 50, ledCount = 0;
    if (!parsePercent(req, "brightness", 100, brightness, error) ||
        !parsePercent(req, "speed", 50, speed, error) ||
        !parseRange(req, "ledCount", 0, 0, 1024, ledCount, error))
        return refuse(driverId, error);
    bool ownerPresentConfirmed = false, experimentalOptIn = false;
    auto boolField = [&req, &driverId, &refuse](const char* key,
                                                 bool& out,
                                                 Json& refusal) {
        const Json* value = req.find(key);
        if (!value) { out = false; return true; }
        if (value->type() != Json::Type::Bool) {
            refusal = refuse(driverId,
                             std::string(key) +
                                 " must be true or false, so "
                                 "nothing was sent.");
            return false;
        }
        out = value->asBool();
        return true;
    };
    Json boolRefusal;
    if (!boolField("ownerPresentConfirmed", ownerPresentConfirmed,
                   boolRefusal) ||
        !boolField("experimentalOptIn", experimentalOptIn, boolRefusal))
        return boolRefusal;

    if (driverId == "ram")
        return refuse(driverId,
                      "BLOCKED: RAM lighting writes are refused. "
                      "The memory bus also carries module identity "
                      "data, so no write path is active and nothing "
                      "was sent.");
    if (driverId == "gpu")
        return refuse(driverId,
                      "BLOCKED: GPU lighting writes are refused. "
                      "The lighting bus is shared with power and "
                      "thermal control, so no write path is active "
                      "and nothing was sent.");
    const motherboard::Family* family =
        motherboard::findFamily(driverId);
    const own::DeviceDriverInfo* device =
        family ? nullptr : own::findDeviceDriver(driverId);
    if (!family && !device)
        return refuse(driverId,
                      "Unknown driver \"" + driverId +
                          "\", so nothing was sent.");
    const motherboard::DriverState state =
        family ? family->state : device->state;
    const std::string note = family ? family->gateReason : device->note;
    if (state == motherboard::DriverState::PendingCapture)
        return refuse(driverId,
                      "PENDING CAPTURE: this driver has no "
                      "established packet facts for the exact "
                      "device, so it refuses instead of inventing "
                      "bytes. " +
                          note + " Nothing was sent.");
    if (family && state == motherboard::DriverState::Verified)
        return refuse(driverId,
                      "This motherboard driver is VERIFIED and "
                      "uses the existing apply command with "
                      "channels; driver-apply sent nothing.");
    if (state == motherboard::DriverState::Experimental &&
        (!ownerPresentConfirmed || !experimentalOptIn))
        return refuse(driverId,
                      "EXPERIMENTAL driver: both "
                      "ownerPresentConfirmed and experimentalOptIn "
                      "must be true before any write, so nothing "
                      "was sent.");

    // Halt / safe-mode checks mirroring gatedApply, plus this
    // driver's own guard safe mode from an earlier lock probe.
    processStreamFailure();
    if (halted()) {
        core().boardLighting->stopStreaming();
        return refuse(driverId,
                      "Control has stopped for motherboard "
                      "safety. Nothing will be sent until the "
                      "issue is fixed and the backend is "
                      "restarted.");
    }
    if (safeMode()) {
        core().boardLighting->stopStreaming();
        return refuse(driverId,
                      "Safe mode: controller ownership could not "
                      "be verified, so nothing was sent. Close "
                      "the other RGB program, then run detection "
                      "again. N/RGB never closes another program "
                      "for you.");
    }
    if (core().guard.isInSafeMode(driverId))
        return refuse(driverId,
                      "Safe mode: this device was held by "
                      "another lighting controller, so nothing "
                      "was sent and nothing is retried. Close "
                      "the other lighting software, then restart "
                      "the backend to re-check.");
    if (!core().transport)
        return refuse(driverId,
                      "HID transport is not available on this "
                      "platform, so nothing was sent.");

    std::vector<HidDeviceInfo> enumerated;
    try {
        enumerated = core().transport->enumerate();
    } catch (...) {
        return refuse(driverId,
                      "HID enumeration failed, so nothing was "
                      "sent.");
    }
    // Exact identity match only. Among collections of the same
    // device, prefer the one declaring the longest feature
    // report (the motherboard variant signal), then the longest
    // output report.
    const HidDeviceInfo* chosen = nullptr;
    for (const auto& hid : enumerated) {
        const bool exact =
            family ? motherboard::matchIdentity(driverId, hid.vid,
                                                hid.pid) != nullptr
                   : device->pid != 0 && hid.vid == device->vid &&
                         hid.pid == device->pid;
        if (!exact) continue;
        if (!chosen ||
            hid.featureReportLength > chosen->featureReportLength ||
            (hid.featureReportLength == chosen->featureReportLength &&
             hid.outputReportLength > chosen->outputReportLength))
            chosen = &hid;
    }
    if (!chosen) {
        auto hex4 = [](int value) {
            const char* digits = "0123456789ABCDEF";
            std::string out = "0000";
            for (int i = 3; i >= 0; --i) {
                out[i] = digits[value & 0xF];
                value >>= 4;
            }
            return out;
        };
        std::string identityText = "a catalogue identity";
        if (device)
            identityText = hex4(device->vid) + ":" + hex4(device->pid);
        return refuse(driverId,
                      "The exact device (" + identityText +
                          ") was not found in the HID "
                          "enumeration, so nothing was sent.");
    }
    if (family) {
        const auto zones = motherboard::zonesFor(
            driverId, (int)chosen->featureReportLength);
        if (!motherboard::findZone(zones, zoneId))
            return refuse(driverId,
                          "Zone \"" + zoneId +
                              "\" is not a zone of this controller "
                              "variant, so nothing was sent.");
    }

    // Conflict-guard lock probe: the real session open. A locked
    // device refuses here, enters guard safe mode, and is never
    // retried; the opened session is the one the write uses.
    std::unique_ptr<IHidSession> session;
    std::string openError;
    const HidDeviceInfo target = *chosen;
    GuardDecision decision = core().guard.checkBeforeWrite(
        driverId, [&](const std::string&) {
            session = core().transport->open(target, openError);
            return classifyLockError(session != nullptr, openError);
        });
    if (!decision.allowed)
        return refuse(driverId,
                      decision.warning +
                          " Nothing was sent." +
                          (decision.enteredSafeMode
                               ? " Close the other lighting "
                                 "software, then restart the "
                                 "backend to re-check. N/RGB never "
                                 "closes another program for you."
                               : ""));
    if (!session)
        return refuse(driverId,
                      "The device could not be opened (" +
                          (openError.empty()
                               ? std::string("no reason reported")
                               : openError) +
                          "), so nothing was sent.");

    // No concurrent streamed frames while this write runs.
    core().boardLighting->stopStreaming();
    motherboard::HidMotherboardTransport transport(*session);
    motherboard::ApplyResult result;
    if (family) {
        motherboard::LightingRequest request;
        request.zoneId = zoneId;
        request.effect = effect;
        request.color = color;
        request.brightness = brightness;
        request.speed = speed;
        request.ledCount = ledCount;
        motherboard::ApplyOptions options;
        options.ownerPresentConfirmed = ownerPresentConfirmed;
        result = motherboard::applyLighting(
            driverId, target.vid, target.pid,
            (int)target.featureReportLength, request, options,
            transport);
    } else {
        own::ColourRequest request;
        // "main" is the whole-device zone name in the drivers
        // array; device drivers use the empty zone id for it.
        request.zoneId = zoneId == "main" ? "" : zoneId;
        request.effect = effect;
        request.color = color;
        request.brightness = brightness;
        request.speed = speed;
        request.ownerPresentConfirmed = ownerPresentConfirmed;
        result = own::applyDevice(driverId, target.vid, target.pid,
                                  request, transport);
    }
    if (!result.ok)
        return driverApplyResponse(
            false, driverId,
            result.reason.empty()
                ? "The driver write failed; stopped with no retry."
                : result.reason,
            result.packetsSent);
    const std::string message =
        state == motherboard::DriverState::Experimental
            ? "EXPERIMENTAL driver applied to " + driverId + ". " +
                  result.reason +
                  " Physical test pending: confirm the result on "
                  "the hardware before treating this driver as "
                  "verified."
            : "VERIFIED driver applied to " + driverId + ". " +
                  result.reason;
    return driverApplyResponse(true, driverId, message,
                               result.packetsSent);
}

Json handleSetLedCount(const Json& req) {
    ChannelRequest parsed = parseChannels(req);
    if (!parsed.error.empty() || parsed.channels.size() != 1)
        return applyResponse(false, {},
                             "Pick exactly one header, so nothing "
                             "was changed.");
    std::string error;
    int count = 0;
    if (!parseRange(req, "count", 0, 1, 120, count, error))
        return applyResponse(false, {}, error);
    if (!core().boardLighting->setHeaderLedCount(parsed.channels[0], count))
        return applyResponse(
            false, {},
            "That LED count is outside this header's limit, so "
            "nothing was changed.");
    return applyResponse(true, parsed.channels, "");
}

Json handleRestore(const Json& req) {
    ChannelRequest parsed = parseChannels(req);
    if (!parsed.error.empty())
        return applyResponse(false, {}, parsed.error);
    // Firmware default: rainbow on exactly the listed channels.
    EffectSettings rainbow;
    rainbow.effect = "rainbow";
    rainbow.color = {255, 255, 255};
    rainbow.brightness = 100;
    rainbow.speed = 50;
    rainbow.saturation = 100;
    rainbow.illumination = 50;
    rainbow.direction = "forward";
    return gatedApply(parsed.channels, rainbow, true);
}

// Gradient stops from a request's "colors" array. Every malformed
// shape is refused here, before the safety gate, so a bad UI
// request can never trip the motherboard halt.
bool parseStops(const Json& req, bool required,
                std::vector<RgbColor>& stops, std::string& error) {
    stops.clear();
    const Json* colors = req.find("colors");
    if (!colors) {
        if (required)
            error = "Custom colours are missing: send 2 to 8 stops "
                    "in \"colors\", so nothing was sent.";
        return !required;
    }
    if (!colors->isArray() || colors->asArray().size() < 2 ||
        colors->asArray().size() > 8) {
        error = "Custom colours must be 2 to 8 stops in \"colors\", "
                "so nothing was sent.";
        return false;
    }
    for (const auto& c : colors->asArray()) {
        RgbColor stop;
        if (c.type() != Json::Type::String ||
            !parseColor(c.asString(), stop)) {
            error = "Every custom colour stop must be in #RRGGBB "
                    "form, so nothing was sent.";
            stops.clear();
            return false;
        }
        stops.push_back(stop);
    }
    return true;
}

Json handleCustomApply(const Json& req) {
    ChannelRequest parsed = parseChannels(req);
    if (!parsed.error.empty())
        return applyResponse(false, {}, parsed.error);
    EffectSettings settings;
    settings.effect = "custom";
    const Json* effect = req.find("effect");
    if (effect) {
        if (effect->type() != Json::Type::String ||
            !effectUsesGradient(effect->asString()))
            return applyResponse(
                false, {},
                "That gradient effect is not verified for this "
                "controller, so nothing was sent.");
        settings.effect = effect->asString();
    }
    std::string error;
    if (!parseStops(req, true, settings.customStops, error))
        return applyResponse(false, {}, error);
    settings.color = settings.customStops.front();
    if (!parsePercent(req, "brightness", 100, settings.brightness,
                      error) ||
        !parsePercent(req, "speed", 50, settings.speed, error) ||
        !parsePercent(req, "saturation", 100, settings.saturation,
                      error) ||
        !parsePercent(req, "illumination", 50,
                      settings.illumination, error) ||
        !parseColourEngine(req, settings, error))
        return applyResponse(false, {}, error);
    {
        const Json* direction = req.find("direction");
        if (direction) {
            if (direction->type() != Json::Type::String ||
                (direction->asString() != "forward" &&
                 direction->asString() != "reverse"))
                return applyResponse(
                    false, {},
                    "Direction must be forward or reverse, so "
                    "nothing was sent.");
            settings.direction = direction->asString();
        } else {
            settings.direction = "forward";
        }
    }
    return gatedApply(parsed.channels, settings, false);
}

// ---- profiles ----

fs::path profileDataDir() {
    if (const char* env = std::getenv("NRGB_DATA_DIR"))
        if (*env) return fs::path(env);
    return g_exeDir;
}

std::string hexOf(RgbColor c) {
    char buf[8];
    std::snprintf(buf, sizeof(buf), "#%02X%02X%02X", c.r, c.g, c.b);
    return buf;
}

Json profileJson(const BackendProfile& p) {
    Json::Object obj;
    obj["name"] = Json(p.name);
    Json::Array channels;
    for (const auto& c : p.channels) channels.push_back(Json(c));
    obj["channels"] = Json(channels);
    obj["effect"] = Json(p.effect);
    obj["color"] = Json(hexOf(p.color));
    Json::Array colors;
    for (const auto& c : p.colors) colors.push_back(Json(hexOf(c)));
    obj["colors"] = Json(colors);
    obj["brightness"] = Json(p.brightness);
    obj["speed"] = Json(p.speed);
    obj["saturation"] = Json(p.saturation);
    obj["illumination"] = Json(p.illumination);
    obj["hueShift"] = Json(p.hueShift);
    obj["colourSaturation"] = Json(p.colourSaturation);
    obj["colourLightness"] = Json(p.colourLightness);
    obj["gamma"] = Json(p.gamma);
    obj["redGain"] = Json(p.redGain);
    obj["greenGain"] = Json(p.greenGain);
    obj["blueGain"] = Json(p.blueGain);
    return Json(obj);
}

Json profileError(const std::string& error) {
    Json::Object root;
    root["ok"] = Json(false);
    root["error"] = Json(error);
    return Json(root);
}

bool requestProfileName(const Json& req, std::string& name,
                        std::string& error) {
    const Json* value = req.find("name");
    if (!value || value->type() != Json::Type::String) {
        error = "Profile name is missing; nothing was done.";
        return false;
    }
    name = value->asString();
    return validateBackendProfileName(name, error);
}

Json handleProfileSave(const Json& req) {
    BackendProfile profile;
    std::string error;
    if (!requestProfileName(req, profile.name, error))
        return profileError(error);
    ChannelRequest parsed = parseChannels(req);
    if (!parsed.error.empty()) return profileError(parsed.error);
    profile.channels = parsed.channels;
    const Json* effect = req.find("effect");
    if (effect) {
        if (effect->type() != Json::Type::String)
            return profileError(
                "Effect must be a name; profile was not saved.");
        profile.effect = effect->asString();
    }
    const Json* color = req.find("color");
    if (color &&
        (color->type() != Json::Type::String ||
         !parseColor(color->asString(), profile.color)))
        return profileError(
            "Colour must be in #RRGGBB form; profile was not saved.");
    if (!parseStops(req, effectUsesGradient(profile.effect),
                    profile.colors, error))
        return profileError(error + " Profile was not saved.");
    if (!parsePercent(req, "brightness", 100, profile.brightness,
                      error) ||
        !parsePercent(req, "speed", 50, profile.speed, error) ||
        !parsePercent(req, "saturation", 100, profile.saturation,
                      error) ||
        !parsePercent(req, "illumination", 50,
                      profile.illumination, error) ||
        !parseColourEngine(req, profile, error))
        return profileError(error + " Profile was not saved.");
    BackendProfileStore store(profileDataDir());
    if (!store.save(profile, error)) return profileError(error);
    Json::Object root;
    root["ok"] = Json(true);
    root["profile"] = profileJson(profile);
    root["error"] = Json("");
    return Json(root);
}

Json handleProfileList() {
    BackendProfileStore store(profileDataDir());
    std::vector<BackendProfile> profiles;
    std::string error;
    if (!store.list(profiles, error)) return profileError(error);
    Json::Array array;
    for (const auto& p : profiles) array.push_back(profileJson(p));
    Json::Object root;
    root["ok"] = Json(true);
    root["profiles"] = Json(array);
    root["error"] = Json("");
    return Json(root);
}

Json handleProfileLoad(const Json& req) {
    std::string name, error;
    if (!requestProfileName(req, name, error))
        return profileError(error);
    BackendProfileStore store(profileDataDir());
    BackendProfile profile;
    if (!store.load(name, profile, error)) return profileError(error);
    Json::Object root;
    root["ok"] = Json(true);
    root["profile"] = profileJson(profile);
    root["error"] = Json("");
    return Json(root);
}

Json handleProfileApply(const Json& req) {
    std::string name, error;
    if (!requestProfileName(req, name, error))
        return applyResponse(false, {}, error);
    BackendProfileStore store(profileDataDir());
    BackendProfile profile;
    if (!store.load(name, profile, error))
        return applyResponse(false, {}, error);
    EffectSettings settings;
    settings.effect = profile.effect;
    settings.color = profile.color;
    settings.customStops = profile.colors;
    settings.brightness = profile.brightness;
    settings.speed = profile.speed;
    settings.saturation = profile.saturation;
    settings.illumination = profile.illumination;
    settings.hueShift = profile.hueShift;
    settings.colourSaturation = profile.colourSaturation;
    settings.colourLightness = profile.colourLightness;
    settings.gamma = profile.gamma;
    settings.redGain = profile.redGain;
    settings.greenGain = profile.greenGain;
    settings.blueGain = profile.blueGain;
    {
        const Json* direction = req.find("direction");
        if (direction) {
            if (direction->type() != Json::Type::String ||
                (direction->asString() != "forward" &&
                 direction->asString() != "reverse"))
                return applyResponse(
                    false, {},
                    "Direction must be forward or reverse, so "
                    "nothing was sent.");
            settings.direction = direction->asString();
        } else {
            settings.direction = "forward";
        }
    }
    // Same gate as apply/custom-apply: halt, safe mode, verified
    // controller, vendor-app re-check. A profile never bypasses it.
    Json response = gatedApply(profile.channels, settings, false);
    Json::Object root = response.asObject();
    root["profile"] = profileJson(profile);
    return Json(root);
}

Json handleProfileDelete(const Json& req) {
    std::string name, error;
    if (!requestProfileName(req, name, error))
        return profileError(error);
    BackendProfileStore store(profileDataDir());
    if (!store.remove(name, error)) return profileError(error);
    Json::Object root;
    root["ok"] = Json(true);
    root["deleted"] = Json(name);
    root["error"] = Json("");
    return Json(root);
}

Json handleStreamStop() {
    const bool wasStreaming = core().boardLighting->streaming();
    core().boardLighting->stopStreaming();
    Json::Object root = protocolRoot();
    root["streaming"] = Json(false);
    root["wasStreaming"] = Json(wasStreaming);
    root["hardwareCommandSent"] = Json(false);
    root["message"] = Json(
        wasStreaming
            ? "Streaming stopped; the last frame stays lit and no "
              "lighting command was sent."
            : "Nothing was streaming; no lighting command was sent.");
    return Json(root);
}

// Turn a recorded streaming HID failure into the safety halt.
// Runs on the protocol thread at the start of every request; the
// worker already stopped itself with no retry.
void processStreamFailure() {
    if (!g_streamFailed.exchange(false)) return;
    std::string message;
    {
        std::lock_guard<std::mutex> lock(g_streamFailMutex);
        message = g_streamFailMessage;
        g_streamFailMessage.clear();
    }
    // Stop any stream that started in the race window between the
    // worker's failure and this request: the halt below promises
    // nothing will be sent again, so a live worker must not keep
    // streaming EC40 frames underneath it.
    core().boardLighting->stopStreaming();
    core().boardLighting->clearStreamError();
    core().selection.noteStreamFailure(g_moboId, message);
    g_selectedChannels.clear();
    g_appliedChannels.clear();
    g_controlActive = false;
    g_status =
        "Control has stopped for motherboard safety: a streaming "
        "write failed (" +
        message +
        "). Nothing will be sent again until the backend is "
        "restarted.";
}

Json errorResponse(const std::string& error) {
    Json::Object root;
    root["ok"] = Json(false);
    root["error"] = Json(error);
    return Json(root);
}

Json handleRequest(const std::string& line) {
    Json req;
    std::string parseError;
    if (!Json::parse(line, req, parseError) || !req.isObject())
        return errorResponse("Request was not a JSON object; nothing "
                             "was done.");
    const Json* cmd = req.find("cmd");
    if (!cmd || cmd->type() != Json::Type::String)
        return errorResponse("Request has no \"cmd\"; nothing was done.");
    const std::string& name = cmd->asString();
    processStreamFailure();
    if (name == "ping") {
        Json::Object root;
        root["ok"] = Json(true);
        root["version"] = Json(kVersion);
        root["protocolVersion"] = Json(backendProtocolVersion());
        root["operations"] = operationsJson();
        return Json(root);
    }
    if (name == "getCapabilities") return handleGetCapabilities();
    if (name == "getDevices") return handleGetDevices();
    if (name == "getEffects") return handleGetEffects();
    if (name == "getStatus") return handleGetStatus();
    if (name == "getDiagnostics") return handleGetDiagnostics();
    if (name == "getResearchCatalog") return handleGetResearchCatalog();
    if (name == "getConflicts") return handleGetConflicts();
    if (name == "releaseOwnership") return handleReleaseOwnership();
    if (name == "stream-stop") return handleStreamStop();
    if (name == "detect") return detectResponse();
    if (name == "apply") return handleApply(req);
    if (name == "peripheral-apply") return handlePeripheralApply(req);
    if (name == "driver-apply") return handleDriverApply(req);
    if (name == "neuro-sdk") return handleNeuroSdk();
    if (name == "neuro-analyze") return handleNeuroAnalyze(req);
    if (name == "restore") return handleRestore(req);
    if (name == "set-led-count") return handleSetLedCount(req);
    if (name == "custom-apply") return handleCustomApply(req);
    if (name == "profile-save") return handleProfileSave(req);
    if (name == "profile-list") return handleProfileList();
    if (name == "profile-load") return handleProfileLoad(req);
    if (name == "profile-apply") return handleProfileApply(req);
    if (name == "profile-delete") return handleProfileDelete(req);
    return errorResponse("Unknown command \"" + name +
                         "\"; nothing was done.");
}

}  // namespace

int main(int argc, char** argv) {
    g_exeDir = executableDirectory(argc > 0 ? argv[0] : "");
    g_core = std::make_unique<Core>();
    core().drivers.addDriver(core().boardLighting);
    {
        std::string logError;
        core().logger.setPath(
            (g_exeDir / "nrgb-backend.log").string(), logError);
    }
    loadDatabase();
    core().boardLighting->setSelectedChannels({});
    // Streaming worker failure -> atomic flag only (see
    // processStreamFailure). No stdout from the worker thread.
    core().boardLighting->setStreamErrorCallback(
        [](const std::string& message) {
            {
                std::lock_guard<std::mutex> lock(g_streamFailMutex);
                g_streamFailMessage = message;
            }
            g_streamFailed.store(true);
        });

    // Command queue: a reader thread enqueues request lines, this
    // thread executes them one at a time in FIFO order and is the
    // only writer to stdout, so responses always match requests in
    // order. Important commands (detect, restore, releaseOwnership,
    // stream-stop, profile-apply, peripheral-apply, driver-apply,
    // apply effect "off") are never
    // dropped, coalesced or expired; a burst of apply/custom-apply
    // coalesces to the latest (older ones answer "superseded"
    // without touching hardware), identical queued requests dedupe,
    // and a non-important command that waited over 15 s answers a
    // timeout instead of executing stale settings. EOF stops
    // streaming and cancels queued non-important commands; queued
    // important commands still run before exit.
    CommandQueue queue(32);
    std::mutex queueMutex;
    std::condition_variable queueCv;
    bool eof = false;
    uint64_t nextId = 1;
    auto nowMs = [] {
        return (int64_t)std::chrono::duration_cast<
                   std::chrono::milliseconds>(
                   std::chrono::steady_clock::now()
                       .time_since_epoch())
            .count();
    };

    std::thread reader([&] {
        std::string line;
        auto readLineCapped = [&]() -> bool {
            line.clear();
            bool oversizedLine = false;
            char ch;
            bool any = false;
            while (std::cin.get(ch)) {
                any = true;
                if (ch == '\n') break;
                if (line.size() <= kMaxQueuedPayloadBytes)
                    line.push_back(ch);
                else
                    oversizedLine = true;
            }
            if (oversizedLine) line.assign(kMaxQueuedPayloadBytes + 1, 'x');
            return any;
        };
        while (readLineCapped()) {
            if (trim(line).empty()) continue;
            QueuedCommand command;
            command.payload = line;
            command.enqueuedMs = nowMs();
            Json req;
            std::string parseError;
            std::string cmd;
            if (Json::parse(line, req, parseError) && req.isObject()) {
                const Json* c = req.find("cmd");
                if (c && c->type() == Json::Type::String)
                    cmd = c->asString();
            }
            command.kind = cmd;
            const bool oversized =
                line.size() > kMaxQueuedPayloadBytes;
            const Json* effect = req.find("effect");
            const bool isOff =
                cmd == "apply" && effect &&
                effect->type() == Json::Type::String &&
                effect->asString() == "off";
            command.important =
                cmd == "detect" || cmd == "restore" ||
                cmd == "releaseOwnership" || cmd == "stream-stop" ||
                cmd == "profile-apply" || isOff ||
                cmd == "peripheral-apply" ||
                cmd == "driver-apply";
            command.coalescible =
                (cmd == "apply" || cmd == "custom-apply") &&
                !command.important;
            if (!command.important)
                command.dedupeKey = cmd + "\n" + line;
            ++g_commandsReceived;
            std::unique_lock<std::mutex> lock(queueMutex);
            command.id = nextId++;
            // Oversized lines never enter the queue (the queue
            // refuses them too); answer in FIFO order with the
            // real reason instead of a misleading "queue full".
            QueuePushResult result =
                oversized ? QueuePushResult::Full
                          : queue.push(command);
            if (result == QueuePushResult::Deduped ||
                result == QueuePushResult::Full) {
                // Answer in order through a response-only entry so
                // FIFO matching never desyncs. Block for room: an
                // answer must never be silently dropped.
                QueuedCommand answer;
                answer.id = nextId++;
                answer.kind = "__response";
                answer.important = true;
                answer.enqueuedMs = nowMs();
                Json::Object root;
                root["ok"] = Json(false);
                root["appliedChannels"] = Json(Json::Array{});
                root["skippedChannels"] = Json(Json::Array{});
                root["error"] = Json(
                    oversized
                        ? "Request too large; nothing was sent."
                        : result == QueuePushResult::Deduped
                              ? "Duplicate request already queued; "
                                "nothing extra was sent."
                              : "Command queue is full; nothing "
                                "was sent.");
                root["deduped"] =
                    Json(result == QueuePushResult::Deduped);
                answer.payload = Json(root).dump();
                while (queue.push(answer) == QueuePushResult::Full)
                    queueCv.wait(lock);
            }
            g_queueDepth.store(queue.size());
            queueCv.notify_all();
        }
        {
            std::lock_guard<std::mutex> lock(queueMutex);
            eof = true;
        }
        queueCv.notify_all();
    });

    for (;;) {
        QueuedCommand command;
        bool superseded = false;
        {
            std::unique_lock<std::mutex> lock(queueMutex);
            queueCv.wait(lock,
                         [&] { return !queue.empty() || eof; });
            if (queue.empty()) break;  // EOF and drained
            auto popped = queue.pop();
            command = std::move(*popped);
            superseded =
                command.coalescible &&
                queue.hasNewerCoalescible(command.kind, command.id);
            g_queueDepth.store(queue.size());
            queueCv.notify_all();  // room for a blocked answer
        }
        Json response;
        const bool atEof = [&] {
            std::lock_guard<std::mutex> lock(queueMutex);
            return eof;
        }();
        if (command.kind == "__response") {
            std::string parseError;
            Json::parse(command.payload, response, parseError);
        } else if (command.cancelled->load() ||
                   (atEof && !command.important &&
                    (command.kind == "apply" ||
                     command.kind == "custom-apply"))) {
            // EOF cancels queued lighting writes only; read-only
            // requests (ping/getStatus/...) still answer, so a
            // client that half-closes stdin gets its reply.
            Json::Object root;
            root["ok"] = Json(false);
            root["appliedChannels"] = Json(Json::Array{});
            root["skippedChannels"] = Json(Json::Array{});
            root["error"] = Json(
                "Request cancelled before it ran; nothing was sent.");
            root["cancelled"] = Json(true);
            ++g_commandsCancelled;
            response = Json(root);
        } else if (superseded) {
            Json::Object root;
            root["ok"] = Json(false);
            root["appliedChannels"] = Json(Json::Array{});
            root["skippedChannels"] = Json(Json::Array{});
            root["error"] = Json(
                "Superseded by a newer lighting request; nothing "
                "was sent for this one.");
            root["superseded"] = Json(true);
            ++g_commandsSuperseded;
            response = Json(root);
        } else if (!command.important &&
                   nowMs() - command.enqueuedMs > 15000) {
            Json::Object root;
            root["ok"] = Json(false);
            root["appliedChannels"] = Json(Json::Array{});
            root["skippedChannels"] = Json(Json::Array{});
            root["error"] = Json(
                "Request waited too long in the queue and timed "
                "out; nothing was sent.");
            root["timeout"] = Json(true);
            ++g_commandsTimedOut;
            response = Json(root);
        } else {
            try {
                response = handleRequest(command.payload);
            } catch (const std::exception& e) {
                core().logger.error(
                    "backend",
                    std::string("request failed: ") + e.what());
                response = errorResponse(
                    "The backend hit an internal error; nothing was "
                    "sent.");
            } catch (...) {
                response = errorResponse(
                    "The backend hit an internal error; nothing was "
                    "sent.");
            }
        }
        std::cout << response.dump() << "\n" << std::flush;
        ++g_commandsAnswered;
    }
    reader.join();
    // EOF: streaming stops with the process; no command is sent.
    core().boardLighting->stopStreaming();
    return 0;
}
