// Per-brand modules. Each one exposes the same shape:
//   descriptor()          -- discovery, pairing, capabilities, gate (data)
//   build_*()             -- pure request construction, no I/O, fully tested
//   send_*()              -- gate + rate limit + injected transport
// A build_* refusal is a first-class result, not an exception.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "urgb/modules/smartlights/common.hpp"

namespace nrgb::smart {

// ------------------------------------------------------------------- Hue ---
// Philips Hue Bridge, documented local CLIP API. Pairing: the user presses
// the bridge link button, then POST /api returns an application key; that
// key is sent as the "hue-application-key" header on CLIP v2 requests.
// Colour is CIE xy + brightness percent, per the documented v2 light
// resource. Discovery is mDNS (_hue._tcp) or the documented cloud
// discovery endpoint; neither is performed by this library itself.
struct HueConfig {
    std::string bridge_host;      // IP or hostname of the bridge (LAN)
    std::string application_key;  // from pairing; user-supplied, secret
    std::string light_id;         // CLIP v2 light resource id (UUID)
};

class Hue {
  public:
    static Descriptor descriptor();
    // Refused unless the user confirms they pressed the link button.
    static Result build_pairing_request(const std::string& bridge_host,
                                        const std::string& app_name,
                                        bool user_pressed_link_button);
    static Result build_set_colour(const HueConfig& cfg, Rgb colour,
                                   double brightness_percent);
    static Result build_set_power(const HueConfig& cfg, bool on);
    static Result send_colour(const HueConfig& cfg, Rgb colour,
                              double brightness_percent,
                              IHttpTransport& transport, RateLimiter& limiter,
                              std::int64_t now_ms);
};

// ------------------------------------------------------------------ LIFX ---
// LIFX documented LAN protocol: UDP 56700, 36-byte header, HSBK colour.
// Message types used: GetService (2, discovery), SetColor (102),
// Light SetPower (117). No pairing/token exists in the LAN protocol; the
// safety boundary is "same LAN, user supplied the device address".
struct LifxConfig {
    std::string host;                          // device IP, or broadcast addr
    std::array<std::uint8_t, 6> mac{};         // target; all-zero = broadcast
    bool broadcast = false;                    // tagged broadcast discovery
    std::uint32_t source_id = 0x4E524742;      // "NRGB", our client id
    std::uint8_t sequence = 0;
};

class Lifx {
  public:
    static Descriptor descriptor();
    static Result build_discovery(const LifxConfig& cfg);
    static Result build_set_colour(const LifxConfig& cfg, Rgb colour,
                                   std::uint16_t kelvin = 3500,
                                   std::uint32_t duration_ms = 0);
    static Result build_set_power(const LifxConfig& cfg, bool on,
                                  std::uint32_t duration_ms = 0);
    static Result send_colour(const LifxConfig& cfg, Rgb colour,
                              IUdpTransport& transport, RateLimiter& limiter,
                              std::int64_t now_ms);
};

// -------------------------------------------------------------- Nanoleaf ---
// Nanoleaf documented Open API: HTTP on port 16021. Pairing: user holds
// the controller power button ~5-7 s, then POST /api/v1/new returns an
// auth token which becomes part of the URL path (vendor design; the token
// must never be logged -- destinations here are redacted).
struct NanoleafConfig {
    std::string host;
    std::string auth_token;  // from pairing; user-supplied, secret
};

class Nanoleaf {
  public:
    static Descriptor descriptor();
    static Result build_pairing_request(const std::string& host,
                                        bool user_held_power_button);
    static Result build_set_colour(const NanoleafConfig& cfg, Rgb colour,
                                   int brightness_percent);
    static Result build_set_power(const NanoleafConfig& cfg, bool on);
    static Result send_colour(const NanoleafConfig& cfg, Rgb colour,
                              int brightness_percent,
                              IHttpTransport& transport, RateLimiter& limiter,
                              std::int64_t now_ms);
};

// -------------------------------------------------------------- Yeelight ---
// Yeelight documented LAN control: the user must enable "LAN Control" in
// the Yeelight app first. Discovery is SSDP-style multicast to
// 239.255.255.250:1982; control is JSON-RPC lines over TCP 55443.
struct YeelightConfig {
    std::string host;
    bool lan_control_enabled_by_user = false;  // explicit user confirmation
    int request_id = 1;
};

class Yeelight {
  public:
    static Descriptor descriptor();
    static Result build_discovery();
    static Result build_set_colour(const YeelightConfig& cfg, Rgb colour,
                                   int brightness_percent,
                                   int transition_ms = 500);
    static Result build_set_power(const YeelightConfig& cfg, bool on,
                                  int transition_ms = 500);
    static Result send_colour(const YeelightConfig& cfg, Rgb colour,
                              int brightness_percent,
                              ITcpTransport& transport, RateLimiter& limiter,
                              std::int64_t now_ms);
};

// ----------------------------------------------------------------- Govee ---
// Govee documented LAN API: the user enables LAN control in the Govee app.
// Discovery scan is UDP to 239.255.255.250:4001, devices answer on 4002,
// control JSON goes to the device on UDP 4003.
struct GoveeConfig {
    std::string host;
    bool lan_api_enabled_by_user = false;  // explicit user confirmation
};

class Govee {
  public:
    static Descriptor descriptor();
    static Result build_discovery();
    static Result build_set_colour(const GoveeConfig& cfg, Rgb colour);
    static Result build_set_brightness(const GoveeConfig& cfg, int percent);
    static Result build_set_power(const GoveeConfig& cfg, bool on);
    static Result send_colour(const GoveeConfig& cfg, Rgb colour,
                              IUdpTransport& transport, RateLimiter& limiter,
                              std::int64_t now_ms);
};

// ------------------------------------------------------------------- WiZ ---
// WiZ bulbs: JSON over UDP 38899 (getPilot / setPilot). This shape is
// described in public community documentation; we have not established an
// official Signify public specification, so the gate records exactly that
// and hardware verification is still required before any support claim.
struct WizConfig {
    std::string host;
};

class Wiz {
  public:
    static Descriptor descriptor();
    static Result build_discovery(const std::string& broadcast_host);
    static Result build_set_colour(const WizConfig& cfg, Rgb colour,
                                   int dimming_percent);
    static Result build_set_power(const WizConfig& cfg, bool on);
    static Result send_colour(const WizConfig& cfg, Rgb colour,
                              int dimming_percent, IUdpTransport& transport,
                              RateLimiter& limiter, std::int64_t now_ms);
};

// ------------------------------------------------------------------ Kasa ---
// TP-Link Kasa: no documented local control API was established. The
// well-known local protocol is reverse-engineered/undocumented, so per the
// clean-room rules it is NOT implemented here. This module is discovery
// description + capability data + gate only; every control attempt is
// refused. (Newer Kasa/Tapo Matter models would belong in a Matter module,
// which is a different, documented path -- not this one.)
struct KasaConfig {
    std::string host;
};

class Kasa {
  public:
    static Descriptor descriptor();
    static Result build_set_colour(const KasaConfig& cfg, Rgb colour);
    static Result build_set_power(const KasaConfig& cfg, bool on);
    static Result send_colour(const KasaConfig& cfg, Rgb colour,
                              IUdpTransport& transport, RateLimiter& limiter,
                              std::int64_t now_ms);
};

// --------------------------------------------------------------- HyperX ----
// HyperX microphone / headset lighting (USB HID category). No documented
// public protocol and no device capture in hand, so this is a
// capture-ready template behind a gate: capability data, an enumeration
// note, and the capture plan. No packet is guessed or encoded.
class HyperXHeadset {
  public:
    static Descriptor descriptor();
    static std::vector<std::string> capture_plan();
    static Result build_set_colour(Rgb colour);
};

}  // namespace nrgb::smart
