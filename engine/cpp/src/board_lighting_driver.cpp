#include "urgb/board_lighting_driver.hpp"
#include "urgb/effects.hpp"
#include "urgb/errors.hpp"
#include <algorithm>
#include <chrono>
#ifdef _WIN32
#include <windows.h>
#include <timeapi.h>
#endif

namespace {

// While streaming, ask Windows for 1 ms timer resolution. The
// default scheduler tick (~15.6 ms) quantizes condition-variable
// waits, so a 50 ms frame interval actually landed at 46.9 or
// 62.5 ms -- measured interval jitter of ~6 ms standard deviation,
// visible as uneven motion even when the average rate was right.
// Scoped to the worker's lifetime and always restored, including
// on the error path; a no-op on other platforms.
struct TimerResolutionGuard {
    bool active = false;
    TimerResolutionGuard() {
#ifdef _WIN32
        active = timeBeginPeriod(1) == TIMERR_NOERROR;
#endif
    }
    ~TimerResolutionGuard() {
#ifdef _WIN32
        if (active) timeEndPeriod(1);
#endif
    }
    TimerResolutionGuard(const TimerResolutionGuard&) = delete;
    TimerResolutionGuard& operator=(const TimerResolutionGuard&) = delete;
};

}  // namespace

namespace urgb {

const std::vector<BoardLightingEffect>& boardLightingEffects() {
    // Controller hardware modes. tested=false for all until Dawood
    // visually confirms each effect on his PC (light aane ke baad).
    static const std::vector<BoardLightingEffect> effects = {
        {"off", 0x00, false, false},
        {"static", 0x01, true, false},
        {"breathing", 0x02, true, false},
        {"flashing", 0x03, true, false},
        {"spectrum-cycle", 0x04, false, false},
        {"rainbow", 0x05, false, false},
        {"spectrum-breathing", 0x06, false, false},
        {"chase-fade", 0x07, true, false},
        {"spectrum-chase-fade", 0x08, false, false},
        {"chase", 0x09, true, false},
        {"spectrum-chase", 0x0A, false, false},
        {"wave", 0x0B, false, false},
        {"chase-rainbow", 0x0C, false, false},
        {"random-flicker", 0x0D, false, false},
        {"music", 0x0E, false, false},
        {"gentle-transition", 0x10, false, false},
        {"wave-propagation", 0x11, false, false},
        {"wave-propagation-pause", 0x12, false, false},
        {"red-pulse", 0x13, false, false},
        {"direct", 0xFF, true, false},
    };
    return effects;
}

const BoardLightingEffect* findBoardLightingEffect(const std::string& name) {
    for (const auto& e : boardLightingEffects())
        if (name == e.name) return &e;
    return nullptr;
}

BoardLightingEffectCapabilities boardLightingEffectCapabilities(const std::string& name) {
    BoardLightingEffectCapabilities caps;
    const bool software = name == "custom" ||
                          name == "custom-rainbow" ||
                          name == "multi-colour" ||
                          name == "comet" || name == "gradient" ||
                          name == "color-cycle" ||
                          name == "aurora-drift" ||
                          name == "meteor-rain" ||
                          name == "ocean-pulse" ||
                          name == "aurora" ||
                          name == "plasma" ||
                          name == "fire" ||
                          name == "ocean" ||
                          name == "nebula" ||
                          name == "comet-tail" ||
                          name == "ember-glow" ||
                          name == "crystal-rain" ||
                          name == "solar-flare" ||
                          name == "forest-mist" ||
                          name == "velvet-night" ||
                          name == "per-led";
    const BoardLightingEffect* effect = findBoardLightingEffect(name);
    if (!effect && !software) return caps;
    caps.known = true;
    caps.usesColor = effectUsesColour(name);
    caps.usesGradient = effectUsesGradient(name);
    // Brightness reaches every effect except off and music: static /
    // colour firmware modes scale the EC36 colour, streamed effects
    // scale every rendered frame. Music is firmware-only with no
    // colour slot we can scale, so brightness honestly does not
    // apply there (the UI never offers music).
    caps.brightnessApplies = name != "off" && name != "music";
    caps.saturationApplies = false;
    caps.illuminationApplies = false;
    caps.directionApplies = name != "off" && name != "static" && name != "music" && name != "direct" && name != "custom";
    caps.brightnessHardware = false;
    // Speed is real exactly where the renderer runs: streamed
    // multi-colour effects, software gradient effects, and
    // colour-animated effects (which stream on speed deviation).
    // Static/off/direct/custom/music have no speed byte and no
    // renderer, so speed is never claimed for them.
    caps.speedVerified = effectIsAnimated(name) && name != "music";
    EffectSettings identity;
    identity.effect = name;
    caps.streamed = effectStreams(identity);
    caps.hardwareSide = !caps.streamed && name != "direct" &&
                        name != "custom";
    caps.perHeaderColor = caps.usesColor && !caps.usesGradient &&
                          name != "direct";
    return caps;
}

std::vector<uint8_t> boardLightingPacket(std::initializer_list<uint8_t> bytes) {
    // 65 se zyada bytes buffer se bahar likhte thay (UB). Ghalat size
    // par khaali packet: HID layer usay refuse kar degi.
    if (bytes.size() > 65) return {};
    std::vector<uint8_t> packet(65, 0);
    std::copy(bytes.begin(), bytes.end(), packet.begin());
    return packet;
}

RgbColor scaleBrightness(RgbColor color, int brightnessPercent) {
    int pct = std::clamp(brightnessPercent, 0, 100);
    auto scale = [pct](uint8_t c) { return (uint8_t)((c * pct + 50) / 100); };
    return {scale(color.r), scale(color.g), scale(color.b)};
}

std::vector<uint8_t> boardLightingModePacket(int effectChannel, uint8_t mode) {
    // Effect channels are 0..4 (up to 4 ARGB headers plus the
    // onboard zone). An out-of-range channel (e.g. -1 from an
    // invalid zone key) must never wrap into a real channel byte:
    // empty packet, which the HID layer refuses.
    if (effectChannel < 0 || effectChannel > 4) return {};
    return boardLightingPacket({0xEC, 0x35, (uint8_t)effectChannel, 0x00, 0x00, mode});
}
std::vector<uint8_t> boardLightingEffectColorPacket(uint16_t mask, RgbColor color) {
    std::vector<uint8_t> packet(65, 0);
    packet[0] = 0xEC; packet[1] = 0x36;
    packet[2] = (uint8_t)(mask >> 8); packet[3] = (uint8_t)(mask & 0xFF);
    packet[4] = 0x00;
    // Colour for mask bit N lives in slot N (byte 5 + N*3), so a
    // header colour never lands in another header's slot.
    for (int bit = 0; bit < 16; ++bit) {
        if (!(mask & (1u << bit))) continue;
        packet[5 + bit * 3] = color.r;
        packet[6 + bit * 3] = color.g;
        packet[7 + bit * 3] = color.b;
    }
    return packet;
}
std::vector<uint8_t> boardLightingEffectColorPacketMulti(
    uint16_t mask, const std::vector<RgbColor>& colorsByBit) {
    std::vector<uint8_t> packet(65, 0);
    packet[0] = 0xEC; packet[1] = 0x36;
    packet[2] = (uint8_t)(mask >> 8); packet[3] = (uint8_t)(mask & 0xFF);
    packet[4] = 0x00;
    for (int bit = 0; bit < 16; ++bit) {
        if (!(mask & (1u << bit))) continue;
        if (bit >= (int)colorsByBit.size()) continue;
        packet[5 + bit * 3] = colorsByBit[bit].r;
        packet[6 + bit * 3] = colorsByBit[bit].g;
        packet[7 + bit * 3] = colorsByBit[bit].b;
    }
    return packet;
}

void boardLightingDirectFramePacketsInto(int directChannel,
                                std::span<const RgbColor> frame,
                                std::vector<BoardLightingPacket>& out) {
    out.clear();
    if (directChannel < 0 || directChannel > 4 || frame.empty() ||
        frame.size() > 255)
        return;
    const int ledCount = (int)frame.size();
    const size_t packetCount = (frame.size() + 19) / 20;
    out.resize(packetCount);
    size_t pi = 0;
    for (int offset = 0; offset < ledCount; offset += 20, ++pi) {
        int count = std::min(20, ledCount - offset);
        bool last = offset + count >= ledCount;
        BoardLightingPacket& packet = out[pi];
        packet.fill(0);
        packet[0] = 0xEC; packet[1] = 0x40;
        packet[2] = (uint8_t)(directChannel | (last ? 0x80 : 0x00));
        packet[3] = (uint8_t)(offset & 0xFF);
        packet[4] = (uint8_t)count;
        for (int i = 0; i < count; ++i) {
            packet[5 + i * 3] = frame[offset + i].r;
            packet[6 + i * 3] = frame[offset + i].g;
            packet[7 + i * 3] = frame[offset + i].b;
        }
    }
}

std::vector<std::vector<uint8_t>> boardLightingDirectFramePackets(
    int directChannel, const std::vector<RgbColor>& frame) {
    std::vector<BoardLightingPacket> fixed;
    boardLightingDirectFramePacketsInto(directChannel, frame, fixed);
    std::vector<std::vector<uint8_t>> packets;
    packets.reserve(fixed.size());
    for (const auto& packet : fixed)
        packets.emplace_back(packet.begin(), packet.end());
    return packets;
}

std::vector<std::vector<uint8_t>> boardLightingDirectPackets(int directChannel,
                                                    int ledCount,
                                                    RgbColor color) {
    std::vector<std::vector<uint8_t>> packets;
    if (directChannel < 0 || directChannel > 4 || ledCount < 1 || ledCount > 255)
        return packets;
    for (int offset = 0; offset < ledCount; offset += 20) {
        int count = std::min(20, ledCount - offset);
        bool last = offset + count >= ledCount;
        std::vector<uint8_t> packet(65, 0);
        packet[0] = 0xEC; packet[1] = 0x40;
        // Apply bit is 0x80 on the final packet only (0x10 is the
        // >255 LED offset-overflow flag, unused at our counts).
        // The start LED is the separate byte 3 below.
        packet[2] = (uint8_t)(directChannel | (last ? 0x80 : 0x00));
        packet[3] = (uint8_t)(offset & 0xFF);
        packet[4] = (uint8_t)count;
        for (int i = 0; i < count; ++i) {
            packet[5 + i * 3] = color.r;
            packet[6 + i * 3] = color.g;
            packet[7 + i * 3] = color.b;
        }
        packets.push_back(std::move(packet));
    }
    return packets;
}
std::vector<RgbColor> boardLightingCustomGradientFrame(
    const std::vector<RgbColor>& stops, int ledCount,
    int brightnessPercent, int saturation, int illumination) {
    std::vector<RgbColor> frame;
    if (stops.size() < 2 || stops.size() > 8 || ledCount < 1 ||
        ledCount > 255)
        return frame;
    frame.reserve((size_t)ledCount);
    for (int i = 0; i < ledCount; ++i) {
        // HSV shortest-hue interpolation (streaming.cpp): red->blue
        // passes through magenta, not the grey-brown of RGB lerp.
        double pos = ledCount == 1
                         ? 0.0
                         : (double)i / (double)(ledCount - 1);
        RgbColor c = gradientColourAt(stops, pos, /*wrap=*/false);
        c = adjustSaturationIllumination(c, saturation, illumination);
        frame.push_back(scaleBrightness(c, brightnessPercent));
    }
    return frame;
}

std::vector<RgbColor> boardLightingCustomGradientFrame(
    const std::vector<RgbColor>& stops, int ledCount,
    const EffectSettings& settings) {
    std::vector<RgbColor> frame;
    if (stops.size() < 2 || stops.size() > 8 || ledCount < 1 ||
        ledCount > 255)
        return frame;
    frame.reserve((size_t)ledCount);
    for (int i = 0; i < ledCount; ++i) {
        double pos = ledCount == 1
                         ? 0.0
                         : (double)i / (double)(ledCount - 1);
        RgbColor c = gradientColourAt(stops, pos, /*wrap=*/false);
        c = applyColourEngine(c, settings);
        frame.push_back(scaleBrightness(c, settings.brightness));
    }
    return frame;
}

std::vector<RgbColor> boardLightingRainbowFrame(int ledCount,
                                       int brightnessPercent) {
    if (ledCount < 1 || ledCount > 255) return {};
    EffectSettings settings;
    settings.effect = "rainbow";
    settings.brightness = brightnessPercent;
    StreamChannel channel;
    channel.ledCount = ledCount;
    return renderStreamFrame(settings, channel, 0.0);
}

std::vector<uint8_t> boardLightingSavePacket() { return boardLightingPacket({0xEC, 0x3F, 0x55}); }

// Gen1 select: the mainboard controller expects this once after
// opening, before effect/direct packets (public External Lighting Controller method).
std::vector<uint8_t> boardLightingGen1Packet() {
    return boardLightingPacket({0xEC, 0x52, 0x53, 0x00, 0x01});
}

bool boardLightingAr32Firmware(const std::string& firmware) {
    return firmware.rfind("AULA3-AR32", 0) == 0;
}

static int argbIndex(const std::string& key) {
    if (key.rfind("argb", 0) != 0) return -1;
    std::string num = key.substr(4);
    if (num.empty() ||
        num.find_first_not_of("0123456789") != std::string::npos)
        return -1;
    if (num.size() > 2) return -1;  // stoi overflow se crash na ho
    int n = std::stoi(num);
    return (n >= 1 && n <= 16) ? n : -1;
}

int boardLightingEffectChannel(const BoardLightingProbeResult& probe, const std::string& key) {
    // Effect channels are per zone, and the numbering depends on
    // the firmware family (read from the public External Lighting Controller motherboard lighting
    // mainboard driver method, 2026-12-13; no code copied):
    //  - AULA3-AR32 (Dawood's B850M-E, firmware AULA3-AR32-0309):
    //    ARGB headers are channels 0,1,2,... and the onboard zone,
    //    when the board has one, comes after them.
    //  - Other firmwares: onboard zone is channel 0 when present
    //    and headers follow it; with no onboard zone headers
    //    start at 0.
    // The old per-type numbering (all headers = 1) sent every
    // header's effect mode to one wrong channel on AR32 boards.
    int i = argbIndex(key);
    // At most 4 ARGB headers exist on this controller family, and a
    // header the probe did not count has no channel: argb4 on a
    // 3-header board would otherwise alias the onboard channel.
    if (i > 4 || (probe.discovered && i > probe.argbChannels)) return -1;
    if (boardLightingAr32Firmware(probe.firmware)) {
        if (key == "onboard") return probe.argbChannels;
        return i >= 1 ? i - 1 : -1;
    }
    if (key == "onboard") return 0;
    if (i < 1) return -1;
    return probe.mainboardLeds > 0 ? i : i - 1;
}

int boardLightingDirectChannel(const std::string& key) {
    if (key == "onboard") return 4;
    int i = argbIndex(key);
    // argb5 would alias the onboard direct channel (4); refuse it.
    return (i >= 1 && i <= 4) ? i - 1 : -1;
}

bool parseBoardLightingFirmware(const std::vector<uint8_t>& response, std::string& firmware) {
    if (response.size() < 18 || response[0] != 0xEC || response[1] != 0x02) return false;
    firmware.clear();
    for (size_t i = 2; i < 18 && response[i] != 0; ++i) {
        if (response[i] < 0x20 || response[i] > 0x7E) return false;
        firmware += (char)response[i];
    }
    return !firmware.empty();
}

bool parseBoardLightingConfigTable(const std::vector<uint8_t>& response, BoardLightingProbeResult& out) {
    if (response.size() < 64 || response[0] != 0xEC || response[1] != 0x30) return false;
    // Purani probe values nayi parse mein na rahen: ghalat table par
    // discovered/argbChannels purane sach par khade rehte thay.
    bool wasPresent = out.present;
    std::string firmware = out.firmware;
    out = BoardLightingProbeResult{};
    out.present = wasPresent;
    out.firmware = firmware;
    std::vector<uint8_t> table(response.begin() + 4, response.begin() + 64);
    out.configTable = table;
    // Table must carry the motherboard lighting magic, otherwise identity is unsure
    // and no lighting command may follow from this probe.
    if (table[0x00] != 0x1E || table[0x01] != 0x9F) return false;
    if (table[0x02] >= 1 && table[0x02] <= 4) {
        out.argbChannels = table[0x02];
        out.discovered = true;
    }
    // Real B850 (19AF) table: byte 0x02 = ARGB header count, byte
    // 0x03 = 12V RGB header count, byte 0x1B = board's own fixed
    // lights (0 is a real answer on boards with none, not unknown).
    // Per-header rows (6 bytes each) follow the first row, e.g.
    // 78 3C 00 01 00 00: row byte 0 = ceiling/max LEDs for that
    // header (0x78 = 120), row byte 1 = LED count currently
    // configured on the controller (0x3C = 60). Byte 0 is NOT the
    // configured count. Implausible values stay 0 (unknown); no
    // count is guessed and no resize command is derived from this.
    if (table[0x03] <= 4) out.rgbHeaders = table[0x03];
    if (table[0x1B] <= 16) out.mainboardLeds = table[0x1B];
    out.headerMaxLeds.clear();
    out.headerConfiguredLeds.clear();
    for (int i = 0; i < out.argbChannels; ++i) {
        int row = 6 + i * 6;
        int maxLeds = 0, configured = 0;
        if (row + 1 < 60) {
            if (table[row] >= 1) maxLeds = table[row];
            if (table[row + 1] >= 1 &&
                (maxLeds == 0 || table[row + 1] <= maxLeds))
                configured = table[row + 1];
        }
        out.headerMaxLeds.push_back(maxLeds);
        out.headerConfiguredLeds.push_back(configured);
    }
    return out.discovered;
}

bool BoardLightingDriver::probe(const DeviceRecord& device, std::string& error) {
    if (device.vid == kVid && device.pid == kPid &&
        device.category == "motherboard" && device.connection == "usb-hid" &&
        mayReceiveCommands(device.status))
        return true;
    error = formatError(ErrorCode::IdentityUnverified,
                        "not the verified ASUS motherboard lighting controller record");
    return false;
}

static bool readMarker(IHidSession& session, uint8_t marker,
                       std::vector<uint8_t>& response, std::string& error) {
    for (int i = 0; i < 5; ++i) {
        std::vector<uint8_t> report;
        std::string readError;
        if (!session.readReport(report, 1000, readError)) {
            if (!readError.empty()) { error = readError; return false; }
            return false;  // timeout
        }
        if (report.size() > 2 && report[0] == 0xEC && report[1] == marker) {
            response = std::move(report);
            return true;
        }
    }
    return false;
}

bool BoardLightingDriver::probeHardware(BoardLightingProbeResult& out, std::string& error,
                               const std::vector<HidDeviceInfo>* enumerated) {
    // Detect is an explicit re-check: streaming stops first so the
    // probe never opens a second session beside the worker's.
    std::lock_guard<std::mutex> writeLock(writeMutex_);
    stopStreamingLocked();
    out = BoardLightingProbeResult{};
    // Explicit re-check: duplicate suppression reset, taake Check
    // Again ke baad wahi apply user chahe to dobara bheja jaye.
    lastSentSignature_.clear();
    auto fail = [&](const std::string& e) {
        // Fail par purani topology bhi saaf: disconnect ke baad purane
        // probe par write nahi jayega.
        probe_ = BoardLightingProbeResult{};
        cachedInfo_.reset();
        error = e;
        return false;
    };
    if (!transport_) return fail("no HID transport on this platform");
    // Candidates: exact lighting collection (FF72/00A1) pehle, phir
    // usi controller ki baqi interfaces. Enumeration kabhi usage
    // nahi de pati (open/attrs fail, sirf path se VID/PID mila) to
    // pehle controller "not detected" ho jata tha. Har candidate
    // par identity probe (firmware + config markers) lazmi hai;
    // jo interface jawab na de, us par koi lighting command nahi
    // jata, sirf agli interface aazmai jati hai.
    std::vector<HidDeviceInfo> listed;
    if (enumerated) listed = *enumerated;
    else {
        try { listed = transport_->enumerate(); } catch (...) {}
    }
    std::vector<HidDeviceInfo> candidates;
    for (const auto& d : listed)
        if (d.vid == kVid && d.pid == kPid &&
            d.usagePage == kUsagePage && d.usage == kUsage)
            candidates.push_back(d);
    for (const auto& d : listed)
        if (d.vid == kVid && d.pid == kPid &&
            !(d.usagePage == kUsagePage && d.usage == kUsage))
            candidates.push_back(d);
    if (candidates.empty())
        return fail(formatError(ErrorCode::ControllerNotFound));
    std::string lastError;
    for (const auto& copy : candidates) {
        std::string openError;
        auto session = transport_->open(copy, openError);
        if (!session) { lastError = openError; continue; }
        BoardLightingProbeResult trial;
        trial.present = true;
        std::string stepError;
        if (!session->writeReport(boardLightingPacket({0xEC, 0x82}), stepError)) {
            lastError = stepError; continue;
        }
        std::vector<uint8_t> response;
        if (!readMarker(*session, 0x02, response, stepError) ||
            !parseBoardLightingFirmware(response, trial.firmware)) {
            lastError = stepError.empty()
                ? formatError(ErrorCode::UnexpectedReply,
                              "firmware identity not confirmed")
                : stepError;
            continue;
        }
        if (!session->writeReport(boardLightingPacket({0xEC, 0xB0}), stepError)) {
            lastError = stepError; continue;
        }
        if (!readMarker(*session, 0x30, response, stepError) ||
            !parseBoardLightingConfigTable(response, trial)) {
            lastError = stepError.empty()
                ? formatError(ErrorCode::UnexpectedReply,
                              "config table not understood")
                : stepError;
            continue;
        }
        out = trial;
        probe_ = out;
        cachedInfo_ = copy;  // apply ab enumeration ke baghair khulega
        return true;
    }
    // Controller mila tha lekin kisi interface ne pehchan nahi di:
    // present sach rakho, discovered false, command kabhi nahi.
    out.present = true;
    return fail(lastError.empty()
                    ? formatError(ErrorCode::ControllerNotFound)
                    : lastError);
}

bool BoardLightingDriver::probeDeviceLock(std::string& error) {
    if (!transport_) {
        error = "HID transport is not available on this platform";
        return false;
    }
    std::optional<HidDeviceInfo> info = cachedInfo_;
    if (!info) {
        std::vector<HidDeviceInfo> listed;
        try {
            listed = transport_->enumerate();
        } catch (...) {
            error = "HID enumeration failed";
            return false;
        }
        if (const HidDeviceInfo* found = IHidTransport::findUsageIn(
                listed, kVid, kPid, kUsagePage, kUsage))
            info = *found;
    }
    if (!info) {
        error = "verified controller collection was not found";
        return false;
    }
    auto session = transport_->open(*info, error);
    if (!session) return false;  // real open error, classified by caller
    session.reset();             // close at once; nothing was sent
    error.clear();
    return true;
}

std::vector<BoardLightingChannel> BoardLightingDriver::channels() const {
    std::vector<BoardLightingChannel> out;
    // No phantom onboard zone: the onboard channel is listed only
    // when a discovered probe actually counted mainboard LEDs.
    // A board with 0 onboard LEDs (or no probe yet) exposes just
    // its probed ARGB headers, matching controllableChannelsFor().
    if (probe_.present && probe_.discovered && probe_.mainboardLeds > 0)
        out.push_back({"onboard", "Motherboard", "Hardware test pending",
                       "laga hua hai (" +
                           std::to_string(probe_.mainboardLeds) + " LEDs)"});
    if (probe_.discovered) {
        for (int i = 1; i <= probe_.argbChannels; ++i) {
            out.push_back({"argb" + std::to_string(i),
                           "ARGB Header " + std::to_string(i),
                           "Hardware test pending", "Connected fan or strip can't be detected"});
        }
    }
    return out;
}

std::string BoardLightingDriver::wireSignature(const EffectSettings& settings,
                                      RgbColor scaledColor) const {
    // The signature must change exactly when the wire state would:
    // effect, streamed-vs-firmware path, colour, speed (animated
    // effects only -- static speed is not a wire state), saturation,
    // illumination, gradient stops, topology, selected channels,
    // LED counts and per-header overrides. Brightness is included
    // whenever it can change the output beyond the scaled colour
    // byte (streamed/multi-colour effects render from brightness
    // directly, so a black picked colour must not hide a brightness
    // change); for static black it is the same wire state and stays
    // suppressed.
    std::string sig = settings.effect;
    sig += effectStreams(settings) ? "|stream" : "|firmware";
    sig += '|' + std::to_string(scaledColor.r) + ',' +
           std::to_string(scaledColor.g) + ',' +
           std::to_string(scaledColor.b);
    if (effectIsAnimated(settings.effect) &&
        settings.effect != "music")
        sig += "|sp" + std::to_string(settings.speed);
    const bool brightnessMatters =
        effectStreams(settings) || effectUsesGradient(settings.effect) ||
        (scaledColor.r | scaledColor.g | scaledColor.b) != 0;
    if (brightnessMatters)
        sig += "|br" + std::to_string(settings.brightness);
    sig += "|ce" + std::to_string(settings.hueShift) + ',' +
           std::to_string(settings.colourSaturation) + ',' +
           std::to_string(settings.colourLightness) + ',' +
           std::to_string(settings.gamma) + ',' +
           std::to_string(settings.redGain) + ',' +
           std::to_string(settings.greenGain) + ',' +
           std::to_string(settings.blueGain);
    if (effectUsesGradient(settings.effect)) {
        for (const auto& stop : settings.customStops) {
            sig += "|stop" + std::to_string(stop.r) + ',' +
                   std::to_string(stop.g) + ',' +
                   std::to_string(stop.b);
        }
    }
    sig += "|topo" + std::to_string(probe_.argbChannels) + '/' +
           std::to_string(probe_.mainboardLeds);
    for (const auto& key : selected_) {
        sig += '|' + key;
        if (key != "onboard") {
            sig += ':' + std::to_string(headerLedCount(key));
            int i = argbIndex(key);
            if (i >= 1 && i - 1 < (int)headerColorSet_.size() &&
                headerColorSet_[i - 1]) {
                const RgbColor& raw = headerColors_[i - 1];
                sig += ":ov" + std::to_string(raw.r) + ',' +
                       std::to_string(raw.g) + ',' +
                       std::to_string(raw.b) + '@' +
                       std::to_string(headerColorBrightness_[i - 1]);
            }
        }
    }
    return sig;
}

bool BoardLightingDriver::writeSelected(const EffectSettings& settings,
                               std::string& error, bool firmwareOnly) {
    std::lock_guard<std::mutex> writeLock(writeMutex_);
    // An unacknowledged streaming HID failure blocks every further
    // lighting write at the driver level, not only in the caller's
    // safety layer: a new apply racing the failure callback must
    // never start a fresh stream (or firmware mode) on a controller
    // that just failed a write. The safety layer acknowledges the
    // failure with clearStreamError() after halting control; until
    // then nothing is sent. Read-only probeHardware stays allowed
    // so detection can still diagnose the controller.
    if (!streamError().empty()) {
        error = formatError(ErrorCode::StreamFailed,
                            "earlier failure: " + streamError());
        return false;
    }
    const bool isGradient = effectUsesGradient(settings.effect);
    const bool isSoftware = isSoftwareAnimatedEffect(settings.effect);
    const BoardLightingEffect* effect = findBoardLightingEffect(settings.effect);
    if (!effect && !isGradient && !isSoftware) {
        error = formatError(ErrorCode::EffectNotVerified,
                            "effect '" + settings.effect + "'");
        return false;
    }
    // Gradient stops ki jaanch sab se pehle: ghalat stops par device
    // khulta hi nahi, koi packet nahi jata, chalti stream bhi nahi
    // rukti (validation fail = kuch nahi badla).
    if (isGradient && (settings.customStops.size() < 2 ||
                       settings.customStops.size() > 8)) {
        error = formatError(ErrorCode::InvalidSettings,
                            "custom effect needs 2 to 8 colour stops");
        return false;
    }
    if (selected_.empty()) {
        error = formatError(ErrorCode::NoChannelSelected);
        return false;
    }
    // Adopt ki hui probe values hadood mein hon; warna mask shift
    // (1u << mainboardLeds) UB ho sakta tha.
    if (probe_.argbChannels < 0 || probe_.argbChannels > 4 ||
        probe_.mainboardLeds < 0 || probe_.mainboardLeds > 16) {
        error = formatError(ErrorCode::IdentityUnverified,
                            "motherboard topology out of range");
        return false;
    }
    if (selected_.count("onboard") && !probe_.discovered) {
        error = formatError(ErrorCode::DeviceNotDetected,
                            "motherboard channel");
        return false;
    }
    for (const auto& key : selected_) {
        if (key != "onboard" && argbIndex(key) < 1) {
            error = formatError(ErrorCode::IdentityUnverified,
                                "channel '" + key + "'");
            return false;
        }
    }
    // Validate every selected zone against the probed topology before
    // opening the device, so a bad selection sends nothing at all.
    std::vector<std::string> ordered;
    for (int i = 1; i <= probe_.argbChannels; ++i) {
        std::string key = "argb" + std::to_string(i);
        if (selected_.count(key)) ordered.push_back(key);
    }
    // A zone with no lights is skipped, never a reason to refuse
    // the zones that do have lights.
    if (selected_.count("onboard") && probe_.mainboardLeds > 0)
        ordered.push_back("onboard");
    bool onboardSkipped =
        selected_.count("onboard") && probe_.mainboardLeds == 0;
    if (ordered.empty() ||
        ordered.size() + (onboardSkipped ? 1 : 0) != selected_.size() ||
        !probe_.discovered) {
        error = formatError(ErrorCode::DeviceNotDetected,
                            "ARGB header");
        return false;
    }
    if (settings.effect == "direct" && selected_.count("onboard") &&
        probe_.mainboardLeds < 1) {
        error = formatError(ErrorCode::DeviceNotDetected,
                            "motherboard fixed LEDs");
        return false;
    }
    // Sirf onboard select ho, fixed LEDs hon hi na, aur effect rang
    // wala ho: validation packet se pehle hai, kuch nahi jata.
    if (!isGradient && effect && effect->usesColor &&
        settings.effect != "direct" && selected_.size() == 1 &&
        selected_.count("onboard") && probe_.mainboardLeds == 0) {
        error = formatError(ErrorCode::DeviceNotDetected,
                            "motherboard fixed LEDs");
        return false;
    }

    // Saturation/illumination are applied to the picked colour here
    // for the firmware EC36 path; the streaming renderer applies
    // them per frame from the same settings, so both paths show the
    // same colour. Identity: saturation 100, illumination 50.
    RgbColor adjusted = applyColourEngine(settings.color, settings);
    RgbColor color = scaleBrightness(adjusted, settings.brightness);

    const bool streamed = !firmwareOnly && effectStreams(settings);
    const bool directOneShot =
        settings.effect == "direct" || settings.effect == "custom";

    // Pre-build and validate everything before opening the device
    // (and before stopping a running stream), so a validation
    // failure sends nothing and changes nothing.
    std::vector<StreamChannel> streamChannels;
    std::vector<std::vector<std::vector<uint8_t>>> directFrames;
    for (const auto& key : ordered) {
        if (boardLightingModePacket(boardLightingEffectChannel(probe_, key), 0x00)
                .empty()) {
            error = formatError(ErrorCode::IdentityUnverified,
                                "channel '" + key + "'");
            return false;
        }
        if (streamed || directOneShot) {
            int leds = key == "onboard" ? probe_.mainboardLeds
                                        : headerLedCount(key);
            if (leds < 1 || leds > 255) {
                error = formatError(ErrorCode::DeviceNotDetected,
                                    "LED count for channel '" + key + "'");
                return false;
            }
            if (streamed) {
                StreamChannel channel;
                channel.key = key;
                channel.effectChannel =
                    boardLightingEffectChannel(probe_, key);
                channel.directChannel = boardLightingDirectChannel(key);
                channel.ledCount = leds;
                channel.colour = settings.color;
                int i = argbIndex(key);
                if (i >= 1 && i - 1 < (int)headerColorSet_.size() &&
                    headerColorSet_[i - 1]) {
                    channel.hasColourOverride = true;
                    channel.colourOverride = headerColors_[i - 1];
                    channel.overrideBrightness =
                        headerColorBrightness_[i - 1];
                }
                // Renderer must produce a frame for this effect;
                // an empty frame means no renderer, refuse here
                // rather than streaming nothing.
                if (renderStreamFrame(settings, channel, 0.0).empty()) {
                    error = formatError(ErrorCode::EffectNotVerified,
                                        "no renderer for effect '" +
                                            settings.effect + "'");
                    return false;
                }
                streamChannels.push_back(channel);
            } else {
                std::vector<std::vector<uint8_t>> packets =
                    settings.effect == "custom"
                        ? boardLightingDirectFramePackets(
                              boardLightingDirectChannel(key),
                              boardLightingCustomGradientFrame(
                                  settings.customStops, leds,
                                  settings))
                        : boardLightingDirectPackets(boardLightingDirectChannel(key),
                                            leds, color);
                if (packets.empty()) {
                    error = formatError(ErrorCode::InvalidSettings,
                                        "direct frame could not be built");
                    return false;
                }
                directFrames.push_back(std::move(packets));
            }
        } else if (key != "onboard") {
            int bit = probe_.mainboardLeds + (argbIndex(key) - 1);
            if (bit >= 16) {
                error = formatError(ErrorCode::InvalidSettings,
                                    "header colour slot outside EC36 mask");
                return false;
            }
        }
    }
    if (!transport_) {
        error = formatError(ErrorCode::TransportUnavailable);
        return false;
    }
    // Firmware restore's signature differs from streamed rainbow, so
    // the same rainbow apply after a restore starts the stream
    // instead of being suppressed: they are different wire states.
    std::string signature = wireSignature(settings, color);
    if (firmwareOnly) signature += "|restore";
    // No duplicate suppression: an identical Apply always writes.
    // External changes (vendor app, board button, sleep) can alter
    // the lights behind our back; answering "applied" without a
    // packet would be a false Synced.
    // Naya asal command hai: purani stream pehle band, taake do
    // session ek saath kabhi na likhein. Off/static/firmware/
    // restore sab yahin se stream rokte hain.
    stopStreamingLocked();

    if (streamed) {
        return startStreamingLocked(settings, streamChannels,
                                    signature, error);
    }

    // Probe wala device path cache se; cache na ho to ek dafa
    // enumerate karke yaad kar lo. Open fail par cache saaf aur
    // error wapas -- usi call mein retry kabhi nahi.
    if (!cachedInfo_) {
        const HidDeviceInfo* info =
            transport_->findUsage(kVid, kPid, kUsagePage, kUsage);
        if (!info) {
            error = formatError(ErrorCode::ControllerNotFound);
            lastSentSignature_.clear();
            return false;
        }
        cachedInfo_ = *info;
    }
    auto session = transport_->open(*cachedInfo_, error);
    if (!session) {
        cachedInfo_.reset();
        lastSentSignature_.clear();
        return false;
    }
    // Har packet ginati ke saath; koi bhi fail signature saaf kar
    // deta hai taake agli koshish aadhi halat par bharosa na kare.
    // Sessions are short-lived (open per apply) except streaming,
    // so the Gen1 select goes at the start of every session.
    auto writeCounted = [&](const std::vector<uint8_t>& packet) {
        if (!session->writeReport(packet, error)) {
            lastSentSignature_.clear();
            return false;
        }
        ++sentPackets_;
        return true;
    };
    if (!writeCounted(boardLightingGen1Packet())) return false;
    if (directOneShot) {
        for (const auto& key : ordered)
            if (!writeCounted(boardLightingModePacket(
                    boardLightingEffectChannel(probe_, key), 0xFF)))
                return false;
        for (const auto& packets : directFrames)
            for (const auto& packet : packets)
                if (!writeCounted(packet)) return false;
        lastSentSignature_ = signature;
        return true;
    }
    // Firmware effects: per selected zone, EC35 mode on that zone's
    // own effect channel, then EC36 colour with the zone's mask
    // bits -- always, colourless modes included (their colour bytes
    // are zero). EC36 slots are global: onboard occupies the first
    // mainboardLeds slots, header i sits at mainboardLeds + (i-1).
    // EC3F is never sent here (board-memory save, flash wear).
    RgbColor effectColor =
        effect && effect->usesColor ? color : RgbColor{0, 0, 0};
    for (const auto& key : ordered) {
        if (!writeCounted(boardLightingModePacket(
                boardLightingEffectChannel(probe_, key), effect->mode)))
            return false;
        if (key == "onboard") {
            if (probe_.mainboardLeds > 0) {
                uint16_t mask =
                    (uint16_t)((1u << probe_.mainboardLeds) - 1u);
                if (!writeCounted(
                        boardLightingEffectColorPacket(mask, effectColor)))
                    return false;
            }
        } else {
            int i = argbIndex(key);
            int bit = probe_.mainboardLeds + (i - 1);
            if (bit < 16) {
                RgbColor zoneColor = effectColor;
                if (effect->usesColor && i - 1 >= 0 &&
                    i - 1 < (int)headerColorSet_.size() &&
                    headerColorSet_[i - 1]) {
                    RgbColor rawAdjusted = applyColourEngine(
                        headerColors_[i - 1], settings);
                    zoneColor = scaleBrightness(
                        rawAdjusted, headerColorBrightness_[i - 1]);
                }
                // Sirf mask wale slot mein rang; baqi slots zero.
                std::vector<RgbColor> byBit(16, RgbColor{0, 0, 0});
                byBit[bit] = zoneColor;
                if (!writeCounted(boardLightingEffectColorPacketMulti(
                        (uint16_t)(1u << bit), byBit)))
                    return false;
            }
        }
    }
    lastSentSignature_ = signature;
    return true;
}

// --- streaming worker -------------------------------------------------------

void BoardLightingDriver::recordStreamError(const std::string& error) {
    std::function<void(const std::string&)> callback;
    {
        std::lock_guard<std::mutex> lock(streamStateMutex_);
        streamError_ = error;
        callback = streamErrorCallback_;
        // Freeze the phase where the failed stream left it, so a
        // later restart resumes there instead of extrapolating a
        // dead stream's phase across the whole outage.
        if (streamPhaseRunning_) {
            double elapsed = std::chrono::duration<double>(
                                 std::chrono::steady_clock::now() -
                                 streamPhaseAnchor_)
                                 .count();
            streamPhaseBase_ += elapsed * streamPhaseRate_;
            streamPhaseRunning_ = false;
        }
    }
    streaming_.store(false);
    // Callback fires on the worker thread: it must only record the
    // failure (backend sets an atomic flag); the safety halt itself
    // is applied by the protocol thread, never from here. A
    // throwing callback must never terminate the process from the
    // worker thread.
    if (callback) {
        try {
            callback(error);
        } catch (...) {
        }
    }
}

std::string BoardLightingDriver::streamError() const {
    std::lock_guard<std::mutex> lock(streamStateMutex_);
    return streamError_;
}

void BoardLightingDriver::clearStreamError() {
    std::lock_guard<std::mutex> lock(streamStateMutex_);
    streamError_.clear();
}

std::string BoardLightingDriver::streamingEffect() const {
    std::lock_guard<std::mutex> lock(streamStateMutex_);
    return streaming_.load() ? streamingEffect_ : std::string();
}

void BoardLightingDriver::stopStreamingLocked() {
    if (!streamThread_.joinable()) {
        streaming_.store(false);
        return;
    }
    {
        // Hold the wait mutex while flipping the predicate state so
        // the worker cannot check-then-wait past this stop.
        std::lock_guard<std::mutex> wakeLock(streamWakeMutex_);
        streamStop_.store(true);
        ++streamGeneration_;  // invalidate the worker's generation
    }
    streamWake_.notify_all();
    streamThread_.join();
    streaming_.store(false);
    std::lock_guard<std::mutex> lock(streamStateMutex_);
    streamingEffect_.clear();
    // Freeze the phase at the stop instant (the last frame stays
    // lit as-is); the next stream resumes from exactly here, so a
    // slider apply that restarts the worker does not jump the
    // effect back to phase 0.
    if (streamPhaseRunning_) {
        double elapsed = std::chrono::duration<double>(
                             std::chrono::steady_clock::now() -
                             streamPhaseAnchor_)
                             .count();
        streamPhaseBase_ += elapsed * streamPhaseRate_;
        streamPhaseRunning_ = false;
    }
}

void BoardLightingDriver::stopStreaming() {
    std::lock_guard<std::mutex> lock(writeMutex_);
    stopStreamingLocked();
}

bool BoardLightingDriver::startStreamingLocked(
    const EffectSettings& settings,
    const std::vector<StreamChannel>& channels,
    const std::string& signature, std::string& error) {
    // Session once, Gen1 once, EC35 0xFF once per channel, first
    // frame synchronously -- apply() success means a real frame
    // reached the controller. The worker then owns the session and
    // writes EC40 frames only (never EC36/EC3F while streaming).
    if (!cachedInfo_) {
        const HidDeviceInfo* info =
            transport_->findUsage(kVid, kPid, kUsagePage, kUsage);
        if (!info) {
            error = formatError(ErrorCode::ControllerNotFound);
            lastSentSignature_.clear();
            return false;
        }
        cachedInfo_ = *info;
    }
    auto session = transport_->open(*cachedInfo_, error);
    if (!session) {
        cachedInfo_.reset();
        lastSentSignature_.clear();
        return false;
    }
    auto writeCounted = [&](const std::vector<uint8_t>& packet) {
        if (!session->writeReport(packet, error)) {
            lastSentSignature_.clear();
            return false;
        }
        ++sentPackets_;
        return true;
    };
    if (!writeCounted(boardLightingGen1Packet())) return false;
    for (const auto& channel : channels)
        if (!writeCounted(
                boardLightingModePacket(channel.effectChannel, 0xFF)))
            return false;
    // Resume from the frozen phase of the previous stream (0 only
    // for the very first stream), anchored at the first frame so
    // the worker's elapsed-time phase continues seamlessly.
    double initialPhase;
    {
        std::lock_guard<std::mutex> lock(streamStateMutex_);
        initialPhase = streamPhaseBase_;
    }
    const auto anchor = std::chrono::steady_clock::now();
    for (const auto& channel : channels) {
        auto frame = renderStreamFrame(settings, channel, initialPhase);
        for (const auto& packet :
             boardLightingDirectFramePackets(channel.directChannel, frame))
            if (!writeCounted(packet)) return false;
    }
    {
        std::lock_guard<std::mutex> lock(streamStateMutex_);
        streamError_.clear();
        streamingEffect_ = settings.effect;
        streamPhaseBase_ = initialPhase;
        streamPhaseRate_ = speedPhaseRate(settings.speed);
        streamPhaseAnchor_ = anchor;
        streamPhaseRunning_ = true;
    }
    streamStop_.store(false);
    uint64_t generation = ++streamGeneration_;
    streaming_.store(true);
    lastSentSignature_ = signature;
    try {
        streamThread_ = std::thread(
            [this, session = std::move(session), settings, channels,
             generation, initialPhase, anchor]() mutable {
                streamWorker(std::move(session), settings, channels,
                             generation, initialPhase, anchor);
            });
    } catch (const std::exception& e) {
        // First frame reached the controller but no worker exists:
        // report failure honestly and clear the signature so a
        // later apply is not duplicate-suppressed into a frozen
        // frame that looks like a running stream.
        streaming_.store(false);
        {
            std::lock_guard<std::mutex> lock(streamStateMutex_);
            streamPhaseRunning_ = false;
        }
        lastSentSignature_.clear();
        error = formatError(ErrorCode::StreamFailed,
                            std::string("worker start failed: ") +
                                e.what());
        return false;
    }
    return true;
}

void BoardLightingDriver::streamWorker(
    std::unique_ptr<IHidSession> session, EffectSettings settings,
    std::vector<StreamChannel> channels, uint64_t generation,
    double initialPhase,
    std::chrono::steady_clock::time_point anchor) {
    // Adaptive pacing toward 60 fps (FramePacer): the interval
    // stretches to the measured render+write cost, with the old
    // 50 ms interval as the floor rate. Phase is computed from
    // elapsed time since the first frame's anchor, so if a frame
    // is late the next one jumps to the current phase instead of
    // replaying stale frames (latest frame wins / coalescing),
    // and motion speed stays exact at any sustained frame rate.
    TimerResolutionGuard timerResolution;
    const double rate = speedPhaseRate(settings.speed);
    FramePacer pacer;
    auto toMs = [](std::chrono::steady_clock::time_point t) {
        return std::chrono::duration<double, std::milli>(
                   t.time_since_epoch())
            .count();
    };
    std::vector<std::vector<RgbColor>> lastFrames;
    // Reused every frame: after the first frame per channel the
    // streaming loop performs no heap allocation for frame/packet
    // buffers (capacities only grow if LED counts grow, which
    // restarts the stream anyway).
    std::vector<RgbColor> frameBuf;
    std::vector<BoardLightingPacket> packetBuf;
    auto nextFrame =
        anchor + std::chrono::duration_cast<
                     std::chrono::steady_clock::duration>(
                     std::chrono::duration<double, std::milli>(
                         pacer.intervalMs()));
    auto stopRequested = [&] {
        return streamStop_.load() ||
               streamGeneration_.load() != generation;
    };
    try {
        while (!stopRequested()) {
            {
                std::unique_lock<std::mutex> lock(streamWakeMutex_);
                streamWake_.wait_until(lock, nextFrame, stopRequested);
            }
            if (stopRequested()) break;
            auto scheduled = nextFrame;
            auto now = std::chrono::steady_clock::now();
            double elapsed =
                std::chrono::duration<double>(now - anchor).count();
            double phase = initialPhase + elapsed * rate;
            std::string error;
            bool ok = true;
            for (size_t ci = 0; ci < channels.size(); ++ci) {
                const auto& channel = channels[ci];
                renderStreamFrameInto(settings, channel, phase,
                                      frameBuf);
                const std::vector<RgbColor>& frame = frameBuf;
                // Identical frame (per-LED, brightness 0, very
                // low speed/brightness where 8-bit rounding has
                // not moved yet): sending it again is pure HID
                // traffic and one more chance to fail, and the
                // lit colour is unchanged either way. Skip until
                // the frame changes; the pacer still measures the
                // (near-zero) cost, so pacing is unaffected.
                if (ci < lastFrames.size() && frame == lastFrames[ci])
                    continue;
                if (ci >= lastFrames.size())
                    lastFrames.resize(channels.size());
                lastFrames[ci] = frame;
                boardLightingDirectFramePacketsInto(channel.directChannel,
                                           frame, packetBuf);
                for (const auto& packet : packetBuf) {
                    // Stop is honoured between packets, not only
                    // between frames: with a slow HID write (up to
                    // the 2 s transport timeout per packet) a
                    // frame-level check could keep sending for
                    // seconds after off/restore/detect asked to
                    // stop, and block the joining thread with it.
                    if (stopRequested()) break;
                    if (!session->writeReport(
                            std::span<const uint8_t>(packet), error)) {
                        ok = false;
                        break;
                    }
                    ++sentPackets_;
                }
                if (!ok || stopRequested()) break;
            }
            if (!ok) {
                // HID error while streaming: stop immediately, no
                // retry, no further packets. The safety layer
                // halts control from the recorded error.
                recordStreamError(
                    error.empty()
                        ? formatError(ErrorCode::StreamFailed)
                        : error);
                return;
            }
            auto finish = std::chrono::steady_clock::now();
            double deadlineMs = pacer.nextDeadlineMs(
                toMs(scheduled), toMs(now), toMs(finish));
            nextFrame = std::chrono::steady_clock::time_point(
                std::chrono::duration_cast<
                    std::chrono::steady_clock::duration>(
                    std::chrono::duration<double, std::milli>(
                        deadlineMs)));
        }
    } catch (const std::exception& e) {
        // Allocation/render failure on the worker thread must stop
        // the stream through the same safety path as a HID error,
        // never terminate the process.
        recordStreamError(formatError(
            ErrorCode::StreamFailed,
            std::string("worker failed: ") + e.what()));
        return;
    } catch (...) {
        recordStreamError(formatError(ErrorCode::StreamFailed,
                                      "worker failed: unknown error"));
        return;
    }
    streaming_.store(false);
}

bool BoardLightingDriver::apply(const DeviceRecord& device, const EffectSettings& settings,
                       std::string& error) {
    if (!probe(device, error)) return false;
    EffectSettings checked = settings;
    // Record ke verified effects khaali hon to driver khud fehrist
    // nahi banata: supported claim sirf record se aata hai.
    if (!validateSettings(device, checked, error)) return false;
    return writeSelected(checked, error);
}

bool BoardLightingDriver::setHeaderLedCount(const std::string& key, int count) {
    std::lock_guard<std::mutex> lock(writeMutex_);
    int i = argbIndex(key);
    if (i < 1 || i > probe_.argbChannels) return false;
    int ceiling = (i - 1 < (int)probe_.headerMaxLeds.size() &&
                   probe_.headerMaxLeds[i - 1] > 0)
                      ? probe_.headerMaxLeds[i - 1] : kArgbDirectLeds;
    if (count < 1 || count > ceiling) return false;
    if ((int)headerLedCounts_.size() < probe_.argbChannels)
        headerLedCounts_.resize(probe_.argbChannels, 0);
    if (headerLedCounts_[i - 1] != count) {
        // Frame length is snapshotted in the worker; a resize stops
        // the stream so the next apply restarts at the new count
        // instead of silently streaming the old length.
        stopStreamingLocked();
        lastSentSignature_.clear();
    }
    headerLedCounts_[i - 1] = count;
    return true;
}

int BoardLightingDriver::headerLedCount(const std::string& key) const {
    int i = argbIndex(key);
    if (i < 1) return 0;
    // User resize setting wins; before any resize, mirror the count
    // configured on the controller, then the header ceiling.
    if (i - 1 < (int)headerLedCounts_.size() && headerLedCounts_[i - 1] > 0)
        return headerLedCounts_[i - 1];
    if (i - 1 < (int)probe_.headerConfiguredLeds.size() &&
        probe_.headerConfiguredLeds[i - 1] > 0)
        return probe_.headerConfiguredLeds[i - 1];
    if (i - 1 < (int)probe_.headerMaxLeds.size() &&
        probe_.headerMaxLeds[i - 1] > 0)
        return probe_.headerMaxLeds[i - 1];
    return kArgbDirectLeds;
}

bool BoardLightingDriver::setHeaderColor(const std::string& key, RgbColor color,
                                int brightnessPercent) {
    std::lock_guard<std::mutex> lock(writeMutex_);
    int i = argbIndex(key);
    if (i < 1 || i > probe_.argbChannels) return false;
    if ((int)headerColors_.size() < probe_.argbChannels) {
        headerColors_.resize(probe_.argbChannels, RgbColor{});
        headerColorBrightness_.resize(probe_.argbChannels, 100);
        headerColorSet_.resize(probe_.argbChannels, false);
    }
    // Stored raw with its own brightness: firmware and streamed
    // paths each apply saturation/illumination/brightness once.
    headerColors_[i - 1] = color;
    headerColorBrightness_[i - 1] =
        std::clamp(brightnessPercent, 0, 100);
    headerColorSet_[i - 1] = true;
    stopStreamingLocked();
    lastSentSignature_.clear();
    return true;
}

void BoardLightingDriver::clearHeaderColor(const std::string& key) {
    std::lock_guard<std::mutex> lock(writeMutex_);
    int i = argbIndex(key);
    if (i >= 1 && i - 1 < (int)headerColorSet_.size() &&
        headerColorSet_[i - 1]) {
        headerColorSet_[i - 1] = false;
        stopStreamingLocked();
        lastSentSignature_.clear();
    }
}

bool BoardLightingDriver::headerColor(const std::string& key, RgbColor& out) const {
    int i = argbIndex(key);
    if (i < 1 || i - 1 >= (int)headerColorSet_.size() ||
        !headerColorSet_[i - 1])
        return false;
    // Public view stays the brightness-scaled colour, as before.
    out = scaleBrightness(headerColors_[i - 1],
                          headerColorBrightness_[i - 1]);
    return true;
}

bool BoardLightingDriver::restore(const DeviceRecord& device, std::string& error) {
    if (!probe(device, error)) return false;
    // Back to motherboard lighting default rainbow, sirf selected channels par:
    // unselected header/onboard ki roshni (vendor ki ho sakti hai)
    // restore ke naam par overwrite nahi hogi. EC35 per channel
    // type only -- rainbow is colourless, so no EC36, and restore
    // never sends the EC3F board-memory save.
    if (selected_.empty()) {
        error = formatError(ErrorCode::NoChannelSelected,
                            "restore");
        return false;
    }
    EffectSettings rainbow;
    rainbow.effect = "rainbow";
    rainbow.brightness = 100;
    rainbow.speed = 50;
    rainbow.saturation = 100;
    rainbow.illumination = 50;
    // Restore always sends a real packet and is firmware rainbow
    // (not streamed): any running stream stops first.
    return writeSelected(rainbow, error, /*firmwareOnly=*/true);
}

bool BoardLightingDriver::saveToBoard(const DeviceRecord& device, std::string& error) {
    if (!probe(device, error)) return false;
    // EC3F is never sent while streaming: stop first, then save
    // the (now static) last frame state explicitly.
    std::lock_guard<std::mutex> writeLock(writeMutex_);
    stopStreamingLocked();
    if (!streamError().empty()) {
        error = formatError(ErrorCode::StreamFailed,
                            "earlier failure: " + streamError() +
                                "; nothing was saved");
        return false;
    }
    if (!probe_.discovered) {
        error = formatError(ErrorCode::IdentityUnverified,
                            "nothing was saved");
        return false;
    }
    if (!transport_) {
        error = formatError(ErrorCode::TransportUnavailable);
        return false;
    }
    if (!cachedInfo_) {
        const HidDeviceInfo* info =
            transport_->findUsage(kVid, kPid, kUsagePage, kUsage);
        if (!info) {
            error = formatError(ErrorCode::ControllerNotFound);
            return false;
        }
        cachedInfo_ = *info;
    }
    auto session = transport_->open(*cachedInfo_, error);
    if (!session) {
        cachedInfo_.reset();
        return false;
    }
    if (!session->writeReport(boardLightingGen1Packet(), error)) return false;
    ++sentPackets_;
    // The one and only EC3F 0x55 sender: explicit save to board
    // memory so the current state survives power-off.
    if (!session->writeReport(boardLightingSavePacket(), error)) return false;
    ++sentPackets_;
    return true;
}

} // namespace urgb
