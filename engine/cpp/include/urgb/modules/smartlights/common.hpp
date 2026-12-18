// N/RGB smart-lights staging -- original clean-room code.
//
// Scope and honesty rules for everything in this folder:
//  * Only documented / publicly described network interfaces are encoded.
//  * Where no documented local path is established, the module stops at
//    discovery description + capability data + a promotion gate, and every
//    control attempt is refused with a reason. No guessed packets, ever.
//  * Nothing here talks to a real device by itself: callers inject a
//    transport. Tests inject mocks. A transport "ok" is reported as exactly
//    that -- handed to the transport -- never as proof the device obeyed.
//  * Pairing / tokens are only ever used when the user supplied them after
//    performing the vendor's physical pairing step themselves.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace nrgb::smart {

// ---------------------------------------------------------------- colour ---
struct Rgb {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
};

struct Hsv {
    double h_deg = 0.0;  // 0..360
    double s = 0.0;      // 0..1
    double v = 0.0;      // 0..1
};

struct Xy {
    double x = 0.0;  // CIE 1931 chromaticity, 0..1
    double y = 0.0;
};

Hsv rgb_to_hsv(Rgb c);
// sRGB (D65) -> CIE 1931 xy. Black has no chromaticity; returns the D65
// white point so callers can still pair it with brightness 0 / power off.
Xy rgb_to_xy(Rgb c);

// --------------------------------------------------------------- results ---
enum class Status {
    Ok,               // request built / handed to transport successfully
    Gated,            // promotion gate: no documented path, refused by design
    Refused,          // safety refusal (no pairing, no user consent, ...)
    InvalidArgument,  // caller supplied something out of range / malformed
    RateLimited,      // too soon after the previous command
    TransportError,   // transport reported failure (never hidden)
    Unsupported,
};

struct Command {
    std::string destination;  // human-readable, secrets redacted
    std::string method;       // e.g. "PUT", "UDP", "TCP"
    std::vector<std::uint8_t> payload;              // binary transports
    std::string text;                               // text transports / JSON
    std::map<std::string, std::string> headers;     // HTTP only
    std::string url;                                // HTTP only (may hold a
                                                    // token: never log it)
    std::string host;                               // UDP/TCP only
    std::uint16_t port = 0;                         // UDP/TCP only
};

struct Result {
    Status status = Status::Unsupported;
    std::string message;
    Command command;  // valid when status == Ok for build_* calls

    bool ok() const { return status == Status::Ok; }
};

Result make_result(Status s, std::string message);
Result make_ok(Command cmd, std::string message = "request built");

// ------------------------------------------------------- capability data ---
enum class TransportKind { Udp, Tcp, Http, Https, UsbHid, None };

struct Capabilities {
    bool discovery = false;
    bool on_off = false;
    bool colour = false;
    bool brightness = false;
    bool colour_temperature = false;
    bool effects = false;
};

enum class Promotion {
    // No documented local control path established. Control is refused.
    GatedNoDocumentedPath,
    // Documented/public protocol encoded, but never run against real
    // hardware by us. A control attempt may be made by the user; success
    // on a physical device is NOT claimed.
    DocumentedUntestedOnHardware,
    // Only after a recorded physical-device test. Nothing here has this.
    HardwareVerified,
};

struct Gate {
    Promotion promotion = Promotion::GatedNoDocumentedPath;
    bool hardware_verified = false;
    std::string reason;

    bool control_attempt_allowed() const {
        return promotion != Promotion::GatedNoDocumentedPath;
    }
};

struct Descriptor {
    std::string brand;
    std::string scope;       // which product family this covers
    std::string discovery;   // how a device is found (documented method)
    std::string pairing;     // what the user must do / supply, if anything
    TransportKind transport = TransportKind::None;
    std::uint16_t port = 0;
    Capabilities capabilities;
    Gate gate;
};

// ------------------------------------------------------------- transport ---
// Injected by the caller. The library itself opens no sockets, so tests
// (and any dry-run) cannot touch a real network or device.
struct TransportResult {
    bool ok = false;
    std::string error;            // set when ok == false
    int http_status = 0;          // HTTP only, 0 = not applicable
    std::string response_text;
};

struct IUdpTransport {
    virtual ~IUdpTransport() = default;
    virtual TransportResult send_udp(const std::string& host,
                                     std::uint16_t port,
                                     const std::vector<std::uint8_t>& payload) = 0;
};

struct ITcpTransport {
    virtual ~ITcpTransport() = default;
    virtual TransportResult send_tcp(const std::string& host,
                                     std::uint16_t port,
                                     const std::string& text) = 0;
};

struct IHttpTransport {
    virtual ~IHttpTransport() = default;
    // Implementations doing HTTPS to a Hue bridge must validate the
    // bridge's certificate against the bridge identity (the bridge uses a
    // self-signed cert); silently accepting any certificate is not allowed.
    virtual TransportResult request(
        const std::string& method, const std::string& url,
        const std::map<std::string, std::string>& headers,
        const std::string& body) = 0;
};

// ------------------------------------------------------------ rate limit ---
// Minimum-interval limiter with an injected clock so behaviour is testable
// and deterministic. Smart-light bridges throttle aggressively; flooding
// them is both rude and a common cause of silent drops.
class RateLimiter {
  public:
    explicit RateLimiter(std::int64_t min_interval_ms)
        : min_interval_ms_(min_interval_ms) {}

    // Returns true (and records the send) if a command may go out at
    // now_ms, false if it must wait. A refused attempt does not move the
    // window, so retrying later still works.
    bool try_acquire(std::int64_t now_ms) {
        if (last_ms_ >= 0 && now_ms - last_ms_ < min_interval_ms_) {
            return false;
        }
        last_ms_ = now_ms;
        return true;
    }

    std::int64_t min_interval_ms() const { return min_interval_ms_; }

  private:
    std::int64_t min_interval_ms_;
    std::int64_t last_ms_ = -1;
};

// -------------------------------------------------------------- helpers ----
// Hosts / ids / tokens that end up inside URLs or JSON must not be able to
// break out of their field. Anything outside a conservative charset is
// rejected rather than escaped-and-hoped.
bool valid_host(const std::string& s);   // letters, digits, '.', '-', ':'
bool valid_token(const std::string& s);  // letters, digits, '-', '_'
std::string json_escape(const std::string& s);
std::string format_double(double v);  // compact, locale-independent

// Shared send path: gate check -> build result check -> rate limit ->
// transport -> honest reporting of whatever the transport said.
Result dispatch_udp(const Gate& gate, Result built, IUdpTransport& transport,
                    RateLimiter& limiter, std::int64_t now_ms);
Result dispatch_tcp(const Gate& gate, Result built, ITcpTransport& transport,
                    RateLimiter& limiter, std::int64_t now_ms);
Result dispatch_http(const Gate& gate, Result built, IHttpTransport& transport,
                     RateLimiter& limiter, std::int64_t now_ms);

}  // namespace nrgb::smart
