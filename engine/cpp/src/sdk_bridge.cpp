// N/RGB Native SDK Engine (urgb_core) — Version 1.00
// Copyright (C) 2026 Dawood Musa. Licensed under GPL-3.0.

#include "urgb/sdk_bridge.hpp"
#include <algorithm>
#include <cstring>

namespace urgb::sdk {
namespace {

void writeU16(std::vector<uint8_t>& buf, uint16_t v) {
    buf.push_back(static_cast<uint8_t>(v & 0xFFu));
    buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
}

void writeU32(std::vector<uint8_t>& buf, uint32_t v) {
    buf.push_back(static_cast<uint8_t>(v & 0xFFu));
    buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    buf.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    buf.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
}

void writeI32(std::vector<uint8_t>& buf, int32_t v) {
    writeU32(buf, static_cast<uint32_t>(v));
}

void writeStr(std::vector<uint8_t>& buf, const std::string& s) {
    const uint16_t len =
        static_cast<uint16_t>(std::min<size_t>(s.size(), 65535u));
    writeU16(buf, len);
    buf.insert(buf.end(), s.begin(), s.begin() + static_cast<ptrdiff_t>(len));
}

void writeCStr(std::vector<uint8_t>& buf, const std::string& s) {
    const uint16_t len =
        static_cast<uint16_t>(std::min<size_t>(s.size() + 1, 65535u));
    writeU16(buf, len);
    const size_t copyLen = len > 0 ? static_cast<size_t>(len - 1) : 0;
    buf.insert(buf.end(), s.begin(),
               s.begin() + static_cast<ptrdiff_t>(copyLen));
    buf.push_back('\0');
}

uint16_t readU16(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) |
           (static_cast<uint16_t>(p[1]) << 8);
}

uint32_t readU32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

int32_t readI32(const uint8_t* p) {
    return static_cast<int32_t>(readU32(p));
}

motherboard::DriverState resolveHonestState(const DetectedDevice& dev) {
    if (dev.kind == DeviceKind::Memory || dev.kind == DeviceKind::Gpu) {
        return motherboard::DriverState::PendingCapture;
    }
    if (dev.isMotherboard) {
        if (dev.backendId == "asus-board-lighting" && dev.vid == 0x0B05 &&
            dev.pid == 0x19AF) {
            return motherboard::DriverState::Verified;
        }
        const auto* fam = motherboard::findFamily(dev.backendId);
        if (fam && fam->packetBuilderImplemented &&
            motherboard::matchIdentity(dev.backendId, dev.vid, dev.pid)) {
            return motherboard::DriverState::Experimental;
        }
        return motherboard::DriverState::PendingCapture;
    }
    const auto* ownDev = own::findDeviceDriver(dev.backendId);
    if (ownDev && ownDev->vid == dev.vid && ownDev->pid == dev.pid &&
        ownDev->state == motherboard::DriverState::Experimental) {
        return motherboard::DriverState::Experimental;
    }
    return motherboard::DriverState::PendingCapture;
}

std::vector<uint8_t> encodeCompatPacket(uint32_t devId, uint32_t pktId,
                                        const std::vector<uint8_t>& payload) {
    std::vector<uint8_t> out;
    out.reserve(16 + payload.size());
    for (char c : kCompatMagic) out.push_back(static_cast<uint8_t>(c));
    writeU32(out, devId);
    writeU32(out, pktId);
    writeU32(out, static_cast<uint32_t>(payload.size()));
    out.insert(out.end(), payload.begin(), payload.end());
    return out;
}

std::vector<uint8_t> encodeCompatAck(uint32_t devId, uint32_t ackedPktId,
                                     SdkStatus st) {
    std::vector<uint8_t> payload;
    payload.reserve(8);
    writeU32(payload, ackedPktId);
    writeU32(payload, static_cast<uint32_t>(st));
    return encodeCompatPacket(devId, 10 /* ACK */, payload);
}

std::vector<uint8_t> encodeCompatController(const ControllerInfo& info,
                                            uint32_t compatVer) {
    std::vector<uint8_t> body;
    writeI32(body, static_cast<int32_t>(info.kind));
    writeCStr(body, info.name);
    if (compatVer >= 1) writeCStr(body, info.vendor);
    writeCStr(body, info.summary);
    writeCStr(body, motherboard::stateLabel(info.state));
    writeCStr(body, std::string{});
    writeCStr(body, info.transport);

    const uint16_t modeCount =
        static_cast<uint16_t>(std::min<size_t>(info.modes.size(), 65535u));
    writeU16(body, modeCount);
    writeI32(body, info.activeMode);
    for (uint16_t i = 0; i < modeCount; ++i) {
        const auto& m = info.modes[i];
        writeCStr(body, m.name);
        writeI32(body, m.modeId);
        writeU32(body, 0);
        writeU32(body, m.speedMin);
        writeU32(body, m.speedMax);
        writeU32(body, 0);
        writeU32(body, 1);
        writeU32(body, m.speed);
        writeU32(body, 0);
        writeU32(body, 0);
        if (compatVer >= 3) {
            writeU32(body, m.brightnessMin);
            writeU32(body, m.brightnessMax);
            writeU32(body, m.brightness);
        }
        writeU16(body, 0);
    }

    const uint16_t zoneCount =
        static_cast<uint16_t>(std::min<size_t>(info.zones.size(), 65535u));
    writeU16(body, zoneCount);
    for (uint16_t i = 0; i < zoneCount; ++i) {
        const auto& z = info.zones[i];
        writeCStr(body, z.name);
        writeI32(body, static_cast<int32_t>(z.layout));
        writeU32(body, z.minLeds);
        writeU32(body, z.maxLeds);
        writeU32(body, z.ledCount);
        writeU16(body, 0);
        if (compatVer >= 4) writeU16(body, 0);
        if (compatVer >= 5) writeU32(body, 0);
    }

    const uint16_t ledCount =
        static_cast<uint16_t>(std::min<size_t>(info.leds.size(), 65535u));
    writeU16(body, ledCount);
    for (uint16_t i = 0; i < ledCount; ++i) {
        writeCStr(body, "LED " + std::to_string(i + 1));
        writeU32(body, i);
    }

    writeU16(body, ledCount);
    for (uint16_t i = 0; i < ledCount; ++i) {
        const RgbColor c = info.leds[i];
        body.push_back(c.r);
        body.push_back(c.g);
        body.push_back(c.b);
        body.push_back(0);
    }

    std::vector<uint8_t> payload;
    payload.reserve(4 + body.size());
    writeU32(payload, static_cast<uint32_t>(4 + body.size()));
    payload.insert(payload.end(), body.begin(), body.end());
    return encodeCompatPacket(info.index, 1 /* CONTROLLER_DATA */, payload);
}

}  // namespace

std::vector<uint8_t> FrameCodec::encode(uint32_t controllerId, CommandId cmd,
                                        const std::vector<uint8_t>& payload) {
    std::vector<uint8_t> out;
    out.reserve(16 + payload.size());
    for (char c : kMagic) out.push_back(static_cast<uint8_t>(c));
    writeU32(out, controllerId);
    writeU32(out, static_cast<uint32_t>(cmd));
    writeU32(out, static_cast<uint32_t>(payload.size()));
    out.insert(out.end(), payload.begin(), payload.end());
    return out;
}

bool FrameCodec::decode(const std::vector<uint8_t>& bytes, RawFrame& out,
                        std::string& error) {
    if (bytes.size() < 16) {
        error = "frame shorter than 16-byte NRGB header";
        return false;
    }
    if (std::memcmp(bytes.data(), kMagic, 4) != 0) {
        error = "invalid frame magic (expected NRGB)";
        return false;
    }
    const uint32_t controllerId = readU32(bytes.data() + 4);
    const uint32_t commandId = readU32(bytes.data() + 8);
    const uint32_t payloadSize = readU32(bytes.data() + 12);
    if (payloadSize > kMaxFrameSize) {
        error = "frame payload exceeds 8 MiB safety limit";
        return false;
    }
    if (bytes.size() < 16u + static_cast<size_t>(payloadSize)) {
        error = "truncated NRGB frame payload";
        return false;
    }
    out.header.controllerId = controllerId;
    out.header.commandId = commandId;
    out.header.payloadSize = payloadSize;
    out.payload.assign(
        bytes.begin() + 16,
        bytes.begin() + 16 + static_cast<ptrdiff_t>(payloadSize));
    return true;
}

std::vector<uint8_t> FrameCodec::encodeAck(uint32_t controllerId,
                                           CommandId ackedCmd,
                                           SdkStatus status) {
    std::vector<uint8_t> payload;
    payload.reserve(8);
    writeU32(payload, static_cast<uint32_t>(ackedCmd));
    writeU32(payload, static_cast<uint32_t>(status));
    return encode(controllerId, CommandId::Ack, payload);
}

std::vector<uint8_t> FrameCodec::encodeController(const ControllerInfo& info) {
    std::vector<uint8_t> body;
    writeI32(body, static_cast<int32_t>(info.kind));
    writeStr(body, info.name);
    writeStr(body, info.vendor);
    writeStr(body, info.summary);
    writeStr(body, motherboard::stateLabel(info.state));
    writeStr(body, info.transport);

    const uint16_t modeCount =
        static_cast<uint16_t>(std::min<size_t>(info.modes.size(), 65535u));
    writeU16(body, modeCount);
    writeI32(body, info.activeMode);
    for (uint16_t i = 0; i < modeCount; ++i) {
        const auto& m = info.modes[i];
        writeStr(body, m.name);
        writeI32(body, m.modeId);
        writeU32(body, m.speedMin);
        writeU32(body, m.speedMax);
        writeU32(body, m.speed);
        writeU32(body, m.brightnessMin);
        writeU32(body, m.brightnessMax);
        writeU32(body, m.brightness);
    }

    const uint16_t zoneCount =
        static_cast<uint16_t>(std::min<size_t>(info.zones.size(), 65535u));
    writeU16(body, zoneCount);
    for (uint16_t i = 0; i < zoneCount; ++i) {
        const auto& z = info.zones[i];
        writeStr(body, z.id);
        writeStr(body, z.name);
        writeU32(body, static_cast<uint32_t>(z.layout));
        writeU32(body, z.minLeds);
        writeU32(body, z.maxLeds);
        writeU32(body, z.ledCount);
    }

    const uint16_t ledCount =
        static_cast<uint16_t>(std::min<size_t>(info.leds.size(), 65535u));
    writeU16(body, ledCount);
    for (uint16_t i = 0; i < ledCount; ++i) {
        const RgbColor c = info.leds[i];
        body.push_back(c.r);
        body.push_back(c.g);
        body.push_back(c.b);
    }

    return encode(info.index, CommandId::GetController, body);
}

void SdkEngine::loadDetectedDevices(
    const std::vector<DetectedDevice>& detected) {
    controllers_.clear();
    for (const auto& dev : detected) {
        if (dev.vid == 0 && dev.pid == 0) {
            continue;  // Never register an unidentified device.
        }
        ControllerInfo info;
        info.index = static_cast<uint32_t>(controllers_.size());
        info.backendId = dev.backendId;
        info.isMotherboard = dev.isMotherboard;
        info.vid = dev.vid;
        info.pid = dev.pid;
        info.featureReportLength = dev.featureReportLength;
        info.state = resolveHonestState(dev);
        info.kind = dev.kind;
        info.name = dev.name;
        info.vendor = dev.vendor;
        info.summary = motherboard::stateLabel(info.state);
        info.transport = dev.transport;
        info.zones = dev.detectedZones;
        info.modes = dev.modes;

        uint32_t totalLeds = 0;
        for (const auto& z : info.zones) {
            totalLeds += z.ledCount;
        }
        info.leds.assign(totalLeds, RgbColor{0, 0, 0});
        controllers_.push_back(std::move(info));
    }
}

const ControllerInfo* SdkEngine::controller(uint32_t index) const {
    if (index >= controllers_.size()) return nullptr;
    return &controllers_[index];
}

SdkStatus SdkEngine::applyRange(
    ControllerInfo& ctrl, size_t offset, std::span<const RgbColor> colors,
    const std::string& zoneId, motherboard::IMotherboardTransport& transport,
    std::string& detail) {
    if (ctrl.kind == DeviceKind::Memory) {
        detail = "RAM writes are permanently blocked by N/RGB safety policy";
        return SdkStatus::NotAllowed;
    }
    if (ctrl.kind == DeviceKind::Gpu) {
        detail = "GPU writes are permanently blocked by N/RGB safety policy";
        return SdkStatus::NotAllowed;
    }
    if (ctrl.state == motherboard::DriverState::PendingCapture) {
        detail = "controller is PENDING CAPTURE; SDK write refused";
        return SdkStatus::NotAllowed;
    }
    if (!ownerConfirmed_) {
        detail = "owner-present confirmation required before SDK write";
        return SdkStatus::NotAllowed;
    }
    if (offset + colors.size() > ctrl.leds.size()) {
        detail = "LED range out of bounds";
        return SdkStatus::InvalidId;
    }

    if (ctrl.isMotherboard) {
        motherboard::LightingRequest req;
        req.zoneId = zoneId.empty() && !ctrl.zones.empty()
                         ? ctrl.zones.front().id
                         : zoneId;
        req.effect = (colors.size() <= 1) ? "static" : "direct";
        req.color = colors.empty() ? RgbColor{} : colors.front();
        req.frame.assign(colors.begin(), colors.end());
        motherboard::ApplyOptions opts;
        opts.ownerPresentConfirmed = ownerConfirmed_;
        const auto res = motherboard::applyLighting(
            ctrl.backendId, ctrl.vid, ctrl.pid, ctrl.featureReportLength, req,
            opts, transport);
        if (!res.ok) {
            detail = res.reason;
            return SdkStatus::NotAllowed;
        }
    } else {
        own::ColourRequest req;
        req.zoneId = zoneId;
        req.effect = (colors.size() <= 1) ? "static" : "direct";
        req.color = colors.empty() ? RgbColor{} : colors.front();
        req.frame.assign(colors.begin(), colors.end());
        req.ownerPresentConfirmed = ownerConfirmed_;
        const auto res = own::applyDevice(ctrl.backendId, ctrl.vid, ctrl.pid,
                                          req, transport);
        if (!res.ok) {
            detail = res.reason;
            return SdkStatus::NotAllowed;
        }
    }

    // Commit LED state ONLY after the driver apply succeeded.
    for (size_t i = 0; i < colors.size(); ++i) {
        ctrl.leds[offset + i] = colors[i];
    }
    return SdkStatus::Ok;
}

std::vector<uint8_t> SdkEngine::handleFrame(
    const RawFrame& req, motherboard::IMotherboardTransport& transport) {
    const auto cmd = static_cast<CommandId>(req.header.commandId);
    const uint32_t devId = req.header.controllerId;

    switch (cmd) {
        case CommandId::GetProtocolVersion: {
            uint32_t clientVer = kProtocolVersion;
            if (req.payload.size() >= 4) {
                clientVer = readU32(req.payload.data());
            }
            protocolVersion_ = std::min(clientVer, kProtocolVersion);
            std::vector<uint8_t> payload;
            writeU32(payload, protocolVersion_);
            return FrameCodec::encode(devId, CommandId::GetProtocolVersion,
                                      payload);
        }

        case CommandId::SetClientName: {
            std::string name(req.payload.begin(), req.payload.end());
            while (!name.empty() && name.back() == '\0') name.pop_back();
            clientName_ = std::move(name);
            return FrameCodec::encodeAck(devId, cmd, SdkStatus::Ok);
        }

        case CommandId::ListControllers: {
            std::vector<uint8_t> payload;
            writeU32(payload, static_cast<uint32_t>(controllers_.size()));
            return FrameCodec::encode(devId, CommandId::ListControllers,
                                      payload);
        }

        case CommandId::GetController: {
            if (devId >= controllers_.size()) {
                return FrameCodec::encodeAck(devId, cmd, SdkStatus::InvalidId);
            }
            return FrameCodec::encodeController(controllers_[devId]);
        }

        case CommandId::PersistMode:
            // Volatile writes only: never write flash/EEPROM.
            return FrameCodec::encodeAck(devId, cmd, SdkStatus::NotAllowed);

        case CommandId::SetMode: {
            if (devId >= controllers_.size()) {
                return FrameCodec::encodeAck(devId, cmd, SdkStatus::InvalidId);
            }
            if (req.payload.size() < 4) {
                return FrameCodec::encodeAck(devId, cmd,
                                             SdkStatus::InvalidData);
            }
            const int32_t modeIdx = readI32(req.payload.data());
            auto& ctrl = controllers_[devId];
            if (modeIdx < 0 ||
                static_cast<size_t>(modeIdx) >= ctrl.modes.size()) {
                return FrameCodec::encodeAck(devId, cmd, SdkStatus::InvalidId);
            }
            ctrl.activeMode = modeIdx;
            return FrameCodec::encodeAck(devId, cmd, SdkStatus::Ok);
        }

        case CommandId::ApplyColors: {
            if (devId >= controllers_.size()) {
                return FrameCodec::encodeAck(devId, cmd, SdkStatus::InvalidId);
            }
            if (req.payload.size() < 2) {
                return FrameCodec::encodeAck(devId, cmd,
                                             SdkStatus::InvalidData);
            }
            const uint16_t count = readU16(req.payload.data());
            if (req.payload.size() < 2u + static_cast<size_t>(count) * 3u) {
                return FrameCodec::encodeAck(devId, cmd,
                                             SdkStatus::InvalidData);
            }
            colorsBuf_.clear();
            colorsBuf_.reserve(count);
            auto& colors = colorsBuf_;
            for (uint16_t i = 0; i < count; ++i) {
                const size_t off = 2u + static_cast<size_t>(i) * 3u;
                colors.push_back({req.payload[off], req.payload[off + 1],
                                  req.payload[off + 2]});
            }
            std::string detail;
            const auto st =
                applyRange(controllers_[devId], 0, colors, "", transport, detail);
            return FrameCodec::encodeAck(devId, cmd, st);
        }

        case CommandId::ApplyZoneColors: {
            if (devId >= controllers_.size()) {
                return FrameCodec::encodeAck(devId, cmd, SdkStatus::InvalidId);
            }
            if (req.payload.size() < 6) {
                return FrameCodec::encodeAck(devId, cmd,
                                             SdkStatus::InvalidData);
            }
            const uint32_t zoneIdx = readU32(req.payload.data());
            const uint16_t count = readU16(req.payload.data() + 4);
            auto& ctrl = controllers_[devId];
            if (zoneIdx >= ctrl.zones.size()) {
                return FrameCodec::encodeAck(devId, cmd, SdkStatus::InvalidId);
            }
            if (req.payload.size() < 6u + static_cast<size_t>(count) * 3u) {
                return FrameCodec::encodeAck(devId, cmd,
                                             SdkStatus::InvalidData);
            }
            size_t offset = 0;
            for (uint32_t i = 0; i < zoneIdx; ++i) {
                offset += ctrl.zones[i].ledCount;
            }
            colorsBuf_.clear();
            colorsBuf_.reserve(count);
            auto& colors = colorsBuf_;
            for (uint16_t i = 0; i < count; ++i) {
                const size_t off = 6u + static_cast<size_t>(i) * 3u;
                colors.push_back({req.payload[off], req.payload[off + 1],
                                  req.payload[off + 2]});
            }
            std::string detail;
            const auto st = applyRange(ctrl, offset, colors,
                                       ctrl.zones[zoneIdx].id, transport,
                                       detail);
            return FrameCodec::encodeAck(devId, cmd, st);
        }

        case CommandId::ApplySingleLed: {
            if (devId >= controllers_.size()) {
                return FrameCodec::encodeAck(devId, cmd, SdkStatus::InvalidId);
            }
            if (req.payload.size() < 7) {
                return FrameCodec::encodeAck(devId, cmd,
                                             SdkStatus::InvalidData);
            }
            const int32_t ledIdx = readI32(req.payload.data());
            if (ledIdx < 0 ||
                static_cast<size_t>(ledIdx) >= controllers_[devId].leds.size()) {
                return FrameCodec::encodeAck(devId, cmd, SdkStatus::InvalidId);
            }
            RgbColor c{req.payload[4], req.payload[5], req.payload[6]};
            std::string detail;
            const auto st =
                applyRange(controllers_[devId], static_cast<size_t>(ledIdx),
                           std::span<const RgbColor>(&c, 1), "", transport, detail);
            return FrameCodec::encodeAck(devId, cmd, st);
        }

        default:
            return FrameCodec::encodeAck(devId, cmd, SdkStatus::Unsupported);
    }
}

bool CompatTranslator::isCompatFrame(const std::vector<uint8_t>& bytes) {
    return bytes.size() >= 16 && std::memcmp(bytes.data(), kCompatMagic, 4) == 0;
}

std::vector<uint8_t> CompatTranslator::processBytes(
    SdkEngine& engine, const std::vector<uint8_t>& incomingBytes,
    motherboard::IMotherboardTransport& transport, std::string& error) {
    if (incomingBytes.size() < 16) {
        error = "compatibility frame shorter than 16-byte header";
        return {};
    }
    if (std::memcmp(incomingBytes.data(), kCompatMagic, 4) != 0) {
        error = "invalid compatibility frame magic";
        return {};
    }
    const uint32_t devId = readU32(incomingBytes.data() + 4);
    const uint32_t pktId = readU32(incomingBytes.data() + 8);
    const uint32_t size = readU32(incomingBytes.data() + 12);
    if (size > kMaxFrameSize) {
        error = "compatibility frame exceeds 8 MiB safety limit";
        return {};
    }
    if (incomingBytes.size() < 16u + static_cast<size_t>(size)) {
        error = "truncated compatibility frame payload";
        return {};
    }
    const uint8_t* p = incomingBytes.data() + 16;

    // Translate incoming compatibility packet ID into N/RGB SdkEngine call.
    switch (pktId) {
        case 40 /* REQUEST_PROTOCOL_VERSION */: {
            uint32_t clientVer = kMaxCompatProtocol;
            if (size >= 4) clientVer = readU32(p);
            const uint32_t ver = std::min(clientVer, kMaxCompatProtocol);
            std::vector<uint8_t> out;
            writeU32(out, ver);
            return encodeCompatPacket(devId, pktId, out);
        }

        case 0 /* REQUEST_CONTROLLER_COUNT */: {
            std::vector<uint8_t> out;
            writeU32(out, static_cast<uint32_t>(engine.controllerCount()));
            return encodeCompatPacket(devId, pktId, out);
        }

        case 1 /* REQUEST_CONTROLLER_DATA */: {
            const auto* ctrl = engine.controller(devId);
            if (!ctrl) {
                return encodeCompatAck(devId, pktId, SdkStatus::InvalidId);
            }
            return encodeCompatController(*ctrl, kMaxCompatProtocol);
        }

        case 50 /* SET_CLIENT_NAME */: {
            RawFrame rf;
            rf.header = {devId, static_cast<uint32_t>(CommandId::SetClientName),
                         size};
            rf.payload.assign(p, p + size);
            engine.handleFrame(rf, transport);
            return encodeCompatAck(devId, pktId, SdkStatus::Ok);
        }

        case 1102 /* SAVE_MODE */: {
            RawFrame rf;
            rf.header = {devId, static_cast<uint32_t>(CommandId::PersistMode),
                         0};
            auto ack = engine.handleFrame(rf, transport);
            return encodeCompatAck(devId, pktId, SdkStatus::NotAllowed);
        }

        case 1050 /* UPDATE_LEDS */: {
            if (size < 6) {
                return encodeCompatAck(devId, pktId, SdkStatus::InvalidData);
            }
            const uint16_t count = readU16(p + 4);
            if (size < 6u + static_cast<size_t>(count) * 4u) {
                return encodeCompatAck(devId, pktId, SdkStatus::InvalidData);
            }
            RawFrame rf;
            rf.header.controllerId = devId;
            rf.header.commandId = static_cast<uint32_t>(CommandId::ApplyColors);
            writeU16(rf.payload, count);
            for (uint16_t i = 0; i < count; ++i) {
                const size_t off = 6u + static_cast<size_t>(i) * 4u;
                rf.payload.push_back(p[off]);
                rf.payload.push_back(p[off + 1]);
                rf.payload.push_back(p[off + 2]);
            }
            rf.header.payloadSize = static_cast<uint32_t>(rf.payload.size());
            auto resp = engine.handleFrame(rf, transport);
            RawFrame dec;
            std::string decErr;
            SdkStatus st = SdkStatus::GenericError;
            if (FrameCodec::decode(resp, dec, decErr) &&
                dec.payload.size() >= 8) {
                st = static_cast<SdkStatus>(readU32(dec.payload.data() + 4));
            }
            return encodeCompatAck(devId, pktId, st);
        }

        case 1052 /* UPDATE_SINGLE_LED */: {
            if (size < 8) {
                return encodeCompatAck(devId, pktId, SdkStatus::InvalidData);
            }
            RawFrame rf;
            rf.header.controllerId = devId;
            rf.header.commandId =
                static_cast<uint32_t>(CommandId::ApplySingleLed);
            writeI32(rf.payload, readI32(p));
            rf.payload.push_back(p[4]);
            rf.payload.push_back(p[5]);
            rf.payload.push_back(p[6]);
            rf.header.payloadSize = static_cast<uint32_t>(rf.payload.size());
            auto resp = engine.handleFrame(rf, transport);
            RawFrame dec;
            std::string decErr;
            SdkStatus st = SdkStatus::GenericError;
            if (FrameCodec::decode(resp, dec, decErr) &&
                dec.payload.size() >= 8) {
                st = static_cast<SdkStatus>(readU32(dec.payload.data() + 4));
            }
            return encodeCompatAck(devId, pktId, st);
        }

        default:
            return encodeCompatAck(devId, pktId, SdkStatus::Unsupported);
    }
}

}  // namespace urgb::sdk
