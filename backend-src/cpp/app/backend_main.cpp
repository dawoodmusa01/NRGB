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
//     -> {"ok":true,"version":"1.1.0","protocolVersion":"1.1",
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
//        never AuraDriver::restore, which would touch every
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
// write; keep grey), a vendors support array and a ramBrands
// support array. Those are naming/status only: MSI/Gigabyte/
// ASRock/Colorful boards and all RAM receive no command here.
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

#include "urgb/aura_driver.hpp"
#include "urgb/backend_info.hpp"
#include "urgb/backend_profiles.hpp"
#include "urgb/conflict.hpp"
#include "urgb/detection.hpp"
#include "urgb/device_database.hpp"
#include "urgb/driver.hpp"
#include "urgb/hid_transport.hpp"
#include "urgb/json.hpp"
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
#define NRGB_VERSION "1.3.0"
#endif

namespace {

const char* kVersion = NRGB_VERSION;

// Same core wiring as the Win32 app (win32_main.cpp Core).
struct Core {
    Logger logger;
    DeviceDatabase database;
    std::shared_ptr<IHidTransport> transport = createPlatformHidTransport();
    std::shared_ptr<AuraDriver> aura = std::make_shared<AuraDriver>(transport);
    OwnershipManager ownership;
    DriverManager drivers{ownership, logger};
    SelectionManager selection{ownership, drivers, logger};
    ConflictManager conflicts;
};
std::unique_ptr<Core> g_core;
Core& core() { return *g_core; }

// Session state, mirroring the Win32 app's globals.
fs::path g_exeDir;
std::string g_moboId = "asus-aura-0b05-19af";
AuraProbeResult g_probe;
bool g_probeOk = false;
bool g_controllerPresent = false;
OwnershipProbeFacts g_lastFacts;
OwnershipEvidence g_lastEvidence = OwnershipEvidence::UnknownOwnership;
std::string g_vendorAppRunning;
std::set<std::string> g_selectedChannels;  // last applied selection
std::set<std::string> g_appliedChannels;   // written at least once
bool g_controlActive = false;
std::string g_status = "Not checked yet.";
std::vector<DeviceRecord> g_lastDevices;   // last detection result
bool g_detectedOnce = false;               // a detection pass has run
// Streaming worker HID failure, set from the worker thread through
// the AuraDriver callback (atomic flag + message only). The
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

bool halted() { return g_core && core().selection.controlHalted(); }
bool safeMode() {
    return g_core && core().selection.safeMode(g_moboId) != nullptr;
}
bool controllerUsable() {
    if (!g_probeOk || !g_core) return false;
    return core().selection.view(g_moboId).present;
}

std::string lowerOf(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    return s;
}
bool contains(const std::string& hay, const char* needle) {
    return hay.find(needle) != std::string::npos;
}
std::string trim(const std::string& s) {
    const size_t b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return "";
    const size_t e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

// Core error strings are partly Roman Urdu; protocol errors are
// English only. Same mapping as the Win32 app's englishReason().
std::string englishReason(const std::string& rawError) {
    std::string e = lowerOf(rawError);
    std::string msg;
    if (contains(e, "nahi mila") || contains(e, "not found") ||
        contains(e, "no hid transport"))
        msg = "The motherboard RGB controller was not found.";
    else if (contains(e, "pehchan") || contains(e, "identity"))
        msg = "The controller identity could not be verified, so no "
              "command was sent.";
    else if (contains(e, "conflict") || contains(e, "ownership") ||
             contains(e, "vendor") || contains(e, "exclusive"))
        msg = "Another program may be controlling the lighting "
              "(ownership conflict). N/RGB will not fight it for control.";
    else if (contains(e, "timeout") || contains(e, "timed out") ||
             contains(e, "jawab nahi"))
        msg = "The controller did not reply in time.";
    else if (contains(e, "ajeeb") || contains(e, "unexpected"))
        msg = "The controller gave an unexpected reply, so its identity "
              "is not certain.";
    else if (contains(e, "verified nahi") || contains(e, "not verified") ||
             contains(e, "catalogue"))
        msg = "That effect is not verified for this controller, so "
              "nothing was sent.";
    else if (contains(e, "select nahi") || contains(e, "koi channel") ||
             contains(e, "no channel"))
        msg = "No lighting channel is selected, so nothing was sent.";
    else if (contains(e, "detect nahi") || contains(e, "not detected") ||
             contains(e, "laga hua nahi") || contains(e, "device laga"))
        msg = "That device or header was not detected, so nothing was sent.";
    else if (contains(e, "win32 error")) {
        size_t pos = e.find("win32 error");
        std::string code;
        for (size_t i = pos + 11; i < e.size() && code.size() < 12; ++i)
            if (std::isdigit((unsigned char)e[i])) code += e[i];
            else if (!code.empty()) break;
        msg = "Windows reported an error while talking to the controller" +
              (code.empty() ? std::string(".") : " (error " + code + ").");
    } else if (contains(e, "safe mode"))
        msg = "This device is in safe mode and paused.";
    else if (contains(e, "band hai") || contains(e, "halt") ||
             contains(e, "stopped"))
        msg = "Control has stopped for motherboard safety.";
    else {
        static const char* urduMarkers[] = {
            " nahi", " hai", " karo", " gaya", " hua", " mein", " ke ",
            " ka ", " ki ", " par ", " aur ", " bhi", "dobara", "koshish"};
        bool urdu = false;
        for (const char* m : urduMarkers)
            if (contains(e, m)) { urdu = true; break; }
        if (!urdu && !rawError.empty()) {
            msg = rawError.substr(0, rawError.find('|'));
            while (!msg.empty() && (msg.back() == ' ' || msg.back() == '\t'))
                msg.pop_back();
            if (!msg.empty() && msg.back() != '.') msg += '.';
        } else {
            msg = "The controller command failed.";
        }
    }
    if (contains(e, "restoration: confirmed"))
        msg += " RGB restoration: Confirmed.";
    else if (contains(e, "restoration: unconfirmed"))
        msg += " RGB restoration: Unconfirmed - the lighting was left "
               "as it is, not reset.";
    else if (contains(e, "restoration: unsupported"))
        msg += " RGB restoration: Unsupported on this device.";
    return msg;
}

fs::path exeDirectory(const char* argv0) {
#ifdef _WIN32
    char buf[MAX_PATH];
    DWORD n = GetModuleFileNameA(nullptr, buf, MAX_PATH);
    if (n > 0 && n < MAX_PATH) return fs::path(buf).parent_path();
#else
    char buf[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n > 0) {
        buf[n] = '\0';
        return fs::path(buf).parent_path();
    }
#endif
    std::error_code ec;
    fs::path p = fs::absolute(argv0 ? argv0 : "", ec);
    return ec ? fs::path(".") : p.parent_path();
}

// Built-in copies of the verified records, used only when
// device-database.json is not beside the executable. Identical to
// the Win32 app's embedded records.
DeviceRecord embeddedMotherboard() {
    DeviceRecord d;
    d.id = "asus-aura-0b05-19af";
    d.manufacturer = "ASUS";
    d.model = "TUF GAMING B850M-E WIFI AURA LED Controller";
    d.category = "motherboard";
    d.connection = "usb-hid";
    d.vid = AuraDriver::kVid;
    d.pid = AuraDriver::kPid;
    for (const auto& e : auraEffects()) d.effects.push_back(e.name);
    d.effects.push_back("custom");  // gradient via direct frames
    d.effects.push_back("custom-rainbow");  // streamed gradient
    d.effects.push_back("multi-colour");    // streamed blocks
    d.effects.push_back("comet");
    d.effects.push_back("gradient");
    d.effects.push_back("color-cycle");
    d.effects.push_back("per-led");
    d.zoneCount = 4;
    d.brightnessSupport = true;
    d.speedSupport = true;
    d.saveRestoreSupport = true;
    d.driverVersion = "stage2-1";
    d.status = CompatibilityStatus::Verified;
    return d;
}
DeviceRecord embeddedMouse() {
    DeviceRecord d;
    d.id = "glorious-model-o-258a-0036";
    d.manufacturer = "Glorious";
    d.model = "Model O (wired)";
    d.category = "mouse";
    d.connection = "usb-hid";
    d.vid = 0x258A;
    d.pid = 0x0036;
    d.driverVersion = "stage2-1 (read-only)";
    d.status = CompatibilityStatus::DetectedOnly;
    return d;
}
DeviceRecord embeddedKeyboard() {
    DeviceRecord d;
    d.id = "bloody-ms68-1956-ba11";
    d.manufacturer = "Bloody";
    d.model = "MS68";
    d.category = "keyboard";
    d.connection = "usb-hid";
    d.vid = 0x1956;
    d.pid = 0xBA11;
    d.driverVersion = "none (unsupported)";
    d.status = CompatibilityStatus::Unsupported;
    return d;
}

void loadDatabase() {
    std::vector<fs::path> candidates = {
        g_exeDir / "data" / "device-database.json",
        g_exeDir / "device-database.json",
        g_exeDir / ".." / "data" / "device-database.json",
        fs::path("data") / "device-database.json",
        fs::path("..") / "data" / "device-database.json",
        fs::path("device-database.json"),
    };
    std::string error;
    for (const auto& path : candidates)
        if (core().database.load(path, error)) break;
    auto hasCategory = [](const char* category) {
        for (const auto& d : core().database.devices())
            if (d.category == category) return true;
        return false;
    };
    if (!hasCategory("motherboard")) core().database.add(embeddedMotherboard());
    if (!hasCategory("mouse")) core().database.add(embeddedMouse());
    if (!hasCategory("keyboard")) core().database.add(embeddedKeyboard());
    for (const auto& d : core().database.devices())
        if (d.category == "motherboard") { g_moboId = d.id; break; }
    // The database effect list omits "direct", but AuraDriver
    // implements it; through the safety gate an unlisted effect
    // would be refused AND trip the motherboard halt. Add exactly
    // the driver-implemented names that are missing (same fix as
    // the Win32 app), plus "custom" (gradient stops streamed as
    // direct per-LED frames by the same driver).
    for (const auto& d : core().database.devices()) {
        if (d.category != "motherboard") continue;
        std::vector<std::string> missing;
        for (const auto& e : auraEffects())
            if (std::find(d.effects.begin(), d.effects.end(), e.name) ==
                d.effects.end())
                missing.push_back(e.name);
        for (const char* software :
             {"custom", "custom-rainbow", "multi-colour", "comet",
              "gradient", "color-cycle", "per-led"})
            if (std::find(d.effects.begin(), d.effects.end(),
                          software) == d.effects.end())
                missing.push_back(software);
        if (!missing.empty()) {
            DeviceRecord amended = d;
            for (const auto& name : missing) amended.effects.push_back(name);
            core().database.add(amended);
        }
        break;
    }
}

// Running process names (names only; nothing is opened, stopped
// or closed - vendor apps are never terminated). Windows reads a
// Toolhelp32 snapshot like the Win32 app; elsewhere the scan is
// honestly incomplete, so ownership can never become
// verified-free from an unread list.
struct ProcessScan {
    bool complete = false;
    std::vector<std::string> names;
};
ProcessScan enumerateProcessNames() {
    ProcessScan scan;
#ifdef _WIN32
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return scan;
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    if (!Process32FirstW(snapshot, &entry)) {
        CloseHandle(snapshot);
        return scan;
    }
    for (;;) {
        int n = WideCharToMultiByte(CP_UTF8, 0, entry.szExeFile, -1,
                                    nullptr, 0, nullptr, nullptr);
        if (n > 1) {
            std::string name((size_t)n - 1, '\0');
            WideCharToMultiByte(CP_UTF8, 0, entry.szExeFile, -1,
                                name.data(), n, nullptr, nullptr);
            if (isVendorProcessName(name))
                scan.names.push_back(std::move(name));
        }
        if (!Process32NextW(snapshot, &entry)) {
            scan.complete = GetLastError() == ERROR_NO_MORE_FILES;
            break;
        }
    }
    CloseHandle(snapshot);
#endif
    return scan;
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
    DetectionResult result =
        enumerationOk ? detection.scan(enumerated) : detection.scan();
    g_lastDevices = result.devices;
    core().selection.refresh(result);
    std::string error;
    bool ok = core().aura->probeHardware(
        g_probe, error, enumerationOk ? &enumerated : nullptr);
    g_probeOk = ok && g_probe.discovered;
    // No header LED-count resize is pushed here: AuraDriver then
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

// Real motherboard manufacturer + model from firmware, never a
// dummy: SMBIOS Type 2 (Baseboard) manufacturer (0x04) and product
// (0x05) strings on Windows through the same read-only
// GetSystemFirmwareTable path the RAM detection uses; DMI
// board_vendor / board_name on Linux. Placeholder firmware strings
// and any failure give "" (unknown) per field.
bool isPlaceholderModel(const std::string& model) {
    std::string m = lowerOf(trim(model));
    return m.empty() || m == "to be filled by o.e.m." ||
           m == "default string" || m == "unknown" ||
           m == "not applicable" || m == "system product name" ||
           m == "none" || m == "n/a";
}
struct BaseboardInfo {
    std::string manufacturer;
    std::string model;
};
BaseboardInfo motherboardBaseboard() {
    BaseboardInfo info;
#ifdef _WIN32
    const DWORD need =
        GetSystemFirmwareTable(0x52534D42u /* 'RSMB' */, 0, nullptr, 0);
    if (need < 8) return info;
    std::vector<uint8_t> buf(need);
    const DWORD got =
        GetSystemFirmwareTable(0x52534D42u, 0, buf.data(), need);
    if (got < 8 || got > need) return info;
    const uint8_t* data = buf.data() + 8;  // skip RawSMBIOSData header
    const size_t size = got - 8;
    size_t off = 0;
    while (off + 4 <= size) {
        const uint8_t type = data[off];
        const uint8_t length = data[off + 1];
        if (length < 4 || off + length > size) break;
        std::vector<std::string> strings;
        size_t p = off + length;
        if (p < size && data[p] == 0) {
            p += (p + 1 < size && data[p + 1] == 0) ? 2 : 1;
        } else {
            while (p < size && data[p] != 0) {
                const size_t start = p;
                while (p < size && data[p] != 0) ++p;
                strings.emplace_back(
                    reinterpret_cast<const char*>(data + start), p - start);
                if (p < size) ++p;
            }
            if (p < size) ++p;
        }
        if (type == 127) break;
        if (type == 2 && length > 0x05) {  // Baseboard record
            auto field = [&](size_t offset) {
                const uint8_t n = data[off + offset];
                if (n < 1 || n > strings.size()) return std::string();
                std::string value = trim(strings[n - 1]);
                return isPlaceholderModel(value) ? std::string() : value;
            };
            info.manufacturer = field(0x04);
            info.model = field(0x05);
            return info;
        }
        if (p <= off) break;
        off = p;
    }
    return info;
#else
    auto readDmi = [](const char* path) {
        std::ifstream in(path);
        std::string value;
        if (in && std::getline(in, value)) {
            value = trim(value);
            if (!isPlaceholderModel(value)) return value;
        }
        return std::string();
    };
    info.manufacturer =
        readDmi("/sys/devices/virtual/dmi/id/board_vendor");
    info.model = readDmi("/sys/devices/virtual/dmi/id/board_name");
    return info;
#endif
}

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
    universal["adapters"] = Json(adapters);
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

Json detectResponse() {
    const bool wasStreaming = core().aura->streaming();
    core().aura->stopStreaming();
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
        // Razer present ho to official Chroma SDK raasta hai:
        // COMPATIBLE (physical test baaki), kabhi VERIFIED nahi.
        const bool razerSdk =
            d.present && d.vid == RazerChromaRestDriver::kVid;
        p["status"] = Json(razerSdk ? "COMPATIBLE"
                                    : peripheralStatusText(d.status));
        p["sdkApply"] = Json(razerSdk);
        peripherals.push_back(Json(p));
    }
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
    for (const auto& e : auraEffects()) effects.push_back(Json(e.name));
    effects.push_back(Json("custom"));  // via custom-apply / profiles
    effects.push_back(Json("custom-rainbow"));
    effects.push_back(Json("multi-colour"));
    effects.push_back(Json("comet"));
    effects.push_back(Json("gradient"));
    effects.push_back(Json("color-cycle"));
    effects.push_back(Json("per-led"));
    root["effects"] = Json(effects);
    root["gpus"] = gpusJson();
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
    for (const auto& e : auraEffects()) {
        const AuraEffectCapabilities caps =
            auraEffectCapabilities(e.name);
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
        row["streamed"] = Json(caps.streamed);
        row["hardwareSide"] = Json(caps.hardwareSide);
        // True only after visual confirmation on real hardware.
        row["visuallyVerified"] = Json(e.tested);
        effects.push_back(Json(row));
    }
    for (const char* software :
         {"custom", "custom-rainbow", "multi-colour", "comet",
          "gradient", "color-cycle", "per-led"}) {
        const AuraEffectCapabilities caps =
            auraEffectCapabilities(software);
        Json::Object row;
        row["name"] = Json(software);
        row["usesColor"] = Json(caps.usesColor);
        row["usesGradient"] = Json(caps.usesGradient);
        row["brightnessApplies"] = Json(caps.brightnessApplies);
        row["speedVerified"] = Json(caps.speedVerified);
        row["saturationApplies"] = Json(caps.saturationApplies);
        row["illuminationApplies"] = Json(caps.illuminationApplies);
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
        const bool razerSdk =
            d.present && d.vid == RazerChromaRestDriver::kVid;
        per["status"] = Json(razerSdk ? "COMPATIBLE"
                                      : peripheralStatusText(d.status));
        per["sdkApply"] = Json(razerSdk);
        peripherals.push_back(Json(per));
    }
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
    root["streaming"] = Json(core().aura->streaming());
    root["streamingEffect"] = Json(core().aura->streamingEffect());
    root["streamGeneration"] =
        Json((int)core().aura->streamGeneration());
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
    root["streaming"] = Json(core().aura->streaming());
    root["streamingEffect"] = Json(core().aura->streamingEffect());
    root["streamGeneration"] =
        Json((double)core().aura->streamGeneration());
    root["streamError"] = Json(core().aura->streamError());
    root["sentPackets"] =
        Json((double)core().aura->sentPacketCount());
    root["suppressedApplies"] =
        Json((double)core().aura->suppressedApplyCount());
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
    core().aura->stopStreaming();
    const int cancelled = core().drivers.cancelQueued(g_moboId);
    std::string warning;
    core().ownership.deselect(g_moboId, warning);
    core().aura->setSelectedChannels({});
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
    root["streaming"] = Json(core().aura->streaming());
    root["streamingEffect"] = Json(core().aura->streamingEffect());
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
        core().aura->stopStreaming();
        return applyResponse(
            false, {},
            "Control has stopped for motherboard safety. Nothing will "
            "be sent until the issue is fixed and the backend is "
            "restarted.");
    }
    if (safeMode()) {
        core().aura->stopStreaming();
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
            if (!assessed.primaryApplication.empty() &&
                assessed.primaryApplication != g_vendorAppRunning) {
                g_vendorAppRunning = assessed.primaryApplication;
                g_selectedChannels.clear();
                g_appliedChannels.clear();
                g_controlActive = false;
                core().aura->stopStreaming();
                core().aura->setSelectedChannels({});
                return applyResponse(
                    false, {},
                    assessed.primaryApplication +
                        " started after the last check, so N/RGB "
                        "paused control instead of fighting over the "
                        "controller. Close it or run detection again, "
                        "then apply yourself. Nothing was sent.");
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
    core().aura->setSelectedChannels(channelSet);
    std::string error;
    if (!core().selection.applyEffect(g_moboId, settings, error)) {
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
    } else {
        g_selectedChannels = channelSet;
        for (const auto& key : effectiveChannels) g_appliedChannels.insert(key);
        g_controlActive = true;
    }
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
    if (effect) {
        if (effect->type() != Json::Type::String ||
            (!findAuraEffect(effect->asString()) &&
             !effectUsesGradient(effect->asString()) &&
             !isSoftwareAnimatedEffect(effect->asString())))
            return applyResponse(
                false, {},
                "That effect is not verified for this controller, so "
                "nothing was sent.");
        settings.effect = effect->asString();
    }
    const Json* color = req.find("color");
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
                      settings.illumination, error))
        return applyResponse(false, {}, error);
    settings.direction = "forward";
    // Speed/saturation/illumination reach the hardware through the
    // streaming renderer for animated effects and through the EC36
    // colour for firmware effects; no unverified byte is sent.
    return gatedApply(parsed.channels, settings, false);
}

// Peripheral SDK apply (Razer Chroma REST): sirf present Razer
// device, sirf static/off, sirf official SDK session se. Synapse
// band ho to saaf error, fake success kabhi nahi. Motherboard
// gate se alag hai kyun ke ye us controller ko chhoota hi nahi.
Json handlePeripheralApply(const Json& req) {
    const Json* category = req.find("category");
    const Json* effect = req.find("effect");
    if (!category || category->type() != Json::Type::String ||
        !effect || effect->type() != Json::Type::String)
        return applyResponse(false, {},
                             "Peripheral category/effect missing hai, "
                             "so nothing was sent.");
    RazerDeviceClass cls;
    if (!razerClassFromCategory(category->asString(), cls) ||
        cls == RazerDeviceClass::Chromalink)
        return applyResponse(false, {},
                             "Ye peripheral category SDK apply ke liye "
                             "supported nahi hai, so nothing was sent.");
    EffectSettings settings;
    settings.effect = effect->asString();
    if (settings.effect != "static" && settings.effect != "off" &&
        settings.effect != "none")
        return applyResponse(false, {},
                             "Razer Chroma par sirf static/off "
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
    if (!g_detectedOnce) {
        scanAndProbe();
        g_detectedOnce = true;
    }
    const DeviceRecord* found = nullptr;
    for (const auto& d : g_lastDevices) {
        if (d.present && d.vid == RazerChromaRestDriver::kVid &&
            d.category == category->asString()) {
            found = &d;
            break;
        }
    }
    if (!found)
        return applyResponse(false, {},
                             "Is category ka Razer device detect nahi "
                             "hua, so nothing was sent.");
    static RazerChromaRestDriver razerDriver;
    if (!razerDriver.apply(*found, settings, error))
        return applyResponse(false, {}, englishReason(error));
    return applyResponse(
        true, {"peripheral-" + category->asString()}, "");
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
                      settings.illumination, error))
        return applyResponse(false, {}, error);
    settings.direction = "forward";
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
                      profile.illumination, error))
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
    settings.direction = "forward";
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
    const bool wasStreaming = core().aura->streaming();
    core().aura->stopStreaming();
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
    core().aura->stopStreaming();
    core().aura->clearStreamError();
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
    if (name == "getConflicts") return handleGetConflicts();
    if (name == "releaseOwnership") return handleReleaseOwnership();
    if (name == "stream-stop") return handleStreamStop();
    if (name == "detect") return detectResponse();
    if (name == "apply") return handleApply(req);
    if (name == "peripheral-apply") return handlePeripheralApply(req);
    if (name == "restore") return handleRestore(req);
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
    g_exeDir = exeDirectory(argc > 0 ? argv[0] : "");
    g_core = std::make_unique<Core>();
    core().drivers.addDriver(core().aura);
    {
        std::string logError;
        core().logger.setPath(
            (g_exeDir / "nrgb-backend.log").string(), logError);
    }
    loadDatabase();
    core().aura->setSelectedChannels({});
    // Streaming worker failure -> atomic flag only (see
    // processStreamFailure). No stdout from the worker thread.
    core().aura->setStreamErrorCallback(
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
    // stream-stop, profile-apply, apply effect "off") are never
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
        while (std::getline(std::cin, line)) {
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
                cmd == "peripheral-apply";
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
    core().aura->stopStreaming();
    return 0;
}
