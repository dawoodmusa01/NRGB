#pragma once
#include <string>
#include <vector>

namespace urgb {

// ---------------------------------------------------------------------------
// Universal engine contract (v1.1.0).
//
// Detection and controllability are separate facts everywhere in
// N/RGB. A board profile, an adapter descriptor, or a protocol
// preference never grants a hardware command by itself: only a
// VERIFIED exact controller, identified and probed, with ownership
// clear and no conflict, may be commanded. Everything else is
// read-only / SAFE MODE. Vendor apps are never terminated, blind
// SMBus writes do not exist, and simultaneous writes are prevented
// by the backend command queue + driver write mutex.
//
// Compatibility status labels are exactly five, everywhere:
//   VERIFIED / COMPATIBLE / DETECTED ONLY / UNSUPPORTED /
//   NOT VERIFIED
// ---------------------------------------------------------------------------

enum class CanonicalStatus {
    Verified,
    Compatible,
    DetectedOnly,
    Unsupported,
    NotVerified,
};
const char* toString(CanonicalStatus status);
bool canonicalStatusFromString(const std::string& text,
                               CanonicalStatus& out);
bool isCanonicalStatusLabel(const std::string& text);

// One independent vendor adapter. Adapters do not share write paths:
// a future MSI/Gigabyte/ASRock/Colorful implementation must pass
// its own exact-hardware verification before controllable=true.
struct AdapterDescriptor {
    std::string id;            // "asus-board-lighting", "msi-board", ...
    std::string vendor;        // ASUS / MSI / Gigabyte / ASRock / Colorful
    std::string ecosystem;     // motherboard onboard lighting / Motherboard Lighting Service / ...
    CanonicalStatus status = CanonicalStatus::NotVerified;
    bool detection = false;       // can be identified/named
    bool controllable = false;    // verified write path exists today
    std::string protocol;         // preferred protocol family
    std::string note;             // honest one-line truth
};
const std::vector<AdapterDescriptor>& universalAdapters();

// Board profile: identification + expected topology from the
// manufacturer's published specification. A profile is COMPATIBLE
// at best until the exact board/controller is physically tested;
// controllable stays false and physicalTestVerified stays false.
struct BoardProfile {
    std::string id;
    std::string manufacturer;
    std::string model;
    std::vector<std::string> identification;  // SMBIOS model tokens
    std::string controllerType;  // expected controller family
    int argbHeaders = -1;        // 5V addressable, -1 = not verified
    int rgb12vHeaders = -1;      // 12V non-addressable
    int onboardZones = -1;       // -1 = count not verified
    std::string protocol;        // selection rule for this board
    CanonicalStatus status = CanonicalStatus::NotVerified;
    bool controllable = false;
    bool physicalTestVerified = false;
    std::string note;
};
const std::vector<BoardProfile>& boardProfiles();
// Exact model match (CSM variants win over their base model).
// Manufacturer must be ASUS/ASUSTeK or empty; another named brand
// never matches. Returns nullptr when no profile matches.
const BoardProfile* findBoardProfile(const std::string& manufacturer,
                                     const std::string& model);

// Automatic protocol selection. Preference order is fixed:
// verified USB HID, then verified SMBus, then a licensed SDK
// fallback. Anything else is detection only. An unverified SMBus
// address is never written (no blind SMBus writes, ever).
enum class ProtocolKind { UsbHid, Smbus, Sdk, DetectionOnly };
const char* toString(ProtocolKind kind);
struct ProtocolEvidence {
    bool usbHidVerified = false;    // exact controller + probe verified
    bool smbusVerified = false;     // exact device + address verified
    bool sdkLicensed = false;       // licence read + redistribution ok
    bool knownIdentity = false;     // named hardware, nothing more
};
struct ProtocolSelection {
    ProtocolKind kind = ProtocolKind::DetectionOnly;
    bool mayCommand = false;
    std::string reason;
};
ProtocolSelection selectProtocol(const ProtocolEvidence& evidence);

// Safety manager decision for one device. Unknown / compatible /
// detected-only / unsupported / not-verified, any conflict, or
// unknown ownership all mean READ-ONLY / SAFE MODE. The vendor app
// is never terminated; rollback is restore of the previous
// confirmed lighting where that path is verified.
struct SafetyInput {
    CanonicalStatus status = CanonicalStatus::NotVerified;
    bool conflictDetected = false;
    bool ownershipKnown = false;
    bool vendorAppRunning = false;
};
struct SafetyDecision {
    bool safeMode = true;
    bool readOnly = true;
    bool mayCommand = false;
    bool terminateVendorApp = false;      // always false, by design
    bool simultaneousWritesPrevented = true;
    bool rollbackAvailable = false;
    std::string reason;
};
SafetyDecision safetyDecision(const SafetyInput& input);

// Independent lighting-engine catalogue (software renderers streamed
// by the worker; firmware is used only where already verified).
struct LightingEffectInfo {
    std::string name;
    bool animated = false;
    bool usesColour = false;
    bool usesGradient = false;
    bool streamed = false;
};
const std::vector<LightingEffectInfo>& lightingEngineEffects();

// Roadmap P1-P10: ASUS-first, universal-later. Status is one of the
// five canonical labels plus a plain phase state in the note.
struct RoadmapPhase {
    std::string id;     // P1..P10
    std::string title;
    CanonicalStatus status = CanonicalStatus::NotVerified;
    std::string note;   // done / in progress / pending, honestly
};
const std::vector<RoadmapPhase>& universalRoadmap();

}  // namespace urgb
