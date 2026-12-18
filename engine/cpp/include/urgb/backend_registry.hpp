#pragma once
#include "urgb/lighting_interface.hpp"
#include "urgb/peripheral_drivers.hpp"
#include "urgb/types.hpp"
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace urgb {

// Phase 3 — universal modular backend registry.
//
// One descriptor per brand/family backend, built from the existing
// driver-family catalogue plus the motherboard brands that only exist
// in the research catalog (Colorful, Biostar) and the one verified
// controller. The registry is the single place that answers, for any
// backend: what is it, how is hardware identified, what is the
// protocol state, what is the SDK/licence state, and — separately —
// what is implemented, software-tested and hardware-verified.
//
// Honesty rules, enforced in code (not just documentation):
//   * Being in the database/registry is NOT support. The label says
//     exactly what is true and nothing more.
//   * A hardware command may be sent only when the label is SUPPORTED
//     or PARTIALLY SUPPORTED *and* the protocol is verified for that
//     exact controller. Today that is exactly one backend: the ASUS
//     motherboard lighting 0B05:19AF controller (PARTIALLY SUPPORTED, colour output
//     still hardware-UNVERIFIED). Every other backend refuses.
//   * No vendor SDK DLL is bundled. An SDK may only be bundled after
//     its licence has been read and redistribution is verified
//     (sdkMayBeBundled); no backend passes that gate today.
enum class SupportLabel {
    Verified,                       // "VERIFIED"
    Compatible,                     // "COMPATIBLE"
    Supported,                      // legacy, label "VERIFIED"
    PartiallySupported,             // legacy, label "VERIFIED"
    DetectedOnly,                   // "DETECTED ONLY"
    Unsupported,                    // "UNSUPPORTED"
    CompatibleIdentificationOnly,   // legacy, label "COMPATIBLE"
    NotVerified,                    // "NOT VERIFIED"
    Unknown                         // legacy, label "NOT VERIFIED"
};
const char* toString(SupportLabel l);
// Existing device-record status -> Phase 3 label. FULLY SUPPORTED maps
// to SUPPORTED; UNKNOWN HARDWARE maps to UNKNOWN. Identification
// records never map above DETECTED ONLY through this function.
SupportLabel supportLabelFor(CompatibilityStatus s);

enum class ProtocolStatus {
    VerifiedOnHardware,   // probe/protocol proven on the real controller
    ImplementedUnverified,// code exists, never proven on hardware
    IdentificationOnly,   // VID/PID naming only, no protocol
    Undocumented,         // no usable public protocol known
    Unknown
};
const char* toString(ProtocolStatus p);

// Three separate claims, never blurred into one word.
struct ImplementationStatus {
    bool implemented = false;       // a code path exists
    bool softwareTested = false;    // unit/mock/simulation tests pass
    bool hardwareVerified = false;  // proven on real hardware, dated
};

// Official-SDK licensing check. `officialSdkExists` is recorded only
// where an official developer SDK is publicly documented; where that
// was not verified it stays false with the note saying so — absence of
// evidence is recorded as "not verified", never as a claim either way.
struct SdkInfo {
    bool officialSdkExists = false;
    std::string sdkName;                    // "" when none verified
    bool licenceRead = false;               // licence text actually read
    bool redistributionVerified = false;    // licence allows bundling
    bool bundled = false;                   // DLL shipped with N/RGB
    std::string note;
};
// The licence gate: bundling is allowed only when the licence was read
// AND redistribution is verified. Anything else refuses.
bool sdkMayBeBundled(const SdkInfo& sdk, std::string& error);

struct BackendDescriptor {
    std::string backendId;    // "asus-board-lighting-verified", "msi-board"
    std::string brand;        // "ASUS", "MSI", ...
    std::string ecosystem;    // "motherboard onboard lighting", "Motherboard Lighting Service", ...
    std::vector<std::string> categories;  // motherboard, keyboard, ...
    SupportLabel label = SupportLabel::Unknown;
    ProtocolStatus protocol = ProtocolStatus::Unknown;
    ImplementationStatus implementation;
    SdkInfo sdk;
    // Identification: vendor IDs for family recognition and exact
    // VID/PID pairs where publicly documented. Empty exactIds means
    // no exact model is claimed.
    std::vector<uint16_t> vendorIds;
    std::vector<std::pair<uint16_t, uint16_t>> exactIds;
    std::string transport;    // "usb-hid", "smbus (closed)", ...
    // Header interfaces this backend family is associated with.
    // Informational only: a command still needs per-header voltage
    // validation (lighting_interface.hpp) before anything is sent.
    std::vector<LightingInterface> headerInterfaces;
    bool ramOutOfScope = false;  // never shown, never probed, no command
    std::string note;            // honest one-line status for UI/docs

    // The command gate. True only for a verified-protocol SUPPORTED /
    // PARTIALLY SUPPORTED backend. Identification, detection and
    // database presence never make this true.
    bool maySendHardwareCommand() const;
};

// The full registry, built once (static). Order: verified backend
// first, then family backends in catalogue order, then research-only
// motherboard brands.
const std::vector<BackendDescriptor>& backendRegistry();
const BackendDescriptor* findBackend(const std::string& backendId);
// All backends for a brand (case-insensitive), e.g. "asus" -> verified
// motherboard lighting + motherboard lighting family + ROG peripherals.
std::vector<const BackendDescriptor*> backendsForBrand(
    const std::string& brand);
// Exact VID/PID -> the backend that identifies it, or nullptr. This is
// identification only; it never grants command permission by itself.
const BackendDescriptor* identifyBackend(uint16_t vid, uint16_t pid);

struct BackendCounts {
    int total = 0;
    int supported = 0;
    int partiallySupported = 0;
    int detectedOnly = 0;
    int unsupported = 0;
    int compatibleIdentificationOnly = 0;
    int unknown = 0;
    int mayCommand = 0;         // backends passing the command gate
    int sdkBundled = 0;         // must stay 0 until a licence passes
    int hardwareVerified = 0;
};
BackendCounts backendCounts();

// Command authorisation for one backend + device pair. Refuses (with
// a plain reason) unless the backend passes the gate AND the device
// record itself may receive commands AND the exact VID/PID belongs to
// that backend. This is the Phase 3 layer above DriverManager's own
// validation; both must pass before hardware is touched.
bool authorizeBackendCommand(const BackendDescriptor& backend,
                             const DeviceRecord& device,
                             std::string& error);

} // namespace urgb
