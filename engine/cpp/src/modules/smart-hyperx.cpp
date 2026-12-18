#include "urgb/modules/smartlights/modules.hpp"

namespace nrgb::smart {

// HyperX mic/headset lighting: capture-ready template behind a gate.
// There is no documented public protocol for this category and we hold no
// device capture, so no report/packet layout is guessed here. The module
// exists so the category has a home, honest capability data, and a
// concrete plan for earning promotion out of the gate.
Descriptor HyperXHeadset::descriptor() {
    Descriptor d;
    d.brand = "HyperX";
    d.scope = "HyperX microphone / headset lighting (USB HID category)";
    d.discovery = "USB enumeration only: HyperX devices use Kingston's "
                  "vendor id 0x0951; the exact product id, interfaces and "
                  "report descriptors must come from the real device";
    d.pairing = "n/a (wired USB); physical device + user-run capture "
                "required before any control work";
    d.transport = TransportKind::UsbHid;
    d.port = 0;
    d.capabilities = Capabilities{};  // nothing claimed until captured
    d.gate = Gate{Promotion::GatedNoDocumentedPath, false,
                  "no documented public protocol and no device capture in "
                  "hand; template/gate only, no guessed HID reports"};
    return d;
}

std::vector<std::string> HyperXHeadset::capture_plan() {
    return {
        "1. With the user's own device: record USB VID/PID, interface and "
        "endpoint layout, and the HID report descriptor.",
        "2. Capture the vendor software setting one known colour at a "
        "time (USB capture on the user's PC, user present).",
        "3. Diff captures across colours/zones to derive the report "
        "layout from evidence, not from another project's code.",
        "4. Implement the encoder from that derivation, with the capture "
        "notes kept beside the module.",
        "5. Physical test on the user's device; only then promote the "
        "gate and claim support.",
    };
}

Result HyperXHeadset::build_set_colour(Rgb /*colour*/) {
    return make_result(Status::Gated,
                       "HyperX control refused: " +
                           descriptor().gate.reason);
}

}  // namespace nrgb::smart
