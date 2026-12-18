#pragma once
#include "urgb/hid_transport.hpp"
#include "urgb/types.hpp"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

// Motherboard drivers — N/RGB's own implementation (2026-12-14).
//
// Every line of code here is ours: our structures, our naming, our
// packet builders, our safety gate. Protocol *facts* (controller
// USB identities, zone layouts, packet field meanings) were studied
// from the External Lighting Controller (GPL) extraction Dawood supplied and re-expressed
// in this implementation; no External Lighting Controller code or text is reproduced.
// See docs/MOTHERBOARD-DRIVERS-IMPLEMENTED-2026-12-14.md for the
// attribution note and per-family status.
//
// Honest states:
//   VERIFIED        — owner-present physical test passed (ASUS only).
//   EXPERIMENTAL    — driver implemented in our code, awaiting an
//                     owner-present physical test on that exact board.
//   PENDING CAPTURE — no established identity/packet facts; the
//                     driver refuses rather than inventing bytes.
// Safety invariants for every family: exact VID/PID identity match,
// owner-present confirmation before the first write, volatile writes
// only (never save-to-flash), stop on first transport error, 5V
// addressable and 12V analogue headers kept separate, and no
// SMBus/EC probing or writes anywhere in this module.
namespace urgb::motherboard {

enum class DriverState { Verified, Experimental, PendingCapture };

inline const char* stateLabel(DriverState s) {
    switch (s) {
        case DriverState::Verified: return "VERIFIED";
        case DriverState::Experimental: return "EXPERIMENTAL";
        case DriverState::PendingCapture: return "PENDING CAPTURE";
    }
    return "PENDING CAPTURE";
}

struct ModeCapability {
    std::string mode; bool usesColour = false; bool speed = false;
    bool brightnessHardware = false; bool direction = false;
};

struct Family {
    std::string id; std::string vendor; std::string ecosystem;
    std::string transport; bool verified = false;
    std::vector<std::string> zones;
    std::vector<ModeCapability> modes;
    std::string gateReason;
    DriverState state = DriverState::PendingCapture;
    bool packetBuilderImplemented = false;
};

const std::vector<Family>& families();
const Family* findFamily(const std::string& id);

// Own colour encoder: exact RGB bytes, brightness software scale.
std::vector<uint8_t> encodeFrame(const std::vector<RgbColor>& frame, int brightness);

struct ApplyResult {
    bool ok = false;
    std::string reason;
    int packetsSent = 0;
};

// Gate: VERIFIED families need a validated template + owner present.
// EXPERIMENTAL families additionally need both, and the result says
// EXPERIMENTAL out loud. PENDING CAPTURE always refuses, zero writes.
ApplyResult applyGate(const Family& family, bool templateValidated, bool ownerPresent);

// --- Controller identities (exact VID/PID sets from our catalogue) ---
struct ControllerIdentity {
    uint16_t vid = 0;
    uint16_t pid = 0;
    std::string model;
};
const std::vector<ControllerIdentity>& identitiesFor(const std::string& familyId);
const ControllerIdentity* matchIdentity(const std::string& familyId,
                                        uint16_t vid, uint16_t pid);

// --- Zones ---
enum class HeaderKind { Addressable5V, Analog12V, Onboard };
struct ZoneDef {
    std::string id;
    std::string label;
    HeaderKind kind = HeaderKind::Onboard;
    int wireIndex = -1;  // family-specific index/code, -1 = n/a
};
// Zone layout for a family. MSI's layout depends on the controller's
// feature-report length (112/162/185 zone packets, 761 per-LED);
// pass 0 when unknown and the common zones are returned.
std::vector<ZoneDef> zonesFor(const std::string& familyId,
                              int featureReportLength = 0);
const ZoneDef* findZone(const std::vector<ZoneDef>& zones, const std::string& id);

// --- Lighting request + packets ---
struct LightingRequest {
    std::string zoneId;
    std::string effect = "static";  // static|breathing|rainbow|wave|direct|off
    RgbColor color{};
    int brightness = 100;           // 0..100
    int speed = 50;                 // 0..100
    std::vector<RgbColor> frame;    // direct/per-LED colours (optional)
    int ledCount = 0;               // addressable LED count, 0 = unset
    bool rgSwap = false;            // ASRock colour-order variant flag
    // MSI zone packets carry every zone at once. When the caller has
    // read the controller's current packet, pass it here so untouched
    // zones keep their state instead of being switched off.
    std::vector<uint8_t> currentPacket;
};

struct Packet {
    std::vector<uint8_t> bytes;
    bool featureReport = false;  // true: HID feature report, else output
    std::string purpose;
};

// Build the wire packets for one request. Pure function: no I/O.
// Returns false with a real reason when the family/zone/effect or
// controller variant cannot be expressed — never invents bytes.
bool buildPackets(const std::string& familyId,
                  const ControllerIdentity& identity,
                  int featureReportLength,
                  const LightingRequest& request,
                  std::vector<Packet>& out,
                  std::string& error);

// --- Transport ---
class IMotherboardTransport {
public:
    virtual ~IMotherboardTransport() = default;
    virtual bool send(const Packet& packet, std::string& error) = 0;
};

// Test transport: records every packet, can fail at a chosen index.
class MockMotherboardTransport : public IMotherboardTransport {
public:
    std::vector<Packet> sent;
    int failAtPacket = -1;  // 0-based; -1 = never fail
    bool send(const Packet& packet, std::string& error) override {
        if (failAtPacket >= 0 &&
            static_cast<int>(sent.size()) == failAtPacket) {
            error = "mock transport failure";
            return false;
        }
        sent.push_back(packet);
        return true;
    }
};

// Real transport over an opened HID session. Feature-report packets
// go through setFeature, output packets through writeReport.
class HidMotherboardTransport : public IMotherboardTransport {
public:
    explicit HidMotherboardTransport(IHidSession& session) : session_(session) {}
    bool send(const Packet& packet, std::string& error) override {
        return packet.featureReport ? session_.setFeature(packet.bytes, error)
                                    : session_.writeReport(packet.bytes, error);
    }
private:
    IHidSession& session_;
};

struct ApplyOptions {
    bool ownerPresentConfirmed = false;  // first-write confirmation
};

// Full apply path: identity match -> gate -> build -> send in order,
// stopping at the first error. Nothing is sent when identity does
// not match exactly or the owner has not confirmed.
ApplyResult applyLighting(const std::string& familyId, uint16_t vid, uint16_t pid,
                          int featureReportLength,
                          const LightingRequest& request,
                          const ApplyOptions& options,
                          IMotherboardTransport& transport);

// Restore/off for one zone through the same gated path.
ApplyResult restoreOff(const std::string& familyId, uint16_t vid, uint16_t pid,
                       int featureReportLength, const std::string& zoneId,
                       const ApplyOptions& options,
                       IMotherboardTransport& transport);

}  // namespace urgb::motherboard
