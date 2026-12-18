#include "urgb/modules/smartlights/modules.hpp"

namespace nrgb::smart {

Descriptor Govee::descriptor() {
    Descriptor d;
    d.brand = "Govee";
    d.scope = "Govee lights with the documented LAN API";
    d.discovery = "documented LAN scan: UDP JSON to 239.255.255.250:4001, "
                  "devices answer on UDP 4002";
    d.pairing = "no token for LAN; the user must enable LAN control in the "
                "Govee app and confirm that here";
    d.transport = TransportKind::Udp;
    d.port = 4003;
    d.capabilities = Capabilities{true, true, true, true, true, false};
    d.gate = Gate{Promotion::DocumentedUntestedOnHardware, false,
                  "documented LAN API encoded; not yet run against a "
                  "physical Govee device (model support varies -- the scan "
                  "response decides, not us)"};
    return d;
}

namespace {
Command udp_json(const std::string& host, std::uint16_t port,
                 std::string json, const std::string& what) {
    Command cmd;
    cmd.method = "UDP";
    cmd.host = host;
    cmd.port = port;
    cmd.destination = "Govee " + host + ":" + std::to_string(port) + " (" +
                      what + ")";
    cmd.text = std::move(json);
    cmd.payload.assign(cmd.text.begin(), cmd.text.end());
    return cmd;
}

Result validate(const GoveeConfig& cfg) {
    if (!valid_host(cfg.host)) {
        return make_result(Status::InvalidArgument, "invalid device host");
    }
    if (!cfg.lan_api_enabled_by_user) {
        return make_result(Status::Refused,
                           "LAN API not confirmed: the user must enable LAN "
                           "control in the Govee app first");
    }
    return make_result(Status::Ok, "config valid");
}
}  // namespace

Result Govee::build_discovery() {
    return make_ok(udp_json("239.255.255.250", 4001,
                            "{\"msg\":{\"cmd\":\"scan\",\"data\":"
                            "{\"account_topic\":\"reserve\"}}}",
                            "discovery scan"),
                   "discovery scan built (not sent by this library)");
}

Result Govee::build_set_colour(const GoveeConfig& cfg, Rgb colour) {
    Result v = validate(cfg);
    if (!v.ok()) return v;
    // Documented colorwc command; colorTemInKelvin 0 = colour mode.
    std::string json = "{\"msg\":{\"cmd\":\"colorwc\",\"data\":{\"color\":{"
                       "\"r\":" +
                       std::to_string(colour.r) +
                       ",\"g\":" + std::to_string(colour.g) +
                       ",\"b\":" + std::to_string(colour.b) +
                       "},\"colorTemInKelvin\":0}}}";
    return make_ok(udp_json(cfg.host, 4003, std::move(json), "set colour"));
}

Result Govee::build_set_brightness(const GoveeConfig& cfg, int percent) {
    Result v = validate(cfg);
    if (!v.ok()) return v;
    if (percent < 1 || percent > 100) {
        return make_result(Status::InvalidArgument,
                           "brightness percent must be 1..100");
    }
    return make_ok(udp_json(cfg.host, 4003,
                            "{\"msg\":{\"cmd\":\"brightness\",\"data\":{"
                            "\"value\":" +
                                std::to_string(percent) + "}}}",
                            "set brightness"));
}

Result Govee::build_set_power(const GoveeConfig& cfg, bool on) {
    Result v = validate(cfg);
    if (!v.ok()) return v;
    return make_ok(udp_json(cfg.host, 4003,
                            std::string("{\"msg\":{\"cmd\":\"turn\","
                                        "\"data\":{\"value\":") +
                                (on ? "1" : "0") + "}}}",
                            "set power"));
}

Result Govee::send_colour(const GoveeConfig& cfg, Rgb colour,
                          IUdpTransport& transport, RateLimiter& limiter,
                          std::int64_t now_ms) {
    return dispatch_udp(descriptor().gate, build_set_colour(cfg, colour),
                        transport, limiter, now_ms);
}

}  // namespace nrgb::smart
