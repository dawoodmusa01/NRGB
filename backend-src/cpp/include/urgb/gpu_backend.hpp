#pragma once
#include <string>
#include <vector>

namespace urgb {

// ---------------------------------------------------------------------------
// GPU detection (v1.1.0).
//
// Detection is real and read-only: on Windows the display adapters
// are enumerated through SetupAPI (device description + hardware
// IDs), no admin rights, no register access, no driver calls.
//
// Lighting control is NOT claimed. The owner's EVGA GeForce GTX 960
// is an older card; most GTX 960 models have no addressable RGB
// lighting at all, and no safe/official lighting protocol for it
// has been verified in this project. Every GPU therefore stays
// DETECTED ONLY (one of the five canonical statuses), controllable
// is always false, and no command is ever sent. A GPU moves up only
// with an exact model, a documented/official interface, and a
// physical test.
// ---------------------------------------------------------------------------

struct GpuInfo {
    std::string name;          // as reported, e.g. "NVIDIA GeForce GTX 960"
    std::string vendor;        // EVGA / NVIDIA / AMD / Intel / ...
    std::string model;         // "GeForce GTX 960" or the raw name
    std::string hardwareId;    // first PCI hardware ID, may be ""
    std::string status = "DETECTED ONLY";  // canonical five only
    bool present = true;
    bool controllable = false;  // never true without verification
    bool rgbVerified = false;   // RGB lighting proven on this exact card
    std::string note;           // honest UI wording
};

// Classify one adapter from its reported name + hardware ID.
// Pure function, unit-tested. EVGA is recognised from the name or
// the EVGA PCI subsystem vendor (SUBSYS_xxxx3842); the model is
// extracted for GeForce/Radeon/Arc names, otherwise the raw name.
GpuInfo classifyGpu(const std::string& name,
                    const std::string& hardwareId);

// Real detection on Windows (SetupAPI display class). Elsewhere an
// honest empty list: no GPU is invented on a platform with no
// reader.
std::vector<GpuInfo> detectGpus();

}  // namespace urgb
