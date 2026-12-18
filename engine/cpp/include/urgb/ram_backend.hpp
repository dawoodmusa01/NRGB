#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "urgb/types.hpp"

// ---------------------------------------------------------------------------
// Universal RGB RAM support (v0.13.0).
//
// Honesty and safety contract, same as the rest of N/RGB:
//  - Detection is real: on Windows the app reads SMBIOS Type 17 memory
//    device records (manufacturer, part number, capacity, locator)
//    through GetSystemFirmwareTable. That needs no admin rights and
//    touches no hardware registers.
//  - Classification is by exact manufacturer / part-number evidence.
//    Unknown modules are never declared compatible.
//  - NO SMBus/I2C register write exists in this module. RGB RAM
//    controllers sit on the SMBus behind chipset-specific access
//    methods that need a validated backend (and usually a signed
//    driver / admin service). Until a protocol is verified AND
//    physically tested, every RAM backend refuses hardware writes
//    with a clear reason. A simulated transport exists for tests
//    only and is labelled as such everywhere it appears.
//  - Status words: VERIFIED (physical test passed - none yet),
//    COMPATIBLE (official SDK path exists, physical test pending),
//    DETECTED ONLY (identified, no safe control path yet),
//    UNSUPPORTED (no verified control path known).
// ---------------------------------------------------------------------------

namespace urgb {

enum class RamStatus { Verified, Compatible, DetectedOnly, Unsupported };
const char* toString(RamStatus s);

enum class RamBrand {
    GSkill, Corsair, Kingston, Adata, TeamGroup,
    Crucial, Geil, Patriot, Klevv, Other, Unknown
};
const char* toString(RamBrand b);

// One modular backend record per brand family. `effects` lists only
// effects the family's controller is known to offer through its
// official/verified path; it is capability information, not a claim
// that N/RGB can send them today (see `controlPath`).
struct RamBackendInfo {
    RamBrand brand = RamBrand::Unknown;
    std::string family;          // e.g. "Trident Z RGB / Neo / Royal"
    std::string controller;      // known RGB controller family, or "unknown"
    std::string transport;       // "SMBus/I2C", "vendor peripheral lighting SDK", ...
    RamStatus status = RamStatus::Unsupported;
    std::vector<std::string> effects;  // static, rainbow, breathing, ...
    bool perDimm = false;        // per-DIMM control on the known path
    bool brightness = false;
    bool speed = false;
    std::string controlPath;     // honest explanation of what is missing
    std::string conflictApps;    // vendor apps that own this hardware
};

const std::vector<RamBackendInfo>& ramBackends();
const RamBackendInfo* ramBackendFor(RamBrand brand);

// One installed module as reported by firmware (SMBIOS Type 17).
struct RamModuleInfo {
    std::string locator;         // e.g. "DIMM 1" / "ChannelA-DIMM0"
    std::string manufacturer;    // raw firmware string
    std::string partNumber;      // raw firmware string
    uint32_t capacityMb = 0;     // 0 = unknown / empty slot filtered out
    RamBrand brand = RamBrand::Unknown;
    bool rgbCapable = false;     // part-number evidence of an RGB model
    RamStatus status = RamStatus::Unsupported;
    std::string statusNote;      // honest UI wording
};

// Classify one module from firmware strings. Pure function, tested.
RamModuleInfo classifyRamModule(const std::string& locator,
                                const std::string& manufacturer,
                                const std::string& partNumber,
                                uint32_t capacityMb);

// Parse an SMBIOS structure table (the bytes after the 8-byte
// RawSMBIOSData header on Windows) into memory-device records.
// Pure function: tests feed a synthetic table, clearly simulated.
// Empty slots (size 0) are skipped. Malformed input stops parsing
// safely and returns what was fully read - never crashes, never
// invents modules.
std::vector<RamModuleInfo> parseSmbiosMemoryDevices(
    const uint8_t* data, size_t size);

#ifdef _WIN32
// Real detection on Windows: GetSystemFirmwareTable('RSMB').
// Returns an empty vector when firmware exposes no memory records.
std::vector<RamModuleInfo> detectRamModulesWindows();
#endif

// --- Control gate ---------------------------------------------------------
// Every real apply goes through here first. Today it always refuses
// for physical hardware: no RAM protocol is verified + physically
// tested yet, and SMBus writes without that are prohibited.
// `simulated` is for the fake-transport tests only and must be
// labelled simulated in any UI/report that uses it.
struct RamApplyRequest {
    RamModuleInfo module;
    EffectSettings settings;
    bool syncAllRam = false;     // apply to every selected DIMM
    bool simulated = false;      // test-only fake transport
};
struct RamApplyResult {
    bool accepted = false;
    bool simulated = false;
    std::string reason;          // why refused, or what was (not) sent
};
RamApplyResult applyRamLighting(const RamApplyRequest& req);

// Vendor apps that can own RAM lighting; used for conflict wording.
// Detection of running processes stays in conflict.cpp.
std::vector<std::string> ramConflictAppNames(RamBrand brand);

// Compatibility Center rows for RAM (one per brand backend).
struct RamCompatibilityRow {
    std::string brand;
    std::string family;
    std::string status;          // VERIFIED / COMPATIBLE / ...
    std::string note;
};
std::vector<RamCompatibilityRow> ramCompatibilityRows();

}  // namespace urgb
