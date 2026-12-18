#include "urgb/modules/smartlights/common.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace nrgb::smart {

Hsv rgb_to_hsv(Rgb c) {
    const double r = c.r / 255.0, g = c.g / 255.0, b = c.b / 255.0;
    const double mx = std::max({r, g, b});
    const double mn = std::min({r, g, b});
    const double d = mx - mn;
    Hsv out;
    out.v = mx;
    out.s = (mx == 0.0) ? 0.0 : d / mx;
    if (d == 0.0) {
        out.h_deg = 0.0;
    } else if (mx == r) {
        out.h_deg = 60.0 * std::fmod((g - b) / d, 6.0);
    } else if (mx == g) {
        out.h_deg = 60.0 * ((b - r) / d + 2.0);
    } else {
        out.h_deg = 60.0 * ((r - g) / d + 4.0);
    }
    if (out.h_deg < 0.0) out.h_deg += 360.0;
    return out;
}

Xy rgb_to_xy(Rgb c) {
    auto linearise = [](std::uint8_t v) {
        const double s = v / 255.0;
        return (s <= 0.04045) ? s / 12.92
                              : std::pow((s + 0.055) / 1.055, 2.4);
    };
    const double r = linearise(c.r);
    const double g = linearise(c.g);
    const double b = linearise(c.b);
    // sRGB D65 -> CIE XYZ (standard published matrix).
    const double x = r * 0.4124 + g * 0.3576 + b * 0.1805;
    const double y = r * 0.2126 + g * 0.7152 + b * 0.0722;
    const double z = r * 0.0193 + g * 0.1192 + b * 0.9505;
    const double sum = x + y + z;
    if (sum == 0.0) return Xy{0.3127, 0.3290};  // D65 white point
    return Xy{x / sum, y / sum};
}

Result make_result(Status s, std::string message) {
    Result r;
    r.status = s;
    r.message = std::move(message);
    return r;
}

Result make_ok(Command cmd, std::string message) {
    Result r;
    r.status = Status::Ok;
    r.message = std::move(message);
    r.command = std::move(cmd);
    return r;
}

bool valid_host(const std::string& s) {
    if (s.empty() || s.size() > 253) return false;
    for (char ch : s) {
        const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                        (ch >= '0' && ch <= '9') || ch == '.' || ch == '-' ||
                        ch == ':';
        if (!ok) return false;
    }
    return true;
}

bool valid_token(const std::string& s) {
    if (s.empty() || s.size() > 256) return false;
    for (char ch : s) {
        const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                        (ch >= '0' && ch <= '9') || ch == '-' || ch == '_';
        if (!ok) return false;
    }
    return true;
}

std::string json_escape(const std::string& s) {
    std::string out;
    for (char ch : s) {
        switch (ch) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (static_cast<unsigned char>(ch) < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", ch);
                    out += buf;
                } else {
                    out += ch;
                }
        }
    }
    return out;
}

std::string format_double(double v) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.4f", v);
    std::string s = buf;
    if (s.find('.') != std::string::npos) {
        while (!s.empty() && s.back() == '0') s.pop_back();
        if (!s.empty() && s.back() == '.') s.pop_back();
    }
    return s.empty() ? "0" : s;
}

namespace {

Result pre_dispatch(const Gate& gate, const Result& built, RateLimiter& limiter,
                    std::int64_t now_ms) {
    if (!gate.control_attempt_allowed()) {
        return make_result(Status::Gated, "promotion gate: " + gate.reason);
    }
    if (!built.ok()) return built;  // refusal / invalid input, unchanged
    if (!limiter.try_acquire(now_ms)) {
        return make_result(Status::RateLimited,
                           "rate limit: wait at least " +
                               std::to_string(limiter.min_interval_ms()) +
                               " ms between commands to this device");
    }
    return make_result(Status::Ok, "cleared to send");
}

Result finish(const TransportResult& tr, const std::string& what) {
    if (!tr.ok) {
        return make_result(Status::TransportError,
                           what + " failed in transport: " +
                               (tr.error.empty() ? "unknown error" : tr.error));
    }
    if (tr.http_status >= 400) {
        return make_result(Status::TransportError,
                           what + " rejected by device, HTTP " +
                               std::to_string(tr.http_status) +
                               (tr.response_text.empty()
                                    ? ""
                                    : ": " + tr.response_text));
    }
    // Honest wording: the transport accepted it. For UDP there is no
    // device acknowledgement in these protocols, so we do not claim one.
    return make_result(Status::Ok, what + " handed to transport successfully"
                                          " (device acknowledgement not verified)");
}

}  // namespace

Result dispatch_udp(const Gate& gate, Result built, IUdpTransport& transport,
                    RateLimiter& limiter, std::int64_t now_ms) {
    Result pre = pre_dispatch(gate, built, limiter, now_ms);
    if (!pre.ok()) return pre;
    TransportResult tr = transport.send_udp(built.command.host,
                                            built.command.port,
                                            built.command.payload);
    Result out = finish(tr, "UDP command to " + built.command.destination);
    out.command = built.command;
    return out;
}

Result dispatch_tcp(const Gate& gate, Result built, ITcpTransport& transport,
                    RateLimiter& limiter, std::int64_t now_ms) {
    Result pre = pre_dispatch(gate, built, limiter, now_ms);
    if (!pre.ok()) return pre;
    TransportResult tr = transport.send_tcp(built.command.host,
                                            built.command.port,
                                            built.command.text);
    Result out = finish(tr, "TCP command to " + built.command.destination);
    out.command = built.command;
    return out;
}

Result dispatch_http(const Gate& gate, Result built, IHttpTransport& transport,
                     RateLimiter& limiter, std::int64_t now_ms) {
    Result pre = pre_dispatch(gate, built, limiter, now_ms);
    if (!pre.ok()) return pre;
    TransportResult tr = transport.request(built.command.method,
                                           built.command.url,
                                           built.command.headers,
                                           built.command.text);
    Result out = finish(tr, "HTTP " + built.command.method + " to " +
                                built.command.destination);
    out.command = built.command;
    return out;
}

}  // namespace nrgb::smart
