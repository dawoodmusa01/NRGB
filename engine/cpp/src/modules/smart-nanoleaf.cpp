#include "urgb/modules/smartlights/modules.hpp"

#include <cmath>

namespace nrgb::smart {

Descriptor Nanoleaf::descriptor() {
    Descriptor d;
    d.brand = "Nanoleaf";
    d.scope = "Nanoleaf panels/shapes with the Open API";
    d.discovery = "mDNS _nanoleafapi._tcp on the LAN; user confirms device";
    d.pairing = "user holds the controller power button ~5-7 s, then "
                "POST /api/v1/new returns an auth token the user supplies";
    d.transport = TransportKind::Http;
    d.port = 16021;
    d.capabilities = Capabilities{true, true, true, true, true, true};
    d.gate = Gate{Promotion::DocumentedUntestedOnHardware, false,
                  "documented Open API encoded; not yet run against a "
                  "physical Nanoleaf controller"};
    return d;
}

Result Nanoleaf::build_pairing_request(const std::string& host,
                                       bool user_held_power_button) {
    if (!valid_host(host)) {
        return make_result(Status::InvalidArgument, "invalid device host");
    }
    if (!user_held_power_button) {
        return make_result(Status::Refused,
                           "pairing refused: the user must hold the "
                           "controller power button themselves and confirm");
    }
    Command cmd;
    cmd.method = "POST";
    cmd.url = "http://" + host + ":16021/api/v1/new";
    cmd.destination = "Nanoleaf " + host + ":16021 (pairing)";
    return make_ok(cmd, "pairing request built; device returns the auth "
                        "token only during the pairing window");
}

namespace {
Result validate(const NanoleafConfig& cfg) {
    if (!valid_host(cfg.host)) {
        return make_result(Status::InvalidArgument, "invalid device host");
    }
    if (cfg.auth_token.empty()) {
        return make_result(Status::Refused,
                           "no auth token: pairing (power-button hold + "
                           "POST /api/v1/new) must happen with the user first");
    }
    if (!valid_token(cfg.auth_token)) {
        return make_result(Status::InvalidArgument,
                           "auth token has unexpected characters");
    }
    return make_result(Status::Ok, "config valid");
}

Command state_command(const NanoleafConfig& cfg, std::string body) {
    Command cmd;
    cmd.method = "PUT";
    // The token lives in the URL by vendor design. It is in cmd.url for
    // the transport only; destination (the loggable string) redacts it.
    cmd.url = "http://" + cfg.host + ":16021/api/v1/" + cfg.auth_token +
              "/state";
    cmd.destination = "Nanoleaf " + cfg.host + ":16021 state (token redacted)";
    cmd.headers["Content-Type"] = "application/json";
    cmd.text = std::move(body);
    return cmd;
}
}  // namespace

Result Nanoleaf::build_set_colour(const NanoleafConfig& cfg, Rgb colour,
                                  int brightness_percent) {
    Result v = validate(cfg);
    if (!v.ok()) return v;
    if (brightness_percent < 0 || brightness_percent > 100) {
        return make_result(Status::InvalidArgument,
                           "brightness percent must be 0..100");
    }
    // Documented state fields: hue 0..360, sat 0..100, brightness 0..100.
    const Hsv hsv = rgb_to_hsv(colour);
    const int hue = static_cast<int>(std::lround(hsv.h_deg)) % 360;
    const int sat = static_cast<int>(std::lround(hsv.s * 100.0));
    std::string body =
        "{\"on\":{\"value\":true},\"hue\":{\"value\":" + std::to_string(hue) +
        "},\"sat\":{\"value\":" + std::to_string(sat) +
        "},\"brightness\":{\"value\":" + std::to_string(brightness_percent) +
        "}}";
    return make_ok(state_command(cfg, std::move(body)));
}

Result Nanoleaf::build_set_power(const NanoleafConfig& cfg, bool on) {
    Result v = validate(cfg);
    if (!v.ok()) return v;
    return make_ok(state_command(
        cfg, std::string("{\"on\":{\"value\":") + (on ? "true" : "false") +
                 "}}"));
}

Result Nanoleaf::send_colour(const NanoleafConfig& cfg, Rgb colour,
                             int brightness_percent,
                             IHttpTransport& transport, RateLimiter& limiter,
                             std::int64_t now_ms) {
    return dispatch_http(descriptor().gate,
                         build_set_colour(cfg, colour, brightness_percent),
                         transport, limiter, now_ms);
}

}  // namespace nrgb::smart
