#include "urgb/ram_backend.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace urgb {
namespace {

std::string upperOf(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::toupper(c));
    });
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

}  // namespace

const char* toString(RamStatus s) {
    switch (s) {
        case RamStatus::Verified: return "VERIFIED";
        case RamStatus::Compatible: return "COMPATIBLE";
        case RamStatus::DetectedOnly: return "DETECTED ONLY";
        case RamStatus::Unsupported: return "UNSUPPORTED";
    }
    return "UNSUPPORTED";
}

const char* toString(RamBrand b) {
    switch (b) {
        case RamBrand::GSkill: return "G.SKILL";
        case RamBrand::Corsair: return "CORSAIR";
        case RamBrand::Kingston: return "Kingston";
        case RamBrand::Adata: return "ADATA";
        case RamBrand::TeamGroup: return "TEAMGROUP";
        case RamBrand::Crucial: return "Crucial";
        case RamBrand::Geil: return "GeIL";
        case RamBrand::Patriot: return "Patriot";
        case RamBrand::Klevv: return "KLEVV";
        case RamBrand::Other: return "Other";
        case RamBrand::Unknown: return "Unknown";
    }
    return "Unknown";
}

// Status reasoning (honest, evidence-based):
// - CORSAIR is COMPATIBLE: the official vendor peripheral lighting SDK is a real, documented
//   control path, but it requires vendor peripheral lighting service running and owning the devices,
//   the SDK is not bundled (licence/redistribution not verified), and
//   no physical test has been done. No command is sent today.
// - G.SKILL / Kingston / ADATA / TEAMGROUP / GeIL / Patriot are
//   DETECTED ONLY: their RGB controllers live on the SMBus and the
//   families are identified, but N/RGB has no verified, safe SMBus
//   write path (that needs a validated backend + signed driver/admin
//   service + physical test). Identification is not control.
// - Crucial / KLEVV are UNSUPPORTED: no verified control path is
//   established for their RGB models in this project yet.
// - Nothing is VERIFIED: no RAM module has been physically tested.
const std::vector<RamBackendInfo>& ramBackends() {
    static const std::vector<RamBackendInfo> kBackends = {
        {RamBrand::GSkill, "Trident Z RGB / Trident Z Neo / Trident Z Royal",
         "ENE-family SMBus RGB controller", "SMBus/I2C",
         RamStatus::DetectedOnly,
         {"static", "rainbow", "breathing", "color-cycle", "wave"},
         true, true, true,
         "Identified only. No verified safe SMBus write path yet; "
         "needs a validated backend and a physical test.",
         "vendor memory lighting utility, vendor motherboard utility / motherboard onboard lighting"},
        {RamBrand::Corsair,
         "Vengeance RGB / Vengeance RGB Pro / Dominator Platinum RGB / "
         "Dominator Titanium",
         "Corsair module controller (via vendor peripheral lighting service)", "Official vendor peripheral lighting SDK",
         RamStatus::Compatible,
         {"static", "rainbow", "breathing", "color-cycle", "wave"},
         true, true, true,
         "Official vendor peripheral lighting SDK path exists but requires vendor peripheral lighting service running and "
         "owning the modules; the SDK is not bundled and no physical "
         "test has been done, so no command is sent today.",
         "vendor peripheral lighting service (required for the SDK path)"},
        {RamBrand::Kingston, "FURY Beast RGB / FURY Renegade RGB",
         "SMBus RGB controller", "SMBus/I2C",
         RamStatus::DetectedOnly,
         {"static", "rainbow", "breathing", "color-cycle"},
         true, true, true,
         "Identified only. No verified safe SMBus write path yet.",
         "vendor memory lighting utility, vendor motherboard utility / motherboard onboard lighting"},
        {RamBrand::Adata, "XPG Spectrix RGB series",
         "SMBus RGB controller", "SMBus/I2C",
         RamStatus::DetectedOnly,
         {"static", "rainbow", "breathing", "color-cycle"},
         true, true, true,
         "Identified only. No verified safe SMBus write path yet.",
         "vendor memory lighting utility, vendor motherboard utility / motherboard onboard lighting"},
        {RamBrand::TeamGroup, "T-Force Delta RGB and supported RGB modules",
         "SMBus RGB controller", "SMBus/I2C",
         RamStatus::DetectedOnly,
         {"static", "rainbow", "breathing", "color-cycle"},
         true, true, true,
         "Identified only. No verified safe SMBus write path yet.",
         "vendor memory lighting utility, vendor motherboard utility / motherboard onboard lighting"},
        {RamBrand::Crucial, "RGB-equipped supported models",
         "unknown", "unknown",
         RamStatus::Unsupported, {}, false, false, false,
         "No verified control path established for these models yet.",
         "Crucial MOD utility"},
        {RamBrand::Geil, "RGB memory series (Super Luce / Orion RGB)",
         "SMBus RGB controller", "SMBus/I2C",
         RamStatus::DetectedOnly,
         {"static", "rainbow", "breathing"},
         true, true, false,
         "Identified only. No verified safe SMBus write path yet.",
         "vendor memory lighting utility, vendor motherboard utility / motherboard onboard lighting"},
        {RamBrand::Patriot, "Viper RGB series",
         "SMBus RGB controller", "SMBus/I2C",
         RamStatus::DetectedOnly,
         {"static", "rainbow", "breathing"},
         true, true, false,
         "Identified only. No verified safe SMBus write path yet.",
         "vendor memory lighting utility, vendor motherboard utility / motherboard onboard lighting"},
        {RamBrand::Klevv, "RGB-equipped supported models",
         "unknown", "unknown",
         RamStatus::Unsupported, {}, false, false, false,
         "No verified control path established for these models yet.",
         "KLEVV software"},
        {RamBrand::Other, "Other manufacturers (extensible backend)",
         "unknown", "unknown",
         RamStatus::Unsupported, {}, false, false, false,
         "Add a modular backend only with a verified protocol/SDK.",
         "Vendor RGB software"},
    };
    return kBackends;
}

const RamBackendInfo* ramBackendFor(RamBrand brand) {
    for (const auto& b : ramBackends())
        if (b.brand == brand) return &b;
    return nullptr;
}

namespace {

RamBrand brandFromStrings(const std::string& makerUpper,
                          const std::string& partUpper) {
    auto any = [&](std::initializer_list<const char*> needles) {
        for (const char* n : needles)
            if (contains(makerUpper, n) || contains(partUpper, n)) return true;
        return false;
    };
    if (any({"G.SKILL", "GSKILL", "F4-", "F5-"})) return RamBrand::GSkill;
    if (any({"CORSAIR", "CMW", "CMH", "CMT", "CMP", "CMK"})) return RamBrand::Corsair;
    if (any({"KINGSTON", "KF5", "KF4", "HX4", "FURY"})) return RamBrand::Kingston;
    if (any({"ADATA", "XPG", "AX4", "AX5"})) return RamBrand::Adata;
    if (any({"TEAMGROUP", "TEAM GROUP", "TF3", "TF4", "FF3", "FF4"}))
        return RamBrand::TeamGroup;
    if (any({"CRUCIAL", "MICRON", "BL2K", "BL16G", "CP2K"}))
        return RamBrand::Crucial;
    if (any({"GEIL", "GOS", "GOC"})) return RamBrand::Geil;
    if (any({"PATRIOT", "PVR", "PVS"})) return RamBrand::Patriot;
    if (any({"KLEVV", "ESSENCORE", "KD4", "KD5"})) return RamBrand::Klevv;
    if (!makerUpper.empty() && makerUpper != "UNKNOWN") return RamBrand::Other;
    return RamBrand::Unknown;
}

// RGB evidence from the part number / model string. Conservative:
// only well-known RGB family markers count; a plain module of an RGB
// brand is NOT assumed to have LEDs.
bool rgbEvidence(RamBrand brand, const std::string& partUpper,
                 const std::string& makerUpper) {
    const std::string& p = partUpper;
    if (contains(p, "RGB")) return true;
    switch (brand) {
        case RamBrand::GSkill:
            // Trident Z RGB / Neo / Royal part numbers carry TZ, TZ5,
            // TZRC-style markers; plain Ripjaws/Sniper do not.
            return contains(p, "TZ") || contains(makerUpper, "TRIDENT");
        case RamBrand::Corsair:
            // CMW = Vengeance RGB Pro (DDR4), CMH = Vengeance RGB
            // Pro SL / DDR5 RGB. Plain Vengeance LPX (CMK) RGB nahi.
            return contains(p, "CMW") || contains(p, "CMH") ||
                   contains(p, "CMT") || contains(p, "CMP") ||
                   contains(makerUpper, "VENGEANCE") ||
                   contains(makerUpper, "DOMINATOR");
        case RamBrand::Kingston:
            return contains(p, "KF") && contains(p, "RGB");
        case RamBrand::Adata:
            return contains(p, "SPECTRIX") || contains(makerUpper, "SPECTRIX");
        case RamBrand::TeamGroup:
            return contains(p, "DELTA") || contains(makerUpper, "DELTA");
        case RamBrand::Geil:
            return contains(p, "LUCE") || contains(makerUpper, "LUCE");
        case RamBrand::Patriot:
            return contains(p, "PVR");
        default:
            return false;
    }
}

}  // namespace

RamModuleInfo classifyRamModule(const std::string& locator,
                                const std::string& manufacturer,
                                const std::string& partNumber,
                                uint32_t capacityMb) {
    RamModuleInfo m;
    m.locator = trim(locator);
    m.manufacturer = trim(manufacturer);
    m.partNumber = trim(partNumber);
    m.capacityMb = capacityMb;
    const std::string makerU = upperOf(m.manufacturer);
    const std::string partU = upperOf(m.partNumber);
    m.brand = brandFromStrings(makerU, partU);
    m.rgbCapable = rgbEvidence(m.brand, partU, makerU);
    const RamBackendInfo* backend = ramBackendFor(m.brand);
    if (!m.rgbCapable) {
        m.status = RamStatus::Unsupported;
        m.statusNote = "No RGB lighting identified on this module.";
    } else if (backend) {
        m.status = backend->status;
        m.statusNote = backend->controlPath;
    } else {
        m.status = RamStatus::Unsupported;
        m.statusNote = "Unknown RAM: never declared compatible.";
    }
    return m;
}

std::vector<RamModuleInfo> parseSmbiosMemoryDevices(const uint8_t* data,
                                                    size_t size) {
    std::vector<RamModuleInfo> out;
    if (!data || size < 4) return out;
    size_t off = 0;
    while (off + 4 <= size) {
        const uint8_t type = data[off];
        const uint8_t length = data[off + 1];
        if (length < 4 || off + length > size) break;  // malformed: stop
        // String-set follows the formatted area, ended by double NUL.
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
                if (p < size) ++p;  // skip NUL
            }
            if (p < size) ++p;  // final extra NUL
        }
        if (type == 127) break;  // end-of-table
        if (type == 17 && length >= 0x1B) {  // Memory Device
            auto strAt = [&](size_t idx) -> std::string {
                if (idx >= length) return "";
                const uint8_t n = data[off + idx];
                if (n == 0 || n > strings.size()) return "";
                return strings[n - 1];
            };
            const uint16_t sizeField = static_cast<uint16_t>(
                data[off + 0x0C] | (data[off + 0x0D] << 8));
            uint32_t capacityMb = 0;
            if (sizeField == 0x7FFF && length >= 0x20) {
                const uint32_t ext = static_cast<uint32_t>(data[off + 0x1C]) |
                    (static_cast<uint32_t>(data[off + 0x1D]) << 8) |
                    (static_cast<uint32_t>(data[off + 0x1E]) << 16) |
                    (static_cast<uint32_t>(data[off + 0x1F]) << 24);
                capacityMb = ext & 0x7FFFFFFFu;
            } else if (sizeField & 0x8000) {
                capacityMb = (sizeField & 0x7FFF) / 1024;  // KB -> MB
            } else {
                capacityMb = sizeField;  // already MB
            }
            if (sizeField != 0) {  // 0 = empty slot, skip
                out.push_back(classifyRamModule(
                    strAt(0x10),   // Device Locator
                    strAt(0x17),   // Manufacturer
                    strAt(0x1A),   // Part Number
                    capacityMb));
            }
        }
        if (p <= off) break;  // no progress guard
        off = p;
    }
    return out;
}

#ifdef _WIN32
std::vector<RamModuleInfo> detectRamModulesWindows() {
    const DWORD need = GetSystemFirmwareTable(0x52534D42u /* 'RSMB' */, 0, nullptr, 0);
    if (need < 8) return {};
    std::vector<uint8_t> buf(need);
    const DWORD got = GetSystemFirmwareTable(0x52534D42u /* 'RSMB' */, 0, buf.data(), need);
    if (got < 8 || got > need) return {};
    // RawSMBIOSData: 8-byte header, then the structure table.
    return parseSmbiosMemoryDevices(buf.data() + 8, got - 8);
}
#endif

RamApplyResult applyRamLighting(const RamApplyRequest& req) {
    RamApplyResult r;
    r.simulated = req.simulated;
    if (!req.module.rgbCapable) {
        r.reason = "No RGB lighting identified on this module; "
                   "nothing was sent.";
        return r;
    }
    const RamBackendInfo* backend = ramBackendFor(req.module.brand);
    const bool effectKnown =
        backend && std::find(backend->effects.begin(), backend->effects.end(),
                             req.settings.effect) != backend->effects.end();
    if (!effectKnown) {
        r.reason = "Effect '" + req.settings.effect +
                   "' is not a verified capability of this RAM family; "
                   "nothing was sent.";
        return r;
    }
    if (req.simulated) {
        // Fake transport for tests only. This is NOT hardware control
        // and must always be labelled simulated.
        r.accepted = true;
        r.reason = "SIMULATED apply accepted by the fake test transport. "
                   "No hardware was touched.";
        return r;
    }
    // Physical hardware: refuse until a protocol is verified and a
    // physical test passes. SMBus register writes without that are
    // prohibited in this project.
    r.reason = std::string(toString(req.module.brand)) + " RAM is " +
               toString(req.module.status) +
               ": no verified safe control path yet, so no command was "
               "sent. " +
               (backend ? backend->controlPath : std::string());
    return r;
}

std::vector<std::string> ramConflictAppNames(RamBrand brand) {
    switch (brand) {
        case RamBrand::GSkill:
            return {"vendor memory lighting utility",
                    "vendor motherboard utility / motherboard onboard lighting"};
        case RamBrand::Corsair:
            return {"vendor peripheral lighting service"};
        case RamBrand::Kingston:
            return {"vendor memory lighting utility", "vendor motherboard utility / motherboard onboard lighting"};
        case RamBrand::Adata:
            return {"vendor memory lighting utility", "vendor motherboard utility / motherboard onboard lighting"};
        case RamBrand::TeamGroup:
            return {"vendor memory lighting utility", "vendor motherboard utility / motherboard onboard lighting"};
        case RamBrand::Crucial:
            return {"Crucial MOD utility"};
        case RamBrand::Geil:
            return {"vendor memory lighting utility", "vendor motherboard utility / motherboard onboard lighting"};
        case RamBrand::Patriot:
            return {"vendor memory lighting utility", "vendor motherboard utility / motherboard onboard lighting"};
        case RamBrand::Klevv:
            return {"KLEVV software"};
        default:
            return {"Vendor RGB software"};
    }
}

std::vector<RamCompatibilityRow> ramCompatibilityRows() {
    std::vector<RamCompatibilityRow> rows;
    for (const auto& b : ramBackends()) {
        rows.push_back({toString(b.brand), b.family, toString(b.status),
                        b.controlPath});
    }
    return rows;
}

}  // namespace urgb
