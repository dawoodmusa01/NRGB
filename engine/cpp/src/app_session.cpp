#include "urgb/app_session.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <tlhelp32.h>
#else
#include <limits.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <cctype>
#include <fstream>

namespace urgb {
namespace fs = std::filesystem;
namespace {

std::string lowerOf(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    return s;
}
std::string trim(const std::string& s) {
    const size_t b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return "";
    const size_t e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}

}  // namespace

AppSession::AppSession()
    : transport(createPlatformHidTransport()),
      boardLighting(std::make_shared<BoardLightingDriver>(transport)),
      drivers(ownership, logger),
      selection(ownership, drivers, logger) {
    // Guard Safe Mode stops the streaming worker at once; the
    // worker sends nothing further and never retries.
    guard.setStopStreamingCallback(
        [this](const std::string&) { boardLighting->stopStreaming(); });
}

void AppSession::recordApplied(const std::string& deviceId,
                               const EffectSettings& settings,
                               const std::vector<std::string>& channels) {
    std::vector<uint8_t> state;
    for (char c : settings.effect) state.push_back((uint8_t)c);
    state.push_back(0);
    state.push_back(settings.color.r);
    state.push_back(settings.color.g);
    state.push_back(settings.color.b);
    state.push_back((uint8_t)settings.brightness);
    state.push_back((uint8_t)settings.speed);
    for (const auto& channel : channels) {
        for (char c : channel) state.push_back((uint8_t)c);
        state.push_back(0);
    }
    guard.recordAppliedState(deviceId, state);
}

DeviceRecord embeddedMotherboardRecord() {
    DeviceRecord d;
    d.id = "asus-board-lighting-0b05-19af";
    d.manufacturer = "ASUS";
    d.model = "TUF GAMING B850M-E WIFI motherboard LED controller";
    d.category = "motherboard";
    d.connection = "usb-hid";
    d.vid = BoardLightingDriver::kVid;
    d.pid = BoardLightingDriver::kPid;
    for (const auto& e : boardLightingEffects()) d.effects.push_back(e.name);
    d.effects.push_back("custom");          // gradient via direct frames
    d.effects.push_back("custom-rainbow");  // streamed gradient
    d.effects.push_back("multi-colour");    // streamed blocks
    d.effects.push_back("comet");
    d.effects.push_back("gradient");
    d.effects.push_back("color-cycle");
    d.effects.push_back("aurora-drift");
    d.effects.push_back("meteor-rain");
    d.effects.push_back("ocean-pulse");
    d.effects.push_back("aurora");
    d.effects.push_back("plasma");
    d.effects.push_back("fire");
    d.effects.push_back("ocean");
    d.effects.push_back("nebula");
    d.effects.push_back("comet-tail");
    d.effects.push_back("ember-glow");
    d.effects.push_back("crystal-rain");
    d.effects.push_back("solar-flare");
    d.effects.push_back("forest-mist");
    d.effects.push_back("velvet-night");
    d.effects.push_back("per-led");
    d.zoneCount = 4;
    d.brightnessSupport = true;
    d.speedSupport = true;
    d.saveRestoreSupport = true;
    d.driverVersion = "stage2-1";
    d.status = CompatibilityStatus::Verified;
    return d;
}

DeviceRecord embeddedMouseRecord() {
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

DeviceRecord embeddedKeyboardRecord() {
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

DatabaseLoadResult loadDeviceDatabase(DeviceDatabase& database,
                                      const fs::path& exeDir) {
    DatabaseLoadResult result;
    const std::vector<fs::path> candidates = {
        exeDir / "data" / "device-database.json",
        exeDir / "device-database.json",
        exeDir / ".." / "data" / "device-database.json",
        fs::path("data") / "device-database.json",
        fs::path("..") / "data" / "device-database.json",
        fs::path("device-database.json"),
    };
    std::string error;
    for (const auto& path : candidates) {
        if (database.load(path, error)) {
            result.fromFile = true;
            break;
        }
    }
    auto hasCategory = [&database](const char* category) {
        for (const auto& d : database.devices())
            if (d.category == category) return true;
        return false;
    };
    if (!hasCategory("motherboard"))
        database.add(embeddedMotherboardRecord());
    if (!hasCategory("mouse")) database.add(embeddedMouseRecord());
    if (!hasCategory("keyboard"))
        database.add(embeddedKeyboardRecord());
    for (const auto& d : database.devices())
        if (d.category == "motherboard") {
            result.motherboardId = d.id;
            break;
        }
    // The database effect list omits "direct", but BoardLightingDriver
    // implements it; through the safety gate an unlisted effect
    // would be refused AND trip the motherboard halt. Add exactly
    // the driver-implemented names that are missing, plus the
    // software-rendered names the same driver streams.
    for (const auto& d : database.devices()) {
        if (d.category != "motherboard") continue;
        std::vector<std::string> missing;
        for (const auto& e : boardLightingEffects())
            if (std::find(d.effects.begin(), d.effects.end(), e.name) ==
                d.effects.end())
                missing.push_back(e.name);
        for (const char* software :
             {"custom", "custom-rainbow", "multi-colour", "comet",
              "gradient", "color-cycle", "aurora-drift",
              "meteor-rain", "ocean-pulse", "aurora",
              "plasma", "fire", "ocean", "nebula",
              "comet-tail", "ember-glow", "crystal-rain",
              "solar-flare", "forest-mist", "velvet-night", "per-led"})
            if (std::find(d.effects.begin(), d.effects.end(), software) ==
                d.effects.end())
                missing.push_back(software);
        if (!missing.empty()) {
            DeviceRecord amended = d;
            for (const auto& name : missing)
                amended.effects.push_back(name);
            database.add(amended);
        }
        break;
    }
    return result;
}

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

bool isOemFillerString(const std::string& value) {
    const std::string m = lowerOf(trim(value));
    return m.empty() || m == "to be filled by o.e.m." ||
           m == "default string" || m == "unknown" ||
           m == "not applicable" || m == "system product name" ||
           m == "none" || m == "n/a";
}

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
                return isOemFillerString(value) ? std::string() : value;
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
            if (!isOemFillerString(value)) return value;
        }
        return std::string();
    };
    info.manufacturer =
        readDmi("/sys/devices/virtual/dmi/id/board_vendor");
    info.model = readDmi("/sys/devices/virtual/dmi/id/board_name");
    return info;
#endif
}

fs::path executableDirectory(const char* argv0) {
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

}  // namespace urgb
