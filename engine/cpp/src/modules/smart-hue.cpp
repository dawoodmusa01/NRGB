#include "urgb/modules/smartlights/modules.hpp"

namespace nrgb::smart {

Descriptor Hue::descriptor() {
    Descriptor d;
    d.brand = "Philips Hue";
    d.scope = "Hue Bridge (CLIP API v2 light resources)";
    d.discovery = "mDNS _hue._tcp on the LAN, or the documented "
                  "discovery.meethue.com endpoint; user confirms the bridge";
    d.pairing = "user presses the bridge link button, POST /api returns an "
                "application key which the user supplies to us";
    d.transport = TransportKind::Https;
    d.port = 443;
    d.capabilities = Capabilities{true, true, true, true, true, false};
    d.gate = Gate{Promotion::DocumentedUntestedOnHardware, false,
                  "documented local CLIP API encoded; not yet run against a "
                  "physical bridge, so no support claim until that test"};
    return d;
}

Result Hue::build_pairing_request(const std::string& bridge_host,
                                  const std::string& app_name,
                                  bool user_pressed_link_button) {
    if (!valid_host(bridge_host)) {
        return make_result(Status::InvalidArgument, "invalid bridge host");
    }
    if (!user_pressed_link_button) {
        return make_result(Status::Refused,
                           "pairing refused: the user must press the bridge "
                           "link button themselves and confirm it first");
    }
    if (app_name.empty() || app_name.size() > 40) {
        return make_result(Status::InvalidArgument,
                           "app name must be 1..40 characters");
    }
    Command cmd;
    cmd.method = "POST";
    cmd.url = "https://" + bridge_host + "/api";
    cmd.destination = "Hue bridge " + bridge_host + " (pairing)";
    cmd.text = "{\"devicetype\":\"" + json_escape(app_name) +
               "\",\"generateclientkey\":true}";
    return make_ok(cmd, "pairing request built; bridge returns the "
                        "application key only while the link button "
                        "window is open");
}

namespace {
Result validate(const HueConfig& cfg) {
    if (!valid_host(cfg.bridge_host)) {
        return make_result(Status::InvalidArgument, "invalid bridge host");
    }
    if (cfg.application_key.empty()) {
        return make_result(Status::Refused,
                           "no application key: pairing (link button + "
                           "POST /api) must happen with the user first");
    }
    if (!valid_token(cfg.application_key)) {
        return make_result(Status::InvalidArgument,
                           "application key has unexpected characters");
    }
    if (!valid_token(cfg.light_id)) {
        return make_result(Status::InvalidArgument,
                           "light id missing or malformed (expected the "
                           "CLIP v2 resource UUID)");
    }
    return make_result(Status::Ok, "config valid");
}

Command light_command(const HueConfig& cfg, std::string body) {
    Command cmd;
    cmd.method = "PUT";
    cmd.url = "https://" + cfg.bridge_host + "/clip/v2/resource/light/" +
              cfg.light_id;
    cmd.destination = "Hue bridge " + cfg.bridge_host + " light " +
                      cfg.light_id + " (key redacted)";
    cmd.headers["hue-application-key"] = cfg.application_key;
    cmd.headers["Content-Type"] = "application/json";
    cmd.text = std::move(body);
    return cmd;
}
}  // namespace

Result Hue::build_set_colour(const HueConfig& cfg, Rgb colour,
                             double brightness_percent) {
    Result v = validate(cfg);
    if (!v.ok()) return v;
    if (brightness_percent < 0.0 || brightness_percent > 100.0) {
        return make_result(Status::InvalidArgument,
                           "brightness percent must be 0..100");
    }
    const Xy xy = rgb_to_xy(colour);
    std::string body = "{\"on\":{\"on\":true},\"dimming\":{\"brightness\":" +
                       format_double(brightness_percent) +
                       "},\"color\":{\"xy\":{\"x\":" + format_double(xy.x) +
                       ",\"y\":" + format_double(xy.y) + "}}}";
    return make_ok(light_command(cfg, std::move(body)));
}

Result Hue::build_set_power(const HueConfig& cfg, bool on) {
    Result v = validate(cfg);
    if (!v.ok()) return v;
    return make_ok(light_command(
        cfg, std::string("{\"on\":{\"on\":") + (on ? "true" : "false") + "}}"));
}

Result Hue::send_colour(const HueConfig& cfg, Rgb colour,
                        double brightness_percent, IHttpTransport& transport,
                        RateLimiter& limiter, std::int64_t now_ms) {
    return dispatch_http(descriptor().gate,
                         build_set_colour(cfg, colour, brightness_percent),
                         transport, limiter, now_ms);
}

}  // namespace nrgb::smart
