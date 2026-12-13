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
//     -> {"ok":true,"version":"1.0.0","protocolVersion":"1.0",
//         "operations":[...]}
//   {"cmd":"detect"}
//     -> read-only detection pass (database scan + read-only
//        controller probe + vendor-process scan + SMBIOS RAM /
//        baseboard read). No lighting command is ever sent.
//   {"cmd":"apply","channels":["onboard","argb1"],
//    "effect":"static","color":"#FF0000","brightness":80,"speed":55}
//     -> through the same safety/conflict/selection gate as the
//        Win32 app's applyCurrent(). Only the listed channels are
//        written; a channel that is not listed receives no
//        command at all (deselect is never RGB off).
//   {"cmd":"restore","channels":[...]}
//     -> firmware-default rainbow on exactly those channels,
//        through the same gate (the Win32 restoreChannels path,
//        never AuraDriver::restore, which would touch every
//        header).
//   {"cmd":"custom-apply","channels":[...],
//    "colors":["#FF0000","#0000FF"],"brightness":80}
//     -> custom gradient (2..8 stops) as a direct per-LED frame
//        on exactly those channels, through the same gate.
//        Malformed stops/channels are refused before the gate.
//   {"cmd":"profile-save","name":"...","channels":[...],
//    "effect":"static","color":"#FF0000","brightness":80,
//    "speed":50}   (effect "custom" also takes "colors":[...])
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
#include "urgb/selection.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#ifndef _WIN32
#include <limits.h>
#include <unistd.h>
#endif

using namespace urgb;
namespace fs = std::filesystem;

#ifndef NRGB_VERSION
#define NRGB_VERSION "1.0.0"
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
    d.zoneCount = 4;
    d.brightnessSupport = true;
    d.speedSupport = true;
    d.saveRestoreSupport = true;
    d.driverVersion = "stage2-1";
    d.status = CompatibilityStatus::PartiallySupported;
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
        if (std::find(d.effects.begin(), d.effects.end(), "custom") ==
            d.effects.end())
            missing.push_back("custom");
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

const char* ramStatusText(RamStatus s) {
    switch (s) {
        case RamStatus::Compatible: return "compatible";
        case RamStatus::Verified: return "compatible";  // none exist yet
        case RamStatus::DetectedOnly: return "detected-only";
        case RamStatus::Unsupported: return "unsupported";
    }
    return "unsupported";
}
const char* peripheralStatusText(CompatibilityStatus s) {
    switch (s) {
        case CompatibilityStatus::DetectedOnly: return "detected-only";
        case CompatibilityStatus::Unsupported: return "unsupported";
        case CompatibilityStatus::PartiallySupported:
        case CompatibilityStatus::FullySupported:
            return "partially-supported";
        case CompatibilityStatus::ConflictDetected:
            return "conflict-detected";
        case CompatibilityStatus::UnknownHardware: return "unknown";
    }
    return "unknown";
}

Json detectResponse() {
    scanAndProbe();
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
            h["status"] = Json(capability ? "supported"
                                          : "detected-only");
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
    motherboard["status"] = Json(g_probeOk ? "partially-supported"
                                 : g_controllerPresent
                                     ? "detected-unverified"
                                     : "not-detected");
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
        if (d.category != "mouse" && d.category != "keyboard") continue;
        if (!seenPeripheral.insert({d.vid, d.pid}).second) continue;
        Json::Object p;
        std::string name = trim(d.manufacturer + " " + d.model);
        p["name"] = Json(name.empty() ? d.model : name);
        p["category"] = Json(d.category);
        p["present"] = Json(d.present);
        p["status"] = Json(peripheralStatusText(d.status));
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
    root["effects"] = Json(effects);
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
        row["brightnessApplies"] = Json(caps.brightnessApplies);
        // Speed has no verified byte on this controller; say so.
        row["speedVerified"] = Json(caps.speedVerified);
        row["hardwareSide"] = Json(caps.hardwareSide);
        // True only after visual confirmation on real hardware.
        row["visuallyVerified"] = Json(e.tested);
        effects.push_back(Json(row));
    }
    Json::Object custom;
    custom["name"] = Json("custom");
    custom["usesColor"] = Json(true);
    custom["brightnessApplies"] = Json(true);
    custom["speedVerified"] = Json(false);
    custom["hardwareSide"] = Json(false);
    custom["visuallyVerified"] = Json(false);
    effects.push_back(Json(custom));  // via custom-apply / profiles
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
            h["status"] = Json(capability ? "supported"
                                          : "detected-only");
            headers.push_back(Json(h));
        }
    }
    root["headers"] = Json(headers);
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
    motherboard["status"] = Json(g_probeOk ? "partially-supported"
                                 : g_controllerPresent
                                     ? "detected-unverified"
                                     : "not-detected");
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
        ram.push_back(Json(r));
    }
    root["ram"] = Json(ram);
    Json::Array peripherals;
    std::set<std::pair<int, int>> seenPeripheral;
    for (const auto& d : g_lastDevices) {
        if (d.category != "mouse" && d.category != "keyboard") continue;
        if (!seenPeripheral.insert({d.vid, d.pid}).second) continue;
        Json::Object per;
        std::string name = trim(d.manufacturer + " " + d.model);
        per["name"] = Json(name.empty() ? d.model : name);
        per["category"] = Json(d.category);
        per["present"] = Json(d.present);
        per["status"] = Json(peripheralStatusText(d.status));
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
    root["controllableChannels"] = controllableJson();
    root["statusMessage"] = Json(g_status);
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
    return Json(root);
}

// Shared gate for apply and restore, mirroring the Win32 app's
// applyCurrent() / restoreChannels(): halt and safe mode refuse
// first, the controller must be probe-verified and present, a
// vendor RGB app that appeared after the last detection pauses
// control instead of being fought, and only then does the
// selection/ownership/safety gate in the core see the command.
Json gatedApply(const std::vector<std::string>& channels,
                const EffectSettings& settings, bool isRestore) {
    if (!g_detectedOnce) {
        // Apply before any detection: run the same read-only pass
        // first, so the gate judges real presence/ownership facts
        // instead of an empty session.
        scanAndProbe();
        g_detectedOnce = true;
    }
    if (halted()) {
        return applyResponse(
            false, {},
            "Control has stopped for motherboard safety. Nothing will "
            "be sent until the issue is fixed and the backend is "
            "restarted.");
    }
    if (safeMode()) {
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
    if (isRestore) {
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

Json handleApply(const Json& req) {
    ChannelRequest parsed = parseChannels(req);
    if (!parsed.error.empty())
        return applyResponse(false, {}, parsed.error);

    EffectSettings settings;
    const Json* effect = req.find("effect");
    if (effect) {
        if (effect->type() != Json::Type::String ||
            !findAuraEffect(effect->asString()))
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
    if (!parsePercent(req, "brightness", 100, settings.brightness, error) ||
        !parsePercent(req, "speed", 50, settings.speed, error))
        return applyResponse(false, {}, error);
    settings.direction = "forward";
    // Note: speed has no verified byte on this controller, so the
    // driver never sends it; firmware effects run at controller
    // speed (same behaviour as the Win32 app).
    return gatedApply(parsed.channels, settings, false);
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
    std::string error;
    if (!parseStops(req, true, settings.customStops, error))
        return applyResponse(false, {}, error);
    settings.color = settings.customStops.front();
    if (!parsePercent(req, "brightness", 100, settings.brightness,
                      error))
        return applyResponse(false, {}, error);
    settings.speed = 50;  // no verified speed byte; never sent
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
    if (!parseStops(req, profile.effect == "custom", profile.colors,
                    error))
        return profileError(error + " Profile was not saved.");
    if (!parsePercent(req, "brightness", 100, profile.brightness,
                      error) ||
        !parsePercent(req, "speed", 50, profile.speed, error))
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
    if (name == "getConflicts") return handleGetConflicts();
    if (name == "releaseOwnership") return handleReleaseOwnership();
    if (name == "detect") return detectResponse();
    if (name == "apply") return handleApply(req);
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

    std::string line;
    while (std::getline(std::cin, line)) {
        if (trim(line).empty()) continue;  // blank lines carry no request
        Json response;
        try {
            response = handleRequest(line);
        } catch (const std::exception& e) {
            // A backend bug must answer, not die silently mid-session.
            core().logger.error("backend",
                                std::string("request failed: ") + e.what());
            response = errorResponse(
                "The backend hit an internal error; nothing was sent.");
        } catch (...) {
            response = errorResponse(
                "The backend hit an internal error; nothing was sent.");
        }
        std::cout << response.dump() << "\n" << std::flush;
    }
    return 0;
}
