#include "urgb/universal_engine.hpp"

#include <algorithm>
#include <cctype>

namespace urgb {
namespace {

std::string upperOf(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return (char)std::toupper(c); });
    return s;
}

}  // namespace

const char* toString(CanonicalStatus status) {
    switch (status) {
        case CanonicalStatus::Verified: return "VERIFIED";
        case CanonicalStatus::Compatible: return "COMPATIBLE";
        case CanonicalStatus::DetectedOnly: return "DETECTED ONLY";
        case CanonicalStatus::Unsupported: return "UNSUPPORTED";
        case CanonicalStatus::NotVerified: return "NOT VERIFIED";
    }
    return "NOT VERIFIED";
}

bool canonicalStatusFromString(const std::string& text,
                               CanonicalStatus& out) {
    const std::string t = upperOf(text);
    if (t == "VERIFIED" || t == "FULLY SUPPORTED" ||
        t == "PARTIALLY SUPPORTED" || t == "SUPPORTED")
        out = CanonicalStatus::Verified;
    else if (t == "COMPATIBLE" ||
             t == "COMPATIBLE (IDENTIFICATION ONLY)")
        out = CanonicalStatus::Compatible;
    else if (t == "DETECTED ONLY" || t == "DETECTED-ONLY")
        out = CanonicalStatus::DetectedOnly;
    else if (t == "UNSUPPORTED")
        out = CanonicalStatus::Unsupported;
    else if (t == "NOT VERIFIED" || t == "UNKNOWN" ||
             t == "UNKNOWN HARDWARE" || t == "CONFLICT DETECTED")
        out = CanonicalStatus::NotVerified;
    else
        return false;
    return true;
}

bool isCanonicalStatusLabel(const std::string& text) {
    return text == "VERIFIED" || text == "COMPATIBLE" ||
           text == "DETECTED ONLY" || text == "UNSUPPORTED" ||
           text == "NOT VERIFIED";
}

const std::vector<AdapterDescriptor>& universalAdapters() {
    static const std::vector<AdapterDescriptor> adapters = {
        {"asus-board-lighting", "ASUS", "motherboard onboard lighting", CanonicalStatus::Verified,
         true, true, "USB HID",
         "Only the verified ASUS motherboard lighting controller 0B05:19AF may "
         "receive commands (static/breathing hardware-verified on "
         "the owner's TUF B850M-E WIFI, both ARGB headers; streamed "
         "effects NOT VERIFIED on hardware yet). Other ASUS "
         "controllers and board profiles receive no command until "
         "their exact controller is physically verified."},
        {"msi-board", "MSI", "Motherboard Lighting Service",
         CanonicalStatus::DetectedOnly, true, false,
         "USB HID / SMBus (unverified)",
         "Boards can be identified from firmware strings; no "
         "verified control path exists, so no command is sent."},
        {"gigabyte-board", "Gigabyte", "onboard lighting",
         CanonicalStatus::DetectedOnly, true, false,
         "USB HID / SMBus (unverified)",
         "Boards can be identified from firmware strings; no "
         "verified control path exists, so no command is sent."},
        {"asrock-board", "ASRock", "onboard lighting RGB",
         CanonicalStatus::DetectedOnly, true, false,
         "USB HID / SMBus (unverified)",
         "Boards can be identified from firmware strings; no "
         "verified control path exists, so no command is sent."},
        {"razer-rest", "Razer", "vendor peripheral lighting SDK (Peripheral Lighting Service)",
         CanonicalStatus::Compatible, true, false,
         "Official vendor peripheral lighting SDK REST (localhost:54235)",
         "COMPATIBLE: official vendor peripheral lighting SDK REST driver hai "
         "(keyboard/mouse/headset static/none), lekin Peripheral Lighting Service / "
         "vendor peripheral lighting connect ka chalna lazmi hai aur physical test "
         "baaki hai, is liye controllable abhi false hai."},
        {"corsair-sdk", "Corsair", "vendor peripheral lighting SDK",
         CanonicalStatus::Compatible, true, false,
         "Official vendor peripheral lighting SDK (runtime DLL probe)",
         "COMPATIBLE: official vendor peripheral lighting SDK raasta hai (Vengeance RGB "
         "Pro CMW/CMH RAM samet), lekin vendor peripheral lighting service chal raha ho, SDK "
         "enabled ho, headers/licence bundle verify hon aur "
         "physical test ho tab hi control khulega; abhi apply "
         "saaf refuse hai, controllable false hai."},
        {"hp-omen", "HP", "vendor system lighting utility",
         CanonicalStatus::DetectedOnly, true, false,
         "proprietary (koi public SDK nahi)",
         "DETECTED ONLY: HP OMEN keyboard pehchana ja sakta hai "
         "lekin public SDK nahi hai aur Windows Dynamic Lighting "
         "yahan verify nahi hua, is liye koi command nahi jata."},
        {"colorful-board", "Colorful", "vendor motherboard lighting",
         CanonicalStatus::NotVerified, false, false,
         "unknown",
         "No verified identification or control path yet; nothing "
         "is sent and no control is shown."},
    };
    return adapters;
}

const std::vector<BoardProfile>& boardProfiles() {
    // ASUS PRIME X570 family. Header counts are the manufacturer's
    // published specification (2x motherboard RGB 12V strip headers, 1x
    // Addressable Gen 2 5V header on all four models). That makes
    // the profile COMPATIBLE, not VERIFIED: no physical test has
    // been done on any of these boards, the exact controller
    // VID/PID and onboard zone count are NOT VERIFIED, and no
    // command may be sent from the profile alone.
    const std::string protocol =
        "USB HID preferred if the exact motherboard lighting controller identity "
        "and probe verify; otherwise DETECTED ONLY / SAFE MODE. "
        "No blind SMBus writes.";
    const std::string note =
        "Profile from ASUS published specifications; physical "
        "test NOT VERIFIED, exact controller VID/PID and onboard "
        "zones NOT VERIFIED, control disabled until verified on "
        "the real board.";
    static const std::vector<BoardProfile> profiles = {
        {"asus-prime-x570-p", "ASUS", "PRIME X570-P",
         {"PRIME X570-P"}, "ASUS motherboard lighting controller (expected)",
         1, 2, -1, protocol, CanonicalStatus::Compatible, false,
         false, note},
        {"asus-prime-x570-p-csm", "ASUS", "PRIME X570-P/CSM",
         {"PRIME X570-P/CSM", "PRIME X570-P-CSM"},
         "ASUS motherboard lighting controller (expected)", 1, 2, -1, protocol,
         CanonicalStatus::Compatible, false, false, note},
        {"asus-prime-x570-pro", "ASUS", "PRIME X570-PRO",
         {"PRIME X570-PRO"}, "ASUS motherboard lighting controller (expected)",
         1, 2, -1, protocol, CanonicalStatus::Compatible, false,
         false, note},
        {"asus-prime-x570-pro-csm", "ASUS", "PRIME X570-PRO/CSM",
         {"PRIME X570-PRO/CSM", "PRIME X570-PRO-CSM"},
         "ASUS motherboard lighting controller (expected)", 1, 2, -1, protocol,
         CanonicalStatus::Compatible, false, false, note},
    };
    return profiles;
}

const BoardProfile* findBoardProfile(const std::string& manufacturer,
                                     const std::string& model) {
    const std::string maker = upperOf(manufacturer);
    if (!maker.empty() && maker.find("ASUS") == std::string::npos &&
        maker.find("ASUSTEK") == std::string::npos)
        return nullptr;
    const std::string board = upperOf(model);
    // Longest identification token first, so a /CSM model never
    // collapses into its base model.
    const BoardProfile* best = nullptr;
    size_t bestLength = 0;
    for (const auto& profile : boardProfiles()) {
        for (const auto& token : profile.identification) {
            if (board.find(token) != std::string::npos &&
                token.size() > bestLength) {
                best = &profile;
                bestLength = token.size();
            }
        }
    }
    return best;
}

const char* toString(ProtocolKind kind) {
    switch (kind) {
        case ProtocolKind::UsbHid: return "USB HID";
        case ProtocolKind::Smbus: return "SMBus";
        case ProtocolKind::Sdk: return "SDK";
        case ProtocolKind::DetectionOnly: return "DETECTION ONLY";
    }
    return "DETECTION ONLY";
}

ProtocolSelection selectProtocol(const ProtocolEvidence& evidence) {
    if (evidence.usbHidVerified)
        return {ProtocolKind::UsbHid, true,
                "Exact USB HID controller identity and probe "
                "verified; HID is the preferred protocol."};
    if (evidence.smbusVerified)
        return {ProtocolKind::Smbus, true,
                "Exact SMBus device and address verified; no "
                "blind SMBus write is ever made."};
    if (evidence.sdkLicensed)
        return {ProtocolKind::Sdk, true,
                "Official SDK fallback with licence read and "
                "redistribution verified."};
    return {ProtocolKind::DetectionOnly, false,
            evidence.knownIdentity
                ? "Hardware is identified but no protocol is "
                  "verified: DETECTED ONLY, no command."
                : "Unknown hardware: NOT VERIFIED, READ-ONLY / "
                  "SAFE MODE, no command."};
}

SafetyDecision safetyDecision(const SafetyInput& input) {
    SafetyDecision decision;
    decision.terminateVendorApp = false;
    decision.simultaneousWritesPrevented = true;
    if (input.conflictDetected) {
        decision.reason =
            "Vendor-app conflict detected: READ-ONLY / SAFE MODE. "
            "The vendor app is never terminated by N/RGB.";
        return decision;
    }
    if (input.status != CanonicalStatus::Verified) {
        decision.reason =
            std::string("Status is ") + toString(input.status) +
            ", not VERIFIED: READ-ONLY / SAFE MODE, no command.";
        return decision;
    }
    if (!input.ownershipKnown) {
        decision.reason =
            "Ownership is unknown: READ-ONLY / SAFE MODE until "
            "ownership is verified.";
        return decision;
    }
    decision.safeMode = false;
    decision.readOnly = false;
    decision.mayCommand = true;
    decision.rollbackAvailable = true;
    decision.reason =
        input.vendorAppRunning
            ? "Verified controller, ownership known; a running "
              "vendor app alone is not a conflict and is never "
              "terminated."
            : "Verified controller with known ownership; rollback "
              "to the previous confirmed lighting is available.";
    return decision;
}

const std::vector<LightingEffectInfo>& lightingEngineEffects() {
    static const std::vector<LightingEffectInfo> effects = {
        {"rainbow", true, false, false, true},
        {"spectrum-cycle", true, false, false, true},
        {"color-cycle", true, false, false, true},
        {"aurora-drift", true, false, false, true},
        {"meteor-rain", true, false, false, true},
        {"ocean-pulse", true, false, false, true},
        {"aurora", true, false, false, true},
        {"plasma", true, false, false, true},
        {"fire", true, false, false, true},
        {"ocean", true, false, false, true},
        {"nebula", true, false, false, true},
        {"comet-tail", true, false, false, true},
        {"ember-glow", true, false, false, true},
        {"crystal-rain", true, false, false, true},
        {"solar-flare", true, false, false, true},
        {"forest-mist", true, false, false, true},
        {"velvet-night", true, false, false, true},
        {"wave", true, false, false, true},
        {"comet", true, true, false, true},
        {"gradient", true, false, true, true},
        {"custom-rainbow", true, false, true, true},
        {"multi-colour", true, false, true, true},
        {"per-led", false, false, true, true},
        {"custom", false, false, true, false},
        {"breathing", true, true, false, false},
        {"static", false, true, false, false},
    };
    return effects;
}

const std::vector<RoadmapPhase>& universalRoadmap() {
    static const std::vector<RoadmapPhase> phases = {
        {"P1", "ASUS verified HID controller (TUF B850M-E WIFI)",
         CanonicalStatus::Verified,
         "Done for static/breathing on both ARGB headers; "
         "streamed effects await the owner Apply test."},
        {"P2", "Streaming lighting engine (Wave/Comet/Gradient/"
               "Color Cycle/per-LED/custom)",
         CanonicalStatus::Compatible,
         "Implemented and software-tested; hardware look NOT "
         "VERIFIED until the owner Apply test."},
        {"P3", "ASUS board profiles (PRIME X570 family first)",
         CanonicalStatus::Compatible,
         "Four PRIME X570 profiles added from published specs; "
         "physical verification pending per board."},
        {"P4", "Automatic protocol engine (HID > verified SMBus > "
               "licensed SDK > detection only)",
         CanonicalStatus::Compatible,
         "Selection logic implemented and tested; only USB HID "
         "is verified today, no blind SMBus writes."},
        {"P5", "Safety manager (conflict/ownership/SAFE MODE/"
               "rollback)",
         CanonicalStatus::Compatible,
         "Implemented; vendor apps are never terminated and "
         "unknown hardware stays read-only."},
        {"P6", "MSI adapter verification",
         CanonicalStatus::DetectedOnly,
         "Detection only; exact-controller physical verification "
         "pending."},
        {"P7", "Gigabyte adapter verification",
         CanonicalStatus::DetectedOnly,
         "Detection only; exact-controller physical verification "
         "pending."},
        {"P8", "ASRock adapter verification",
         CanonicalStatus::DetectedOnly,
         "Detection only; exact-controller physical verification "
         "pending."},
        {"P9", "Colorful adapter identification",
         CanonicalStatus::NotVerified,
         "No verified identification/control path yet."},
        {"P10", "Universal release (all adapters verified or "
                "honestly labelled)",
         CanonicalStatus::NotVerified,
         "Pending P6-P9 physical verification; statuses stay "
         "truthful until then."},
    };
    return phases;
}

}  // namespace urgb
