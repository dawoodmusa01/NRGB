#include "urgb/modules/peripherals/module.hpp"

#include "urgb/modules/peripherals/colour_encoder.hpp"

namespace nrgb::peripherals {

const ModeCap* Capabilities::findMode(ModeKind mode) const {
    for (const ModeCap& m : modes) {
        if (m.mode == mode) {
            return &m;
        }
    }
    return nullptr;
}

bool PromotionGate::allSatisfied() const {
    return exactIdentity && captureSetComplete && templateValidated && mockTestsPass &&
           physicalTestOwnerPresent && restoreVerified && volatileOnlyOrBackedUp;
}

std::vector<std::string> PromotionGate::missing() const {
    std::vector<std::string> out;
    if (!exactIdentity) out.push_back("exact identity");
    if (!captureSetComplete) out.push_back("capture set complete");
    if (!templateValidated) out.push_back("template validated from capture");
    if (!mockTestsPass) out.push_back("mock tests pass");
    if (!physicalTestOwnerPresent) out.push_back("physical test with owner present");
    if (!restoreVerified) out.push_back("restore verified");
    if (!volatileOnlyOrBackedUp) out.push_back("volatile-only or backed-up write");
    return out;
}

const char* toString(ErrorCode code) {
    switch (code) {
        case ErrorCode::Ok: return "ok";
        case ErrorCode::InvalidRequest: return "invalid-request";
        case ErrorCode::UnsupportedPendingCapture: return "unsupported-pending-capture";
        case ErrorCode::Unsupported: return "unsupported";
        case ErrorCode::RefusedIdentityUnconfirmed: return "refused-identity-unconfirmed";
        case ErrorCode::RefusedPromotionGate: return "refused-promotion-gate";
        case ErrorCode::RefusedTemplateMissing: return "refused-template-missing";
        case ErrorCode::RefusedBackupMissing: return "refused-backup-missing";
        case ErrorCode::RefusedOwnerAbsent: return "refused-owner-absent";
        case ErrorCode::RefusedNoTransport: return "refused-no-transport";
        case ErrorCode::TransportFailure: return "transport-failure";
    }
    return "unknown";
}

std::string PeripheralModule::displayName() const {
    if (!config_.identity.model.empty()) {
        return config_.identity.model;
    }
    return config_.identity.vendor + " " + config_.identity.family + " (generic)";
}

std::optional<OpResult> PeripheralModule::checkWritePreconditions(const WriteTemplate& tmpl,
                                                                  ITransport* transport) const {
    // Order matters for honest reporting: identity first, then the gate,
    // then the template, then profile-safety, then transport presence.
    if (!config_.identity.isExact()) {
        return OpResult::failure(
            ErrorCode::RefusedIdentityUnconfirmed,
            "identity is family-level only; an exact confirmed model is required before any write");
    }
    if (!config_.gate.allSatisfied()) {
        std::string msg = "promotion gate closed; missing:";
        for (const std::string& m : config_.gate.missing()) {
            msg += " [" + m + "]";
        }
        return OpResult::failure(ErrorCode::RefusedPromotionGate, msg);
    }
    if (!tmpl.usable()) {
        return OpResult::failure(
            ErrorCode::RefusedTemplateMissing,
            "write template is empty or not validated from our own capture; refusing to guess a packet");
    }
    if (config_.capabilities.requiresBackupBeforeFirstWrite && !config_.backupTaken) {
        return OpResult::failure(
            ErrorCode::RefusedBackupMissing,
            "profile/EEPROM persistence risk: a backup must be taken before the first write");
    }
    if (config_.capabilities.requiresOwnerPresent && !config_.ownerPresent) {
        return OpResult::failure(ErrorCode::RefusedOwnerAbsent,
                                 "owner must be present for this write");
    }
    if (transport == nullptr) {
        return OpResult::failure(ErrorCode::RefusedNoTransport, "no transport supplied");
    }
    return std::nullopt;
}

OpResult PeripheralModule::sendPayload(const std::vector<std::uint8_t>& payload,
                                       ITransport* transport) {
    const TransportResult sent = transport->send(payload);
    if (!sent.ok) {
        return OpResult::failure(ErrorCode::TransportFailure,
                                 sent.error.empty() ? "transport reported failure" : sent.error,
                                 sent.bytesWritten);
    }
    if (sent.bytesWritten != payload.size()) {
        return OpResult::failure(ErrorCode::TransportFailure,
                                 "partial write: transport wrote fewer bytes than the payload",
                                 sent.bytesWritten);
    }
    return OpResult::success(sent.bytesWritten);
}

OpResult PeripheralModule::applyColour(const ColourRequest& request, ITransport* transport) {
    // Pure local validation first: no gate state can make a bad request good.
    const Capabilities& caps = config_.capabilities;
    if (request.brightnessPercent > 100) {
        return OpResult::failure(ErrorCode::InvalidRequest, "brightnessPercent must be 0..100");
    }
    if (caps.zones.empty()) {
        return OpResult::failure(ErrorCode::UnsupportedPendingCapture,
                                 "no zones declared yet; zone layout awaits capture");
    }
    if (request.zoneColours.size() != caps.zones.size()) {
        return OpResult::failure(ErrorCode::InvalidRequest,
                                 "zone colour count does not match declared zone count");
    }
    for (const ZoneCap& zone : caps.zones) {
        if (zone.support == Support::Unsupported) {
            return OpResult::failure(ErrorCode::Unsupported, "zone '" + zone.id + "' is unsupported");
        }
        if (zone.support == Support::PendingCapture) {
            return OpResult::failure(ErrorCode::UnsupportedPendingCapture,
                                     "zone '" + zone.id + "' support is pending capture validation");
        }
    }
    if (caps.brightness == Support::PendingCapture && request.brightnessPercent != 100) {
        return OpResult::failure(ErrorCode::UnsupportedPendingCapture,
                                 "brightness control is pending capture validation");
    }
    if (caps.brightness == Support::Unsupported && request.brightnessPercent != 100) {
        return OpResult::failure(ErrorCode::Unsupported, "brightness control is unsupported");
    }

    if (const auto refusal = checkWritePreconditions(config_.colourTemplate, transport)) {
        return *refusal;
    }

    std::vector<std::uint8_t> encoded;
    std::string error;
    if (!encodeZones(request.zoneColours, caps.zones.size(), request.brightnessPercent,
                     caps.channelOrder, encoded, error)) {
        return OpResult::failure(ErrorCode::InvalidRequest, error);
    }

    const WriteTemplate& tmpl = config_.colourTemplate;
    if (tmpl.colourByteOffsets.size() != encoded.size()) {
        return OpResult::failure(
            ErrorCode::RefusedTemplateMissing,
            "template colour offsets do not cover every zone channel; refusing to splice blindly");
    }
    std::vector<std::uint8_t> payload = tmpl.bytes;
    for (std::size_t i = 0; i < encoded.size(); ++i) {
        const std::size_t offset = tmpl.colourByteOffsets[i];
        if (offset >= payload.size()) {
            return OpResult::failure(ErrorCode::RefusedTemplateMissing,
                                     "template colour offset is out of range");
        }
        payload[offset] = encoded[i];
    }
    return sendPayload(payload, transport);
}

OpResult PeripheralModule::applyMode(const ModeRequest& request, ITransport* transport) {
    const Capabilities& caps = config_.capabilities;
    if (request.brightnessPercent > 100) {
        return OpResult::failure(ErrorCode::InvalidRequest, "brightnessPercent must be 0..100");
    }
    if (request.speedSpecified && request.speedPercent > 100) {
        return OpResult::failure(ErrorCode::InvalidRequest, "speedPercent must be 0..100");
    }
    const ModeCap* mode = caps.findMode(request.mode);
    if (mode == nullptr) {
        return OpResult::failure(ErrorCode::Unsupported,
                                 std::string("mode '") + toString(request.mode) +
                                     "' is not in this module's capability table");
    }
    if (mode->support == Support::Unsupported) {
        return OpResult::failure(ErrorCode::Unsupported,
                                 std::string("mode '") + toString(request.mode) + "' is unsupported");
    }
    if (mode->support == Support::PendingCapture) {
        return OpResult::failure(ErrorCode::UnsupportedPendingCapture,
                                 std::string("mode '") + toString(request.mode) +
                                     "' is pending capture validation");
    }
    if (request.speedSpecified && !mode->usesSpeed) {
        return OpResult::failure(ErrorCode::InvalidRequest,
                                 "speed was specified for a mode that does not use speed");
    }
    if (request.speedSpecified && caps.speed != Support::Supported) {
        return OpResult::failure(
            caps.speed == Support::Unsupported ? ErrorCode::Unsupported
                                               : ErrorCode::UnsupportedPendingCapture,
            "speed control is not validated for this module");
    }
    if (request.directionSpecified && !mode->usesDirection) {
        return OpResult::failure(ErrorCode::InvalidRequest,
                                 "direction was specified for a mode that does not use direction");
    }
    if (request.directionSpecified && caps.direction != Support::Supported) {
        return OpResult::failure(
            caps.direction == Support::Unsupported ? ErrorCode::Unsupported
                                                   : ErrorCode::UnsupportedPendingCapture,
            "direction control is not validated for this module");
    }
    if (request.brightnessPercent != 100 && caps.brightness != Support::Supported) {
        return OpResult::failure(
            caps.brightness == Support::Unsupported ? ErrorCode::Unsupported
                                                    : ErrorCode::UnsupportedPendingCapture,
            "brightness control is not validated for this module");
    }

    if (const auto refusal = checkWritePreconditions(config_.modeTemplate, transport)) {
        return *refusal;
    }
    return sendPayload(config_.modeTemplate.bytes, transport);
}

}  // namespace nrgb::peripherals
