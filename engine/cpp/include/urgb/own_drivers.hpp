#pragma once
#include "urgb/motherboard_drivers.hpp"
#include "urgb/modules/ram/ram_drivers.hpp"
#include "urgb/types.hpp"
#include <cstdint>
#include <string>
#include <vector>

// Own-code peripheral / RAM / GPU drivers (2026-12-14 rewrite).
//
// All code is N/RGB's own. Protocol facts were studied from the
// External Lighting Controller (GPL) extraction Dawood supplied and re-expressed here;
// no External Lighting Controller code or text is reproduced. Attribution and per-device
// status: docs/MOTHERBOARD-DRIVERS-IMPLEMENTED-2026-12-14.md.
//
// States are honest: EXPERIMENTAL = implemented, awaiting an
// owner-present physical test. PENDING CAPTURE = no established
// packet facts for that exact device; the driver refuses instead of
// inventing bytes. RAM and GPU code exists but writes stay refused
// (SMBus/SPD and GPU I2C danger); Dawood's RAM is never experimented
// on. Glorious is RGB ONLY — this header intentionally has no DPI
// or settings field, type, or function of any kind.
//
// N/RGB 1.00 additions (EXPERIMENTAL, RGB-only): NZXT Hue 2 and
// NZXT RGB & Fan Controller (LED channel 0 only; fan/pump fields
// are never written), Logitech G203 vendor peripheral lighting and G213, and
// SteelSeries Arctis 5. These builders implement static/direct/off
// colour only; animated effect modes have no established packet
// facts here and refuse as PENDING CAPTURE instead of guessing.
namespace urgb::own {

using motherboard::ApplyResult;
using motherboard::DriverState;
using motherboard::IMotherboardTransport;
using motherboard::MockMotherboardTransport;
using motherboard::Packet;

struct DeviceDriverInfo {
    std::string id;
    std::string displayName;
    uint16_t vid = 0;
    uint16_t pid = 0;
    DriverState state = DriverState::PendingCapture;
    std::string note;
};

const std::vector<DeviceDriverInfo>& deviceDrivers();
const DeviceDriverInfo* findDeviceDriver(const std::string& id);

struct ColourRequest {
    std::string zoneId;             // device-specific, "" = whole device
    std::string effect = "static";  // static|breathing|rainbow|wave|direct|off
    RgbColor color{};
    int brightness = 100;
    int speed = 50;
    std::vector<RgbColor> frame;    // per-key/per-LED direct colours
    bool profileBackupDone = false; // Glorious first-write gate
    bool ownerPresentConfirmed = false;
};

// Pure packet builder. False + real reason when the exact device has
// no established template (Bloody MS68, Glorious Model O today).
bool buildDevicePackets(const std::string& deviceId,
                        const ColourRequest& request,
                        std::vector<Packet>& out, std::string& error);

// Gated apply: exact identity is the caller's enumerated VID/PID,
// owner confirmation required, stop on first transport error.
ApplyResult applyDevice(const std::string& deviceId, uint16_t vid, uint16_t pid,
                        const ColourRequest& request,
                        IMotherboardTransport& transport);

// --- RAM: template code only, writes gate-closed ---
// Builds the write-step plan a validated template would execute for
// a colour frame, given the LED controller address/register base a
// future capture proves. The plan is data only: executeRamPlan
// always refuses today (no validated transport, SPD hard-block in
// the RAM module, physical test never done on Dawood's RAM).
struct RamPlan {
    std::vector<nrgb::ram::WriteStep> steps;
    bool executableToday = false;
    std::string refusalReason;
};
RamPlan buildRamColourPlan(uint8_t controllerAddress, uint8_t registerBase,
                           const std::vector<RgbColor>& frame, int brightness);
ApplyResult executeRamPlan(const RamPlan& plan);

// --- GPU: identification code only, detected-only ---
struct GpuDriverInfo {
    std::string vendor;
    std::string note;
    DriverState state = DriverState::PendingCapture;
};
const std::vector<GpuDriverInfo>& gpuDrivers();
// Always refuses: GPU lighting buses share I2C with power/thermal
// control; no write path exists in this build.
ApplyResult applyGpuLighting(const std::string& vendor);

}  // namespace urgb::own
