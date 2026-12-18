#include "urgb/modules/smartlights/modules.hpp"

namespace nrgb::smart {

// Kasa is deliberately gate-only. The local protocol in wide circulation
// is reverse-engineered and undocumented by TP-Link; encoding it would
// break the clean-room rule for this staging area. What we can honestly
// ship today is the descriptor below plus refusals that explain why.
Descriptor Kasa::descriptor() {
    Descriptor d;
    d.brand = "TP-Link Kasa";
    d.scope = "Kasa bulbs/plugs (local control)";
    d.discovery = "no documented local discovery/control path established; "
                  "none is attempted by this module";
    d.pairing = "n/a until a documented path exists (e.g. Matter models "
                "via a future Matter module, or an official TP-Link API)";
    d.transport = TransportKind::None;
    d.port = 0;
    // Capabilities describe what THIS module can do: nothing yet. Listing
    // the hardware's theoretical abilities here would be a false claim.
    d.capabilities = Capabilities{};
    d.gate = Gate{Promotion::GatedNoDocumentedPath, false,
                  "no documented local API established; the known local "
                  "protocol is undocumented/reverse-engineered and is not "
                  "implemented under clean-room rules"};
    return d;
}

namespace {
Result gated() {
    return make_result(Status::Gated,
                       "Kasa control refused: " + Kasa::descriptor().gate.reason);
}
}  // namespace

Result Kasa::build_set_colour(const KasaConfig& /*cfg*/, Rgb /*colour*/) {
    return gated();
}

Result Kasa::build_set_power(const KasaConfig& /*cfg*/, bool /*on*/) {
    return gated();
}

Result Kasa::send_colour(const KasaConfig& cfg, Rgb colour,
                         IUdpTransport& transport, RateLimiter& limiter,
                         std::int64_t now_ms) {
    // Goes through the same dispatch path as every other module, which
    // checks the gate first -- the transport is never touched.
    return dispatch_udp(descriptor().gate, build_set_colour(cfg, colour),
                        transport, limiter, now_ms);
}

}  // namespace nrgb::smart
