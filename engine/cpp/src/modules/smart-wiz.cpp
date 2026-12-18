#include "urgb/modules/smartlights/modules.hpp"

namespace nrgb::smart {

Descriptor Wiz::descriptor() {
    Descriptor d;
    d.brand = "WiZ";
    d.scope = "WiZ Wi-Fi bulbs (local UDP JSON)";
    d.discovery = "UDP getPilot to the LAN broadcast address on port 38899; "
                  "bulbs answer with their state";
    d.pairing = "none known for the local protocol; user supplies/confirms "
                "the bulb address on their own LAN";
    d.transport = TransportKind::Udp;
    d.port = 38899;
    d.capabilities = Capabilities{true, true, true, true, true, true};
    d.gate = Gate{Promotion::DocumentedUntestedOnHardware, false,
                  "protocol shape from public community documentation; no "
                  "official Signify public specification established and "
                  "no physical bulb tested -- weakest-documented module "
                  "here, verify on hardware before any support claim"};
    return d;
}

namespace {
Command udp_json(const std::string& host, std::string json,
                 const std::string& what) {
    Command cmd;
    cmd.method = "UDP";
    cmd.host = host;
    cmd.port = 38899;
    cmd.destination = "WiZ " + host + ":38899 (" + what + ")";
    cmd.text = std::move(json);
    cmd.payload.assign(cmd.text.begin(), cmd.text.end());
    return cmd;
}

Result validate(const WizConfig& cfg) {
    if (!valid_host(cfg.host)) {
        return make_result(Status::InvalidArgument, "invalid device host");
    }
    return make_result(Status::Ok, "config valid");
}
}  // namespace

Result Wiz::build_discovery(const std::string& broadcast_host) {
    if (!valid_host(broadcast_host)) {
        return make_result(Status::InvalidArgument,
                           "invalid broadcast host");
    }
    return make_ok(udp_json(broadcast_host,
                            "{\"method\":\"getPilot\",\"params\":{}}",
                            "discovery"),
                   "discovery probe built (not sent by this library)");
}

Result Wiz::build_set_colour(const WizConfig& cfg, Rgb colour,
                             int dimming_percent) {
    Result v = validate(cfg);
    if (!v.ok()) return v;
    // Publicly documented dimming range is 10..100 (below 10 is rejected
    // by bulbs); refuse out-of-range instead of silently clamping.
    if (dimming_percent < 10 || dimming_percent > 100) {
        return make_result(Status::InvalidArgument,
                           "dimming percent must be 10..100 for WiZ");
    }
    std::string json = "{\"method\":\"setPilot\",\"params\":{\"state\":true,"
                       "\"dimming\":" +
                       std::to_string(dimming_percent) +
                       ",\"r\":" + std::to_string(colour.r) +
                       ",\"g\":" + std::to_string(colour.g) +
                       ",\"b\":" + std::to_string(colour.b) + "}}";
    return make_ok(udp_json(cfg.host, std::move(json), "set colour"));
}

Result Wiz::build_set_power(const WizConfig& cfg, bool on) {
    Result v = validate(cfg);
    if (!v.ok()) return v;
    return make_ok(udp_json(cfg.host,
                            std::string("{\"method\":\"setPilot\","
                                        "\"params\":{\"state\":") +
                                (on ? "true" : "false") + "}}",
                            "set power"));
}

Result Wiz::send_colour(const WizConfig& cfg, Rgb colour,
                        int dimming_percent, IUdpTransport& transport,
                        RateLimiter& limiter, std::int64_t now_ms) {
    return dispatch_udp(descriptor().gate,
                        build_set_colour(cfg, colour, dimming_percent),
                        transport, limiter, now_ms);
}

}  // namespace nrgb::smart
