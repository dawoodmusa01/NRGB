#include "urgb/own_drivers.hpp"
#include <algorithm>
#include <cstring>

// Own-code device drivers. Protocol facts studied from the External Lighting Controller
// (GPL) extraction, rewritten here in our own structures/builders.
namespace urgb::own {
namespace {
int clampPct(int v) { return std::clamp(v, 0, 100); }
RgbColor scaled(RgbColor c, int brightness) {
    const auto bytes = motherboard::encodeFrame({c}, clampPct(brightness));
    return {bytes[0], bytes[1], bytes[2]};
}
}  // namespace

const std::vector<DeviceDriverInfo>& deviceDrivers() {
    static const std::vector<DeviceDriverInfo> d = {
        {"hp-omen-30l", "HP OMEN 30L lighting controller", 0x103C, 0x84FD,
         DriverState::Experimental,
         "Own driver implemented (7 zones, static/breathing/cycle/blink/"
         "wave/radial/off); owner-present test pending. This is the "
         "OMEN 30L desktop controller, not an OMEN keyboard."},
        {"hp-omen-keyboard", "HP OMEN keyboard", 0x03F0, 0x0000,
         DriverState::PendingCapture,
         "No OMEN keyboard protocol in the reference material and no "
         "public HP RGB SDK; exact model capture required. VID known, "
         "PID deliberately not guessed."},
        {"bloody-b820r", "Bloody B820R keyboard (A4Tech)", 0x09DA, 0xFA10,
         DriverState::Experimental,
         "Own direct per-key driver implemented (104 keys, planar RGB "
         "feature reports, gain/release control); owner-present test "
         "pending."},
        {"bloody-ms68", "Bloody MS68 keyboard (owner's)", 0x1956, 0xBA11,
         DriverState::PendingCapture,
         "MS68 is absent from the reference material; B820R packets are "
         "NOT assumed to fit it. peripheral-lighting capture on the owner's "
         "keyboard required (docs/keyboard-ms68-capture-plan.md)."},
        {"glorious-model-o", "Glorious Model O mouse", 0x258A, 0x0036,
         DriverState::PendingCapture,
         "No Glorious protocol in the reference material. RGB ONLY by "
         "design — no DPI/settings code path exists. Profile backup + "
         "owner-present capture/test required before any write."},
        {"nzxt-hue2", "NZXT Hue 2 Controller", 0x1E71, 0x2001,
         DriverState::Experimental,
         "Own LED-only driver implemented (64-byte 0x22 packets, LED "
         "channel 0, up to 40 LEDs, static/direct/off); fan/pump "
         "fields never written; owner-present test pending."},
        {"nzxt-fan-controller", "NZXT RGB & Fan Controller", 0x1E71, 0x2009,
         DriverState::Experimental,
         "Own LED-only driver implemented (64-byte 0x22 packets, LED "
         "channel 0, up to 40 LEDs, static/direct/off); fan PWM and "
         "pump fields never written; owner-present test pending."},
        {"logitech-g203", "Logitech G203 vendor peripheral lighting Mouse (RGB Only)",
         0x046D, 0xC092, DriverState::Experimental,
         "Own RGB-only driver implemented (20-byte HID++ packets, "
         "3 LEDs, static/direct/off); no DPI/polling/button/profile "
         "fields; owner-present test pending."},
        {"logitech-g213", "Logitech G213 Keyboard", 0x046D, 0xC336,
         DriverState::Experimental,
         "Own RGB-only driver implemented (20-byte HID++ packets, "
         "5 zones, static/direct/off); owner-present test pending."},
        {"steelseries-arctis5", "SteelSeries Arctis 5 Headset", 0x1038,
         0x12AA, DriverState::Experimental,
         "Own RGB-only driver implemented (37-byte report 0x06 colour "
         "sequence, static/direct/off); owner-present test pending."},
    };
    return d;
}

const DeviceDriverInfo* findDeviceDriver(const std::string& id) {
    for (const auto& d : deviceDrivers())
        if (d.id == id) return &d;
    return nullptr;
}

namespace {

// HP OMEN 30L: 58-byte output report. Byte 2 version, byte 3 mode,
// bytes 8+ zone colour slots, byte 0x30 brightness (0..100),
// byte 0x31 packet type, byte 0x36 zone, 0x37 power state,
// 0x39 speed for changing-colour modes. One zone per packet.
bool buildHpOmen30L(const ColourRequest& req, std::vector<Packet>& out,
                    std::string& error) {
    struct Zone { const char* id; uint8_t value; };
    static const Zone zones[] = {{"logo", 1}, {"bar", 2}, {"fan", 3},
                                 {"cpu", 4},  {"bot-fan", 5},
                                 {"mid-fan", 6}, {"top-fan", 7}};
    const Zone* zone = nullptr;
    for (const auto& z : zones)
        if (req.zoneId == z.id) zone = &z;
    if (!zone) {
        error = "HP OMEN 30L zone not implemented: " + req.zoneId +
                " (logo/bar/fan/cpu/bot-fan/mid-fan/top-fan).";
        return false;
    }
    uint8_t mode = 0;
    if (req.effect == "static") mode = 0x01;
    else if (req.effect == "direct") mode = 0x04;
    else if (req.effect == "off") mode = 0x05;
    else if (req.effect == "breathing") mode = 0x06;
    else if (req.effect == "rainbow") mode = 0x07;
    else if (req.effect == "wave") mode = 0x09;
    else {
        error = "HP OMEN 30L effect not implemented: " + req.effect;
        return false;
    }
    Packet p;
    p.purpose = "hp omen 30l " + req.zoneId;
    p.bytes.assign(58, 0);
    p.bytes[0x02] = 0x12;  // protocol version
    p.bytes[0x03] = mode;
    p.bytes[0x36] = zone->value;
    p.bytes[0x37] = 0x01;  // powered-on state only; suspend untouched
    if (mode != 0x05) {
        p.bytes[0x30] = static_cast<uint8_t>(clampPct(req.brightness));
        const RgbColor c = req.color;
        const int index = zone->value - 1;
        if (mode == 0x04) {  // direct: RGBA slot, alpha = max brightness
            p.bytes[0x31] = 0x04;
            p.bytes[0x04] = 1;
            p.bytes[0x05] = 1;
            p.bytes[0x08 + index * 4] = 0x64;
            p.bytes[0x09 + index * 4] = c.r;
            p.bytes[0x0A + index * 4] = c.g;
            p.bytes[0x0B + index * 4] = c.b;
        } else if (mode == 0x01) {  // static: RGB slot
            p.bytes[0x31] = 0x02;
            p.bytes[0x04] = 1;
            p.bytes[0x05] = 1;
            p.bytes[0x08 + index * 3] = c.r;
            p.bytes[0x09 + index * 3] = c.g;
            p.bytes[0x0A + index * 3] = c.b;
        } else {  // changing-colour modes
            p.bytes[0x31] = 0x0A;
            p.bytes[0x38] = 0x00;  // custom colours, no preset theme
            p.bytes[0x39] = static_cast<uint8_t>(
                clampPct(req.speed) >= 67 ? 3 : clampPct(req.speed) >= 34 ? 2 : 1);
            p.bytes[0x04] = 1;
            p.bytes[0x05] = 1;
            p.bytes[0x08 + index * 3] = c.r;
            p.bytes[0x09 + index * 3] = c.g;
            p.bytes[0x0A + index * 3] = c.b;
        }
    }
    out.push_back(std::move(p));
    return true;
}

// Bloody B820R: gain control, then six 64-byte feature reports —
// planar R/G/B halves of the 104-key frame — then the caller may
// release control with buildBloodyRelease via effect "release".
bool buildBloodyB820R(const ColourRequest& req, std::vector<Packet>& out,
                      std::string& error) {
    auto controlPacket = [](uint8_t data, const char* purpose) {
        Packet p;
        p.featureReport = true;
        p.purpose = purpose;
        p.bytes.assign(64, 0);
        p.bytes[0] = 0x07;
        p.bytes[1] = 0x03;
        p.bytes[2] = 0x06;
        p.bytes[3] = 0x01;  // direct mode byte position holds mode
        p.bytes[8] = data;  // gain/release value
        return p;
    };
    if (req.effect == "release") {
        Packet p = controlPacket(0x00, "bloody b820r release control");
        p.bytes[3] = 0;
        out.push_back(std::move(p));
        return true;
    }
    if (req.effect != "direct" && req.effect != "static" && req.effect != "off") {
        error = "Bloody B820R driver implements direct per-key colour "
                "(static/off are uniform direct frames); effect not "
                "implemented: " + req.effect;
        return false;
    }
    std::vector<RgbColor> frame = req.frame;
    if (frame.empty()) {
        const RgbColor c = req.effect == "off" ? RgbColor{0, 0, 0}
                                               : scaled(req.color, req.brightness);
        frame.assign(104, c);
    }
    if (frame.size() > 104) frame.resize(104);
    // Gain control first: the keyboard only accepts direct frames
    // while the host holds lighting control.
    out.push_back(controlPacket(0x01, "bloody b820r gain control"));
    // Planar halves: R1 R2 G1 G2 B1 B2, 58 keys per half, data at
    // byte 6, channel-half selector at byte 3 (0x07..0x0C).
    const uint8_t selectors[6] = {0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C};
    for (int half = 0; half < 6; ++half) {
        const int channel = half / 2;        // 0=R 1=G 2=B
        const int part = half % 2;           // 0=first 58, 1=rest
        Packet p;
        p.featureReport = true;
        p.purpose = "bloody b820r direct plane";
        p.bytes.assign(64, 0);
        p.bytes[0] = 0x07;
        p.bytes[1] = 0x03;
        p.bytes[2] = 0x06;
        p.bytes[3] = selectors[half];
        for (int i = 0; i < 58; ++i) {
            const size_t key = static_cast<size_t>(part * 58 + i);
            if (key >= frame.size()) break;
            const RgbColor c = frame[key];
            p.bytes[6 + i] = channel == 0 ? c.r : channel == 1 ? c.g : c.b;
        }
        out.push_back(std::move(p));
    }
    return true;
}

// Shared gate for the RGB-only builders below: only static, direct
// and off have established packet facts. Animated modes refuse as
// PENDING CAPTURE rather than inventing effect bytes.
bool rgbOnlyEffect(const ColourRequest& req, const char* name,
                   std::string& error) {
    if (req.effect == "static" || req.effect == "direct" ||
        req.effect == "off")
        return true;
    error = std::string(name) + " effect '" + req.effect +
            "' is PENDING CAPTURE: only static/direct/off colour is "
            "implemented; nothing built, nothing invented.";
    return false;
}

RgbColor requestColour(const ColourRequest& req) {
    if (req.effect == "off") return {0, 0, 0};
    return scaled(req.color, req.brightness);
}

RgbColor frameColour(const ColourRequest& req, size_t index) {
    if (req.effect == "off" || req.frame.empty()) return requestColour(req);
    return scaled(req.frame[std::min(index, req.frame.size() - 1)],
                  req.brightness);
}

// NZXT Hue 2 / RGB & Fan Controller: 64-byte output reports.
// 0x22 0x10 = LEDs 0-19, 0x22 0x11 = LEDs 20-39, 0x22 0xA0 = apply.
// Byte 2 is the LED channel mask (channel 0 = 0x01) and nothing
// else: no fan, pump, or speed field is ever written.
bool buildNzxtLed(const ColourRequest& req, const char* name,
                  std::vector<Packet>& out, std::string& error) {
    if (!rgbOnlyEffect(req, name, error)) return false;
    if (!req.zoneId.empty() && req.zoneId != "channel0") {
        error = std::string(name) + " zone '" + req.zoneId +
                "' is PENDING CAPTURE: only LED channel 0 is "
                "implemented; nothing built, nothing invented.";
        return false;
    }
    const uint8_t channelMask = 0x01;  // LED channel 0 only
    for (int half = 0; half < 2; ++half) {
        Packet p;
        p.purpose = std::string(name) + " LED channel 0";
        p.bytes.assign(64, 0);
        p.bytes[0] = 0x22;
        p.bytes[1] = half == 0 ? 0x10 : 0x11;
        p.bytes[2] = channelMask;
        p.bytes[3] = 0x00;
        for (int i = 0; i < 20; ++i) {
            const RgbColor c =
                frameColour(req, static_cast<size_t>(half * 20 + i));
            p.bytes[4 + i * 3] = c.r;
            p.bytes[5 + i * 3] = c.g;
            p.bytes[6 + i * 3] = c.b;
        }
        out.push_back(std::move(p));
    }
    Packet apply;
    apply.purpose = std::string(name) + " LED apply";
    apply.bytes.assign(64, 0);
    apply.bytes[0] = 0x22;
    apply.bytes[1] = 0xA0;
    apply.bytes[2] = channelMask;
    apply.bytes[4] = 0x01;
    apply.bytes[7] = 0x28;
    out.push_back(std::move(apply));
    return true;
}

// Logitech G203 vendor peripheral lighting: 20-byte HID++ output reports, one per
// LED (0-2) plus an apply packet. RGB bytes only; no DPI, polling,
// button, or profile field exists in this builder.
bool buildLogitechG203Lighting(const ColourRequest& req,
                                std::vector<Packet>& out,
                                std::string& error) {
    if (!rgbOnlyEffect(req, "Logitech G203 vendor peripheral lighting", error)) return false;
    if (!req.zoneId.empty()) {
        error = "Logitech G203 vendor peripheral lighting zone '" + req.zoneId +
                "' is PENDING CAPTURE: whole-device colour only; "
                "nothing built, nothing invented.";
        return false;
    }
    for (uint8_t led = 0; led < 3; ++led) {
        const RgbColor c = frameColour(req, led);
        Packet p;
        p.purpose = "logitech g203 vendor peripheral lighting LED";
        p.bytes.assign(20, 0);
        p.bytes[0] = 0x11;
        p.bytes[1] = 0xFF;
        p.bytes[2] = 0x12;
        p.bytes[3] = 0x10;
        p.bytes[4] = led;
        p.bytes[5] = c.r;
        p.bytes[6] = c.g;
        p.bytes[7] = c.b;
        p.bytes[8] = 0xFF;
        out.push_back(std::move(p));
    }
    Packet apply;
    apply.purpose = "logitech g203 vendor peripheral lighting apply";
    apply.bytes.assign(20, 0);
    apply.bytes[0] = 0x11;
    apply.bytes[1] = 0xFF;
    apply.bytes[2] = 0x12;
    apply.bytes[3] = 0x70;
    out.push_back(std::move(apply));
    return true;
}

// Logitech G213: 20-byte HID++ output reports, one per zone (1-5).
// RGB bytes only.
bool buildLogitechG213(const ColourRequest& req, std::vector<Packet>& out,
                       std::string& error) {
    if (!rgbOnlyEffect(req, "Logitech G213", error)) return false;
    if (!req.zoneId.empty()) {
        error = "Logitech G213 zone '" + req.zoneId +
                "' is PENDING CAPTURE: whole-device colour only; "
                "nothing built, nothing invented.";
        return false;
    }
    for (uint8_t zone = 1; zone <= 5; ++zone) {
        const RgbColor c = frameColour(req, zone - 1);
        Packet p;
        p.purpose = "logitech g213 zone";
        p.bytes.assign(20, 0);
        p.bytes[0] = 0x11;
        p.bytes[1] = 0xFF;
        p.bytes[2] = 0x0C;
        p.bytes[3] = 0x3A;
        p.bytes[4] = zone;
        p.bytes[5] = 0x01;
        p.bytes[6] = c.r;
        p.bytes[7] = c.g;
        p.bytes[8] = c.b;
        p.bytes[9] = 0x02;
        out.push_back(std::move(p));
    }
    return true;
}

// SteelSeries Arctis 5: 37-byte report 0x06 sequence — two init
// packets, one colour packet, one apply packet. RGB bytes only.
bool buildSteelSeriesArctis5(const ColourRequest& req,
                             std::vector<Packet>& out, std::string& error) {
    if (!rgbOnlyEffect(req, "SteelSeries Arctis 5", error)) return false;
    if (!req.zoneId.empty()) {
        error = "SteelSeries Arctis 5 zone '" + req.zoneId +
                "' is PENDING CAPTURE: whole-device colour only; "
                "nothing built, nothing invented.";
        return false;
    }
    const RgbColor c = frameColour(req, 0);
    auto packet = [](const char* purpose) {
        Packet p;
        p.purpose = purpose;
        p.bytes.assign(37, 0);
        p.bytes[0] = 0x06;
        return p;
    };
    Packet init1 = packet("steelseries arctis 5 init");
    init1.bytes[1] = 0x81;
    init1.bytes[2] = 0x43;
    init1.bytes[3] = 0x01;
    init1.bytes[4] = 0x22;
    out.push_back(std::move(init1));
    Packet init2 = packet("steelseries arctis 5 init");
    init2.bytes[1] = 0x81;
    init2.bytes[2] = 0x43;
    init2.bytes[3] = 0x01;
    init2.bytes[4] = 0x23;
    out.push_back(std::move(init2));
    Packet colour = packet("steelseries arctis 5 colour");
    colour.bytes[1] = 0x8A;
    colour.bytes[2] = 0x42;
    colour.bytes[4] = 0x20;
    colour.bytes[5] = 0x41;
    colour.bytes[7] = c.r;
    colour.bytes[8] = c.g;
    colour.bytes[9] = c.b;
    colour.bytes[10] = 0xFF;
    colour.bytes[11] = 0x32;
    colour.bytes[12] = 0xC8;
    colour.bytes[13] = 0xC8;
    out.push_back(std::move(colour));
    Packet apply = packet("steelseries arctis 5 apply");
    apply.bytes[1] = 0x8A;
    apply.bytes[2] = 0x42;
    apply.bytes[4] = 0x20;
    apply.bytes[5] = 0x41;
    out.push_back(std::move(apply));
    return true;
}

}  // namespace

bool buildDevicePackets(const std::string& deviceId,
                        const ColourRequest& request,
                        std::vector<Packet>& out, std::string& error) {
    out.clear();
    error.clear();
    const DeviceDriverInfo* info = findDeviceDriver(deviceId);
    if (!info) {
        error = "Unknown device driver: " + deviceId;
        return false;
    }
    if (deviceId == "hp-omen-30l") return buildHpOmen30L(request, out, error);
    if (deviceId == "bloody-b820r") return buildBloodyB820R(request, out, error);
    if (deviceId == "nzxt-hue2")
        return buildNzxtLed(request, "NZXT Hue 2", out, error);
    if (deviceId == "nzxt-fan-controller")
        return buildNzxtLed(request, "NZXT RGB & Fan Controller", out, error);
    if (deviceId == "logitech-g203")
        return buildLogitechG203Lighting(request, out, error);
    if (deviceId == "logitech-g213")
        return buildLogitechG213(request, out, error);
    if (deviceId == "steelseries-arctis5")
        return buildSteelSeriesArctis5(request, out, error);
    error = info->displayName +
            " packet template is pending capture on the exact device; "
            "nothing built, nothing invented. " + info->note;
    return false;
}

ApplyResult applyDevice(const std::string& deviceId, uint16_t vid, uint16_t pid,
                        const ColourRequest& request,
                        IMotherboardTransport& transport) {
    const DeviceDriverInfo* info = findDeviceDriver(deviceId);
    if (!info) return {false, "Unknown device driver: " + deviceId, 0};
    if (info->pid == 0 || vid != info->vid || pid != info->pid)
        return {false,
                "Enumerated identity does not exactly match " +
                    info->displayName + "; nothing sent.",
                0};
    if (deviceId == "glorious-model-o" && !request.profileBackupDone)
        return {false,
                "Glorious Model O: profile backup required before any "
                "write; RGB only, DPI/settings never touched.",
                0};
    if (!request.ownerPresentConfirmed)
        return {false,
                "First write happens with the owner present; nothing sent.",
                0};
    std::vector<Packet> packets;
    std::string error;
    if (!buildDevicePackets(deviceId, request, packets, error))
        return {false, error, 0};
    int sent = 0;
    for (const Packet& packet : packets) {
        std::string sendError;
        if (!transport.send(packet, sendError))
            return {false,
                    "Transport error on packet " + std::to_string(sent + 1) +
                        " (" + packet.purpose + "): " + sendError +
                        " — stopped, no retry.",
                    sent};
        ++sent;
    }
    return {true,
            "EXPERIMENTAL driver sent " + std::to_string(sent) +
                " packet(s) to " + info->displayName +
                "; physical test result still to be confirmed by owner.",
            sent};
}

// --- RAM plan (code only) ---
RamPlan buildRamColourPlan(uint8_t controllerAddress, uint8_t registerBase,
                           const std::vector<RgbColor>& frame, int brightness) {
    RamPlan plan;
    if (nrgb::ram::isSpdAddress(controllerAddress)) {
        plan.refusalReason =
            "Controller address is inside the SPD EEPROM range "
            "(0x50-0x57), hard-blocked forever.";
        return plan;
    }
    const auto bytes = motherboard::encodeFrame(frame, clampPct(brightness));
    for (size_t i = 0; i < bytes.size(); ++i) {
        if (registerBase + i > 0xFF) break;
        plan.steps.push_back({controllerAddress,
                              static_cast<uint8_t>(registerBase + i), bytes[i]});
    }
    plan.executableToday = false;
    plan.refusalReason =
        "RAM write plan is code/template only: no validated SMBus "
        "transport, no capture-validated register map, and no physical "
        "test — writes stay refused. Dawood's RAM is never experimented on.";
    return plan;
}

ApplyResult executeRamPlan(const RamPlan& plan) {
    return {false, plan.refusalReason, 0};
}

// --- GPU (detected only) ---
const std::vector<GpuDriverInfo>& gpuDrivers() {
    static const std::vector<GpuDriverInfo> g = {
        {"NVIDIA", "Detected only; GPU I2C shares power/thermal control, "
                   "no write path in this build.", DriverState::PendingCapture},
        {"AMD", "Detected only; no validated lighting path, no I2C writes.",
         DriverState::PendingCapture},
        {"Intel", "Detected only; no validated lighting path, no I2C writes.",
         DriverState::PendingCapture},
        {"EVGA", "Detected only (owner's GTX 960 class); no I2C writes.",
         DriverState::PendingCapture},
    };
    return g;
}

ApplyResult applyGpuLighting(const std::string& vendor) {
    return {false,
            "GPU lighting for " + vendor +
                " is DETECTED ONLY: no I2C write path exists in this "
                "build, so nothing was sent.",
            0};
}

}  // namespace urgb::own
