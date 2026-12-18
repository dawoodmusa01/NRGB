#include "urgb/modules/smartlights/modules.hpp"

#include <cmath>

namespace nrgb::smart {

// LIFX LAN header (documented): 36 bytes, little-endian.
//   0  u16 size (whole packet)      2  u16 protocol:12 | addressable:1 |
//                                        tagged:1 | origin:2   (protocol=1024)
//   4  u32 source id                8  8 bytes target (MAC + 2 zero)
//  16  6 bytes reserved            22  u8 ack/res flags, 23 u8 sequence
//  24  8 bytes reserved            32  u16 message type, 34 u16 reserved
namespace {

constexpr std::uint16_t kPort = 56700;
constexpr std::uint16_t kGetService = 2;
constexpr std::uint16_t kSetColor = 102;
constexpr std::uint16_t kLightSetPower = 117;

void put_u16(std::vector<std::uint8_t>& b, std::size_t off, std::uint16_t v) {
    b[off] = static_cast<std::uint8_t>(v & 0xFF);
    b[off + 1] = static_cast<std::uint8_t>((v >> 8) & 0xFF);
}
void put_u32(std::vector<std::uint8_t>& b, std::size_t off, std::uint32_t v) {
    for (int i = 0; i < 4; ++i) {
        b[off + i] = static_cast<std::uint8_t>((v >> (8 * i)) & 0xFF);
    }
}

std::vector<std::uint8_t> header(const LifxConfig& cfg, std::uint16_t type,
                                 std::size_t payload_size) {
    std::vector<std::uint8_t> b(36 + payload_size, 0);
    put_u16(b, 0, static_cast<std::uint16_t>(b.size()));
    std::uint16_t flags = 1024;              // protocol
    flags |= static_cast<std::uint16_t>(1u << 12);  // addressable
    if (cfg.broadcast) flags |= static_cast<std::uint16_t>(1u << 13);  // tagged
    put_u16(b, 2, flags);
    put_u32(b, 4, cfg.source_id);
    for (std::size_t i = 0; i < cfg.mac.size(); ++i) b[8 + i] = cfg.mac[i];
    b[23] = cfg.sequence;
    put_u16(b, 32, type);
    return b;
}

Result validate(const LifxConfig& cfg) {
    if (!valid_host(cfg.host)) {
        return make_result(Status::InvalidArgument,
                           "invalid device host (user must supply the "
                           "device address found by discovery)");
    }
    return make_result(Status::Ok, "config valid");
}

Command udp_command(const LifxConfig& cfg, std::vector<std::uint8_t> payload,
                    const std::string& what) {
    Command cmd;
    cmd.method = "UDP";
    cmd.host = cfg.host;
    cmd.port = kPort;
    cmd.destination = "LIFX " + cfg.host + ":" + std::to_string(kPort) +
                      " (" + what + ")";
    cmd.payload = std::move(payload);
    return cmd;
}

}  // namespace

Descriptor Lifx::descriptor() {
    Descriptor d;
    d.brand = "LIFX";
    d.scope = "LIFX lights on the LAN";
    d.discovery = "documented LAN discovery: GetService (type 2) broadcast "
                  "to UDP 56700, devices answer StateService";
    d.pairing = "none in the LAN protocol; user supplies/confirms the "
                "device address on their own LAN";
    d.transport = TransportKind::Udp;
    d.port = kPort;
    d.capabilities = Capabilities{true, true, true, true, true, false};
    d.gate = Gate{Promotion::DocumentedUntestedOnHardware, false,
                  "documented LAN protocol encoded; not yet run against a "
                  "physical LIFX device"};
    return d;
}

Result Lifx::build_discovery(const LifxConfig& cfg) {
    Result v = validate(cfg);
    if (!v.ok()) return v;
    LifxConfig c = cfg;
    c.broadcast = true;
    c.mac = {};
    return make_ok(udp_command(c, header(c, kGetService, 0), "discovery"));
}

Result Lifx::build_set_colour(const LifxConfig& cfg, Rgb colour,
                              std::uint16_t kelvin,
                              std::uint32_t duration_ms) {
    Result v = validate(cfg);
    if (!v.ok()) return v;
    if (kelvin < 1500 || kelvin > 9000) {
        return make_result(Status::InvalidArgument,
                           "kelvin must be 1500..9000 for LIFX HSBK");
    }
    // HSBK payload (documented): u8 reserved, u16 hue, u16 saturation,
    // u16 brightness, u16 kelvin, u32 duration_ms. Hue/sat/brightness are
    // scaled 0..65535.
    const Hsv hsv = rgb_to_hsv(colour);
    auto scale = [](double x) {
        return static_cast<std::uint16_t>(std::lround(x * 65535.0));
    };
    auto pkt = header(cfg, kSetColor, 13);
    put_u16(pkt, 37, scale(hsv.h_deg / 360.0));
    put_u16(pkt, 39, scale(hsv.s));
    put_u16(pkt, 41, scale(hsv.v));
    put_u16(pkt, 43, kelvin);
    put_u32(pkt, 45, duration_ms);
    return make_ok(udp_command(cfg, std::move(pkt), "set colour"));
}

Result Lifx::build_set_power(const LifxConfig& cfg, bool on,
                             std::uint32_t duration_ms) {
    Result v = validate(cfg);
    if (!v.ok()) return v;
    // Light SetPower payload: u16 level (0 or 65535), u32 duration_ms.
    auto pkt = header(cfg, kLightSetPower, 6);
    put_u16(pkt, 36, on ? 65535 : 0);
    put_u32(pkt, 38, duration_ms);
    return make_ok(udp_command(cfg, std::move(pkt), "set power"));
}

Result Lifx::send_colour(const LifxConfig& cfg, Rgb colour,
                         IUdpTransport& transport, RateLimiter& limiter,
                         std::int64_t now_ms) {
    return dispatch_udp(descriptor().gate, build_set_colour(cfg, colour),
                        transport, limiter, now_ms);
}

}  // namespace nrgb::smart
