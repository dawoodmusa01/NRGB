// Core module machinery shared by every peripheral family:
// identity, capabilities-as-data, write templates, promotion gate, and the
// safety chain every operation must pass before a transport is touched.
//
// Clean-room rule: templates ship EMPTY. A template only becomes usable when
// it was filled from our own validated capture (captureReference set), the
// 7-condition promotion gate is fully satisfied, and identity is exact.
// Nothing in this file guesses a packet.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "urgb/modules/peripherals/transport.hpp"
#include "urgb/modules/peripherals/types.hpp"

namespace nrgb::peripherals {

// Support is never claimed ahead of evidence. PendingCapture means "the UI
// may intend this, a capture has not proven it yet" and operations refuse.
enum class Support { PendingCapture, Supported, Unsupported };

struct ZoneCap {
    std::string id;
    std::string label;
    Support support = Support::PendingCapture;
};

struct ModeCap {
    ModeKind mode = ModeKind::Static;
    Support support = Support::PendingCapture;
    bool usesSpeed = false;
    bool usesDirection = false;
};

struct Capabilities {
    std::string deviceClass;  // e.g. "mouse", "keyboard/mouse/headset"
    std::vector<ZoneCap> zones;
    std::vector<ModeCap> modes;
    Support brightness = Support::PendingCapture;
    Support speed = Support::PendingCapture;
    Support direction = Support::PendingCapture;
    ChannelOrder channelOrder = ChannelOrder::Rgb;
    Support channelOrderSupport = Support::PendingCapture;
    bool perLedKnown = false;
    // A write might land in onboard profile/EEPROM storage. Unknown counts
    // as risky: until a capture proves a write is volatile-only, the
    // backup + owner-present gates apply.
    bool profilePersistenceRisk = true;
    bool requiresBackupBeforeFirstWrite = true;
    bool requiresOwnerPresent = true;

    const ModeCap* findMode(ModeKind mode) const;
};

enum class IdentityConfidence { GenericFamilyOnly, ExactConfirmed };

struct DeviceIdentity {
    std::string vendor;
    std::string family;
    std::string model;  // exact model name, empty while generic
    std::uint16_t vid = 0;
    std::uint16_t pid = 0;
    bool usbIdsConfirmed = false;  // false = catalogue gave family level only
    IdentityConfidence confidence = IdentityConfidence::GenericFamilyOnly;

    // Exact means: a specific model, confirmed, with known VID/PID.
    // A family-level resemblance is never enough to write.
    bool isExact() const {
        return confidence == IdentityConfidence::ExactConfirmed && usbIdsConfirmed && vid != 0 &&
               pid != 0 && !model.empty();
    }
};

// The 7 promotion conditions. All seven, no partial credit.
struct PromotionGate {
    bool exactIdentity = false;
    bool captureSetComplete = false;
    bool templateValidated = false;
    bool mockTestsPass = false;
    bool physicalTestOwnerPresent = false;
    bool restoreVerified = false;
    bool volatileOnlyOrBackedUp = false;

    bool allSatisfied() const;
    std::vector<std::string> missing() const;  // names of unmet conditions
};

// A write template: a captured frame skeleton plus the byte offsets where
// encoded zone colours are spliced in. Ships empty in every module here;
// filled only from our own validated captures, never from guesswork and
// never copied from another project's protocol data.
struct WriteTemplate {
    std::vector<std::uint8_t> bytes;
    std::vector<std::size_t> colourByteOffsets;  // 3 per zone, in zone order
    bool validatedFromCapture = false;
    std::string captureReference;  // which of our captures validated this

    bool usable() const {
        return validatedFromCapture && !bytes.empty() && !captureReference.empty();
    }
};

enum class ErrorCode {
    Ok,
    InvalidRequest,
    UnsupportedPendingCapture,
    Unsupported,
    RefusedIdentityUnconfirmed,
    RefusedPromotionGate,
    RefusedTemplateMissing,
    RefusedBackupMissing,
    RefusedOwnerAbsent,
    RefusedNoTransport,
    TransportFailure,
};

const char* toString(ErrorCode code);

// Every operation returns one of these. ok==true is produced in exactly one
// place: after the transport reported a complete write of the full payload.
struct OpResult {
    bool ok = false;
    ErrorCode code = ErrorCode::InvalidRequest;
    std::string message;
    std::size_t bytesWritten = 0;

    static OpResult success(std::size_t written) {
        OpResult r;
        r.ok = true;
        r.code = ErrorCode::Ok;
        r.message = "written";
        r.bytesWritten = written;
        return r;
    }
    static OpResult failure(ErrorCode c, std::string msg, std::size_t written = 0) {
        OpResult r;
        r.ok = false;
        r.code = c;
        r.message = std::move(msg);
        r.bytesWritten = written;
        return r;
    }
};

struct ColourRequest {
    std::vector<Colour> zoneColours;  // one per declared zone, in order
    std::uint8_t brightnessPercent = 100;
};

struct ModeRequest {
    ModeKind mode = ModeKind::Static;
    std::uint8_t brightnessPercent = 100;
    bool speedSpecified = false;
    std::uint8_t speedPercent = 50;
    bool directionSpecified = false;
    Direction direction = Direction::None;
};

struct ModuleConfig {
    DeviceIdentity identity;
    Capabilities capabilities;
    WriteTemplate colourTemplate;  // empty until capture-validated
    WriteTemplate modeTemplate;    // empty until capture-validated
    PromotionGate gate;            // closed by default
    bool backupTaken = false;
    bool ownerPresent = false;
};

class PeripheralModule {
public:
    explicit PeripheralModule(ModuleConfig config) : config_(std::move(config)) {}
    virtual ~PeripheralModule() = default;

    const DeviceIdentity& identity() const { return config_.identity; }
    const Capabilities& capabilities() const { return config_.capabilities; }
    const PromotionGate& gate() const { return config_.gate; }
    const WriteTemplate& colourTemplate() const { return config_.colourTemplate; }
    const WriteTemplate& modeTemplate() const { return config_.modeTemplate; }
    std::string displayName() const;

    // RGB-only operations. There is deliberately no other device-setting
    // surface on this class (no sensitivity, polling, keymap, or profile
    // editing): lighting is the whole scope.
    OpResult applyColour(const ColourRequest& request, ITransport* transport);
    OpResult applyMode(const ModeRequest& request, ITransport* transport);

protected:
    ModuleConfig config_;

private:
    // Returns a failure result if any safety gate refuses, else nullopt.
    std::optional<OpResult> checkWritePreconditions(const WriteTemplate& tmpl,
                                                    ITransport* transport) const;
    OpResult sendPayload(const std::vector<std::uint8_t>& payload, ITransport* transport);
};

}  // namespace nrgb::peripherals
