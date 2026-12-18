#include "urgb/modules/smartlights/modules.hpp"

namespace nrgb::smart {

Descriptor Yeelight::descriptor() {
    Descriptor d;
    d.brand = "Yeelight";
    d.scope = "Yeelight Wi-Fi lights with LAN control";
    d.discovery = "documented SSDP-style multicast search to "
                  "239.255.255.250:1982 (wifi_bulb service)";
    d.pairing = "no token; the user must enable LAN Control in the "
                "Yeelight app and confirm that here";
    d.transport = TransportKind::Tcp;
    d.port = 55443;
    d.capabilities = Capabilities{true, true, true, true, true, true};
    d.gate = Gate{Promotion::DocumentedUntestedOnHardware, false,
                  "documented LAN protocol encoded; not yet run against a "
                  "physical Yeelight device"};
    return d;
}

Result Yeelight::build_discovery() {
    Command cmd;
    cmd.method = "UDP";
    cmd.host = "239.255.255.250";
    cmd.port = 1982;
    cmd.destination = "Yeelight discovery multicast 239.255.255.250:1982";
    cmd.text = "M-SEARCH * HTTP/1.1\r\n"
               "HOST: 239.255.255.250:1982\r\n"
               "MAN: \"ssdp:discover\"\r\n"
               "ST: wifi_bulb\r\n";
    cmd.payload.assign(cmd.text.begin(), cmd.text.end());
    return make_ok(cmd, "discovery search built (not sent by this library)");
}

namespace {
Result validate(const YeelightConfig& cfg) {
    if (!valid_host(cfg.host)) {
        return make_result(Status::InvalidArgument, "invalid device host");
    }
    if (!cfg.lan_control_enabled_by_user) {
        return make_result(Status::Refused,
                           "LAN control not confirmed: the user must enable "
                           "LAN Control in the Yeelight app first");
    }
    return make_result(Status::Ok, "config valid");
}

Command rpc_command(const YeelightConfig& cfg, const std::string& method,
                    const std::string& params_json) {
    Command cmd;
    cmd.method = "TCP";
    cmd.host = cfg.host;
    cmd.port = 55443;
    cmd.destination = "Yeelight " + cfg.host + ":55443 (" + method + ")";
    cmd.text = "{\"id\":" + std::to_string(cfg.request_id) +
               ",\"method\":\"" + method + "\",\"params\":" + params_json +
               "}\r\n";
    cmd.payload.assign(cmd.text.begin(), cmd.text.end());
    return cmd;
}
}  // namespace

Result Yeelight::build_set_colour(const YeelightConfig& cfg, Rgb colour,
                                  int brightness_percent,
                                  int transition_ms) {
    Result v = validate(cfg);
    if (!v.ok()) return v;
    if (brightness_percent < 1 || brightness_percent > 100) {
        return make_result(Status::InvalidArgument,
                           "brightness percent must be 1..100");
    }
    if (transition_ms < 30) {
        return make_result(Status::InvalidArgument,
                           "transition must be at least 30 ms (documented "
                           "minimum)");
    }
    // Documented set_rgb takes one integer 0xRRGGBB. Brightness is a
    // separate documented call (set_bright); we do not fake it by scaling
    // the RGB values, which would change the colour. The result message
    // says when that second step is still owed.
    const int rgb_int = (colour.r << 16) | (colour.g << 8) | colour.b;
    Result r = make_ok(rpc_command(cfg, "set_rgb",
                                   "[" + std::to_string(rgb_int) +
                                       ",\"smooth\"," +
                                       std::to_string(transition_ms) + "]"));
    if (brightness_percent != 100) {
        r.message = "set_rgb step built; brightness " +
                    std::to_string(brightness_percent) +
                    "% needs the separate documented set_bright call";
    }
    return r;
}

Result Yeelight::build_set_power(const YeelightConfig& cfg, bool on,
                                 int transition_ms) {
    Result v = validate(cfg);
    if (!v.ok()) return v;
    if (transition_ms < 30) {
        return make_result(Status::InvalidArgument,
                           "transition must be at least 30 ms");
    }
    return make_ok(rpc_command(cfg, "set_power",
                               std::string("[\"") + (on ? "on" : "off") +
                                   "\",\"smooth\"," +
                                   std::to_string(transition_ms) + "]"));
}

Result Yeelight::send_colour(const YeelightConfig& cfg, Rgb colour,
                             int brightness_percent,
                             ITcpTransport& transport, RateLimiter& limiter,
                             std::int64_t now_ms) {
    return dispatch_tcp(descriptor().gate,
                        build_set_colour(cfg, colour, brightness_percent),
                        transport, limiter, now_ms);
}

}  // namespace nrgb::smart
