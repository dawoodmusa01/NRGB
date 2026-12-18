#pragma once
// N/RGB Native SDK Engine (urgb_core) — Version 1.00
// Copyright (C) 2026 Dawood Musa. Licensed under GPL-3.0.
//
// Original N/RGB binary protocol ("NRGB" magic, protocol v1, port 27490)
// plus a second-door compatibility translator so external lighting tools
// can communicate with N/RGB through the same safety-gated engine.
//
// Honest status & safety invariants:
//   - Only hardware actually detected on the machine is listed, with its
//     real VID/PID identity and real probed LED/zone counts (never invented).
//   - VERIFIED applies only to ASUS motherboard lighting 0B05:19AF; all other supported
//     protocol templates are EXPERIMENTAL or PENDING CAPTURE.
//   - LED state in memory updates ONLY after the driver/transport apply
//     succeeds; on any failure or refusal, state remains unchanged.
//   - PendingCapture devices, RAM (Memory), and GPU writes are always blocked.
//   - Owner-present confirmation is required before any hardware write.
//   - Flash/EEPROM persistence commands are refused (volatile writes only).
//   - Mouse controllers expose RGB only; no DPI/settings path exists.
//   - Library-only: no network server is included in this module.
//     Port 27490 (and the compat port) are protocol constants only;
//     a loopback + token server is a separate later step, so nothing
//     listens on either port today.

#include "urgb/motherboard_drivers.hpp"
#include "urgb/own_drivers.hpp"
#include "urgb/types.hpp"
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace urgb::sdk {

inline constexpr const char* kSdkVersion = "1.00";
inline constexpr uint32_t kProtocolVersion = 1;
inline constexpr uint16_t kDefaultPort = 27490;
inline constexpr uint16_t kCompatPort = 6742;
inline constexpr size_t kMaxFrameSize = 8u * 1024u * 1024u;
inline constexpr char kMagic[4] = {'N', 'R', 'G', 'B'};
inline constexpr char kCompatMagic[4] = {'O', 'R', 'G', 'B'};

enum class SdkStatus : uint32_t {
    Ok = 0,
    GenericError = 1,
    Unsupported = 2,
    NotAllowed = 3,
    InvalidId = 4,
    InvalidData = 5,
};

enum class CommandId : uint32_t {
    Ack = 1,
    GetProtocolVersion = 2,
    SetClientName = 3,
    ListControllers = 10,
    GetController = 11,
    ApplyColors = 20,
    ApplyZoneColors = 21,
    ApplySingleLed = 22,
    SetMode = 30,
    PersistMode = 31,
};

enum class DeviceKind : int32_t {
    Motherboard = 0,
    Memory = 1,
    Gpu = 2,
    Cooler = 3,
    Strip = 4,
    Keyboard = 5,
    Mouse = 6,
    Headset = 7,
    Unknown = 15,
};

enum class ZoneLayout : uint32_t {
    Single = 0,
    Linear = 1,
    Matrix = 2,
};

struct FrameHeader {
    uint32_t controllerId = 0;
    uint32_t commandId = 0;
    uint32_t payloadSize = 0;
};

struct RawFrame {
    FrameHeader header;
    std::vector<uint8_t> payload;
};

struct ZoneSpec {
    std::string id;
    std::string name;
    ZoneLayout layout = ZoneLayout::Linear;
    uint32_t minLeds = 0;
    uint32_t maxLeds = 0;
    uint32_t ledCount = 0;
};

struct ModeSpec {
    std::string name;
    int32_t modeId = 0;
    uint32_t speedMin = 0;
    uint32_t speedMax = 100;
    uint32_t speed = 50;
    uint32_t brightnessMin = 0;
    uint32_t brightnessMax = 100;
    uint32_t brightness = 100;
};

// Real detected hardware input supplied by the detection/probe layer.
// Controllers are never fabricated; if no zones or LEDs were probed,
// ledCount stays 0.
struct DetectedDevice {
    std::string backendId;
    bool isMotherboard = true;
    uint16_t vid = 0;
    uint16_t pid = 0;
    int featureReportLength = 0;
    DeviceKind kind = DeviceKind::Unknown;
    std::string name;
    std::string vendor;
    std::string transport;
    std::vector<ZoneSpec> detectedZones;
    std::vector<ModeSpec> modes;
};

struct ControllerInfo {
    uint32_t index = 0;
    std::string backendId;
    bool isMotherboard = true;
    uint16_t vid = 0;
    uint16_t pid = 0;
    int featureReportLength = 0;
    motherboard::DriverState state = motherboard::DriverState::PendingCapture;
    DeviceKind kind = DeviceKind::Unknown;
    std::string name;
    std::string vendor;
    std::string summary;
    std::string transport;
    std::vector<ZoneSpec> zones;
    std::vector<ModeSpec> modes;
    int32_t activeMode = 0;
    std::vector<RgbColor> leds;
};

// Primary-door binary wire codec ("NRGB" magic, protocol v1, little-endian).
class FrameCodec {
public:
    static std::vector<uint8_t> encode(uint32_t controllerId, CommandId cmd,
                                       const std::vector<uint8_t>& payload);
    static bool decode(const std::vector<uint8_t>& bytes, RawFrame& out,
                       std::string& error);
    static std::vector<uint8_t> encodeAck(uint32_t controllerId,
                                          CommandId ackedCmd, SdkStatus status);
    static std::vector<uint8_t> encodeController(const ControllerInfo& info);
};

// Stateful N/RGB SDK Engine backed by N/RGB's own drivers and safety gates.
class SdkEngine {
public:
    SdkEngine() = default;

    // Populates controllers strictly from actually detected hardware.
    // Clears previous state; an empty list results in 0 controllers.
    void loadDetectedDevices(const std::vector<DetectedDevice>& detected);

    size_t controllerCount() const { return controllers_.size(); }
    const ControllerInfo* controller(uint32_t index) const;

    void setOwnerPresentConfirmed(bool confirmed) { ownerConfirmed_ = confirmed; }
    bool ownerPresentConfirmed() const { return ownerConfirmed_; }
    void setClientName(std::string name) { clientName_ = std::move(name); }
    const std::string& clientName() const { return clientName_; }
    uint32_t protocolVersion() const { return protocolVersion_; }

    // Primary-door handler for decoded N/RGB v1 frames.
    std::vector<uint8_t> handleFrame(
        const RawFrame& req, motherboard::IMotherboardTransport& transport);

private:
    std::vector<ControllerInfo> controllers_;
    std::string clientName_;
    uint32_t protocolVersion_ = kProtocolVersion;
    bool ownerConfirmed_ = false;

    // Reused colour-parse buffer: apply paths do not allocate per
    // call after the first (live zero-alloc optimization, kept).
    std::vector<RgbColor> colorsBuf_;
    SdkStatus applyRange(ControllerInfo& ctrl, size_t offset,
                         std::span<const RgbColor> colors,
                         const std::string& zoneId,
                         motherboard::IMotherboardTransport& transport,
                         std::string& detail);
};

// Second-door compatibility translator: accepts standard 16-byte binary
// lighting frames from outside tools, translates them into N/RGB
// commands, executes them through SdkEngine (enforcing identical safety
// gates), and encodes the compatibility response.
class CompatTranslator {
public:
    static constexpr uint32_t kMaxCompatProtocol = 6;

    static bool isCompatFrame(const std::vector<uint8_t>& bytes);
    static std::vector<uint8_t> processBytes(
        SdkEngine& engine, const std::vector<uint8_t>& incomingBytes,
        motherboard::IMotherboardTransport& transport, std::string& error);

    uint32_t negotiatedCompatVersion() const { return compatVersion_; }

private:
    uint32_t compatVersion_ = kMaxCompatProtocol;
};

}  // namespace urgb::sdk
