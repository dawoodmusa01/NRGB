#include "urgb/gpu_backend.hpp"

#include <algorithm>
#include <cctype>
#include <set>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <setupapi.h>
#endif

namespace urgb {
namespace {

std::string upperOf(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return (char)std::toupper(c); });
    return s;
}
std::string trim(const std::string& s) {
    const size_t b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return "";
    const size_t e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}
bool contains(const std::string& hay, const char* needle) {
    return hay.find(needle) != std::string::npos;
}

}  // namespace

GpuInfo classifyGpu(const std::string& name,
                    const std::string& hardwareId) {
    GpuInfo gpu;
    gpu.name = trim(name);
    gpu.hardwareId = trim(hardwareId);
    const std::string upperName = upperOf(gpu.name);
    const std::string upperId = upperOf(gpu.hardwareId);

    // Vendor: board partner first (EVGA subsystem vendor 3842),
    // then the silicon vendor from the name / PCI vendor ID.
    if (contains(upperName, "EVGA") || contains(upperId, "3842"))
        gpu.vendor = "EVGA";
    else if (contains(upperName, "NVIDIA") ||
             contains(upperName, "GEFORCE") ||
             contains(upperId, "VEN_10DE"))
        gpu.vendor = "NVIDIA";
    else if (contains(upperName, "AMD") ||
             contains(upperName, "RADEON") ||
             contains(upperId, "VEN_1002"))
        gpu.vendor = "AMD";
    else if (contains(upperName, "INTEL") ||
             contains(upperId, "VEN_8086"))
        gpu.vendor = "Intel";
    else
        gpu.vendor = "Unknown";

    // Model: from "GeForce" / "Radeon" / "Arc" onward when present,
    // with any leading vendor word removed; otherwise the raw name.
    gpu.model = gpu.name;
    for (const char* marker : {"GEFORCE", "RADEON", "ARC"}) {
        const size_t pos = upperName.find(marker);
        if (pos != std::string::npos) {
            gpu.model = trim(gpu.name.substr(pos));
            break;
        }
    }
    if (gpu.model.empty()) gpu.model = "Graphics adapter";

    gpu.status = "DETECTED ONLY";
    gpu.present = true;
    gpu.controllable = false;
    gpu.rgbVerified = false;
    if (contains(upperName, "GTX 960")) {
        gpu.note =
            "Detected only. The GeForce GTX 960 is an older card "
            "and most models have no addressable RGB lighting; no "
            "safe/official lighting protocol for this exact card "
            "is verified, so N/RGB sends no GPU command.";
    } else {
        gpu.note =
            "Detected only. No verified safe/official GPU "
            "lighting protocol for this exact card yet, so N/RGB "
            "sends no GPU command.";
    }
    return gpu;
}

std::vector<GpuInfo> detectGpus() {
    std::vector<GpuInfo> gpus;
#ifdef _WIN32
    // Display adapters device class, read-only enumeration.
    static const GUID kDisplayClass = {
        0x4d36e968, 0xe325, 0x11ce,
        {0xbf, 0xc1, 0x08, 0x00, 0x2b, 0xe1, 0x03, 0x18}};
    HDEVINFO devices = SetupDiGetClassDevsW(
        &kDisplayClass, nullptr, nullptr, DIGCF_PRESENT);
    if (devices == INVALID_HANDLE_VALUE) return gpus;
    auto readProperty = [&](SP_DEVINFO_DATA& info, DWORD property) {
        std::string out;
        DWORD needed = 0;
        SetupDiGetDeviceRegistryPropertyW(devices, &info, property,
                                          nullptr, nullptr, 0, &needed);
        if (needed == 0 || needed > 8192) return out;
        std::vector<wchar_t> buffer(needed / sizeof(wchar_t) + 1, 0);
        if (!SetupDiGetDeviceRegistryPropertyW(
                devices, &info, property, nullptr,
                reinterpret_cast<PBYTE>(buffer.data()), needed,
                nullptr))
            return out;
        const int length = WideCharToMultiByte(
            CP_UTF8, 0, buffer.data(), -1, nullptr, 0, nullptr,
            nullptr);
        if (length > 1) {
            out.assign((size_t)length - 1, '\0');
            WideCharToMultiByte(CP_UTF8, 0, buffer.data(), -1,
                                out.data(), length, nullptr, nullptr);
        }
        return trim(out);
    };
    std::set<std::string> seen;
    for (DWORD index = 0;; ++index) {
        SP_DEVINFO_DATA info{};
        info.cbSize = sizeof(info);
        if (!SetupDiEnumDeviceInfo(devices, index, &info)) break;
        std::string name =
            readProperty(info, SPDRP_FRIENDLYNAME);
        if (name.empty())
            name = readProperty(info, SPDRP_DEVICEDESC);
        if (name.empty()) continue;
        // Skip software/basic display fallbacks: they are not the
        // physical GPU and must never be shown as one.
        const std::string upperName = upperOf(name);
        if (contains(upperName, "MICROSOFT BASIC") ||
            contains(upperName, "REMOTE DISPLAY") ||
            contains(upperName, "VIRTUAL"))
            continue;
        const std::string hardwareId =
            readProperty(info, SPDRP_HARDWAREID);
        const std::string key = upperName + "|" + upperOf(hardwareId);
        if (!seen.insert(key).second) continue;
        gpus.push_back(classifyGpu(name, hardwareId));
    }
    SetupDiDestroyDeviceInfoList(devices);
#endif
    return gpus;
}

}  // namespace urgb
