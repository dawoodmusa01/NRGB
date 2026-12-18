#include "urgb/backend_registry.hpp"
#include "urgb/device_database.hpp"
#include <algorithm>
#include <cctype>

namespace urgb {
namespace {

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    return s;
}

// Official-SDK check, recorded 2026-12-12. An SDK is marked as
// existing only where an official developer SDK is publicly
// documented (vendor developer pages). For every brand the licence
// redistribution question was NOT verified from licence text, so
// licenceRead/redistributionVerified stay false and nothing is
// bundled. That is the honest result of the check, not an oversight:
// without a verified redistribution right, bundling a vendor DLL
// would be a licence risk, so the gate below refuses it.
SdkInfo sdkForFamily(const std::string& familyId, const std::string& brand) {
    SdkInfo sdk;
    auto known = [&](const char* name, const char* note) {
        sdk.officialSdkExists = true;
        sdk.sdkName = name;
        sdk.note = note;
    };
    if (brand == "ASUS")
        known("ASUS vendor lighting SDK",
              "Official vendor lighting SDK is publicly documented by ASUS; its "
              "licence was not verified for redistribution, so no ASUS "
              "DLL is bundled. N/RGB uses its own clean-room driver.");
    else if (familyId == "msi-board")
        known("Motherboard Lighting Service SDK",
              "An MSI SDK is publicly reported; licence terms were not "
              "verified from official licence text, so no MSI DLL is "
              "bundled.");
    else if (familyId == "gigabyte-board")
        known("Gigabyte onboard lighting SDK",
              "A Gigabyte lighting SDK is publicly reported; licence "
              "terms were not verified, so no Gigabyte DLL is bundled.");
    else if (brand == "Razer")
        known("vendor peripheral lighting SDK",
              "Official vendor peripheral lighting SDK is documented on Razer's developer "
              "portal for lighting-enabled devices; redistribution was "
              "not verified, so no Razer DLL is bundled.");
    else if (brand == "Corsair")
        known("vendor peripheral lighting SDK",
              "An vendor peripheral lighting SDK is publicly documented; redistribution was "
              "not verified, so no Corsair DLL is bundled.");
    else if (brand == "Logitech")
        known("Logitech LED SDK",
              "A Logitech LED illumination SDK is publicly documented; "
              "redistribution was not verified, so no Logitech DLL is "
              "bundled.");
    else if (brand == "SteelSeries")
        known("SteelSeries vendor peripheral SDK SDK",
              "Official vendor peripheral SDK SDK is publicly documented (local "
              "Engine API); N/RGB does not bundle or call it.");
    else if (brand == "Cooler Master")
        known("Cooler Master SDK",
              "A Cooler Master lighting SDK DLL is publicly reported; "
              "licence not verified, nothing bundled.");
    else if (brand == "Alienware")
        known("vendor lighting SDK",
              "A vendor lighting SDK is publicly reported; licence not "
              "verified, nothing bundled.");
    else
        sdk.note =
            "No official developer SDK verified for this brand in the "
            "2026-12-12 check; nothing is bundled and no SDK claim is "
            "made.";
    sdk.licenceRead = false;
    sdk.redistributionVerified = false;
    sdk.bundled = false;
    return sdk;
}

bool isUnsupportedFamily(const std::string& familyId) {
    // Mirrors the identification database: these are UNSUPPORTED, not
    // merely detected (lightbar scope, key displays, toy portal).
    return familyId == "sony-controller" ||
           familyId == "elgato-streamdeck" ||
           familyId == "lego-dimensions";
}

std::vector<BackendDescriptor> buildRegistry() {
    std::vector<BackendDescriptor> out;

    // The one verified controller. PARTIALLY SUPPORTED: probe/firmware
    // /channel discovery verified on real hardware; colour output is
    // implemented and simulation-tested but NOT hardware-verified yet.
    {
        BackendDescriptor b;
        b.backendId = "asus-board-lighting-verified";
        b.brand = "ASUS";
        b.ecosystem = "motherboard onboard lighting";
        b.categories = {"motherboard"};
        b.label = SupportLabel::PartiallySupported;
        b.protocol = ProtocolStatus::VerifiedOnHardware;
        b.implementation = {true, true, false};
        b.sdk = sdkForFamily("asus-board-lighting-verified", "ASUS");
        b.vendorIds = {0x0B05};
        b.exactIds = {{0x0B05, 0x19AF}};
        b.transport = "usb-hid";
        b.headerInterfaces = {LightingInterface::Argb5V3Pin,
                              LightingInterface::Rgb12V4Pin};
        b.note =
            "TUF B850M-E WiFi motherboard lighting controller 0B05:19AF: probe, "
            "firmware and 3 ARGB channels verified; colour output "
            "implemented + simulation-tested, hardware-UNVERIFIED.";
        out.push_back(std::move(b));
    }

    // Every existing driver family becomes a modular backend with an
    // honest label. Skeleton drivers identify only; they never send.
    for (const auto& fam : driverFamilyCatalog()) {
        BackendDescriptor b;
        b.backendId = fam.familyId;
        b.brand = fam.manufacturer;
        b.ecosystem = fam.ecosystem;
        b.categories = fam.categories;
        b.vendorIds = fam.vendorIds;
        b.exactIds = fam.exactIds;
        b.transport = toString(fam.transport);
        b.sdk = sdkForFamily(fam.familyId, fam.manufacturer);
        b.implementation = {true, true, false};  // skeleton + tests
        const bool ram = fam.familyId == "ram-smbus-out-of-scope" ||
                         std::find(fam.categories.begin(),
                                   fam.categories.end(),
                                   "ram") != fam.categories.end();
        if (ram) {
            b.ramOutOfScope = true;
            b.label = SupportLabel::Unsupported;
            b.protocol = ProtocolStatus::IdentificationOnly;
            b.note =
                "RAM is out of scope: identification record only, "
                "never shown, never probed, no SMBus command.";
        } else if (isUnsupportedFamily(fam.familyId)) {
            b.label = SupportLabel::Unsupported;
            b.protocol = ProtocolStatus::IdentificationOnly;
            b.note = fam.researchNote;
        } else if (fam.exactIds.empty()) {
            // Vendor-family recognition only: the maker can be named,
            // no exact model is claimed.
            b.label = SupportLabel::CompatibleIdentificationOnly;
            b.protocol = ProtocolStatus::IdentificationOnly;
            b.note = fam.researchNote;
        } else {
            b.label = SupportLabel::DetectedOnly;
            b.protocol = fam.protocolVerified
                             ? ProtocolStatus::ImplementedUnverified
                             : ProtocolStatus::IdentificationOnly;
            b.note = fam.researchNote;
        }
        // Motherboard families are associated with both header types
        // in the market; per-header voltage must still be proven
        // before any command (validateHeaderCommand).
        if (std::find(fam.categories.begin(), fam.categories.end(),
                      "motherboard") != fam.categories.end())
            b.headerInterfaces = {LightingInterface::Argb5V3Pin,
                                  LightingInterface::Rgb12V4Pin};
        out.push_back(std::move(b));
    }

    // RAM identification family: present so the registry accounts for
    // every database family, permanently out of scope.
    {
        BackendDescriptor b;
        b.backendId = "ram-smbus-out-of-scope";
        b.brand = "RAM (all brands)";
        b.ecosystem = "SMBus (closed)";
        b.categories = {"ram"};
        b.label = SupportLabel::Unsupported;
        b.protocol = ProtocolStatus::IdentificationOnly;
        b.implementation = {false, true, false};
        b.sdk = sdkForFamily(b.backendId, b.brand);
        b.transport = "smbus (closed)";
        b.ramOutOfScope = true;
        b.note =
            "RAM is out of scope: identification records only, never "
            "shown in the UI, never probed, no SMBus command, no "
            "third-party kernel driver, no admin service.";
        out.push_back(std::move(b));
    }

    // Motherboard brands that exist only in the research catalog.
    // They get a backend slot so the architecture is universal, with
    // an UNKNOWN label: no identification record, no protocol, no
    // command. A registry slot is not support.
    struct ResearchBrand { const char* id; const char* brand;
                           const char* ecosystem; const char* note; };
    const ResearchBrand research[] = {
        {"colorful-board", "Colorful", "vendor motherboard lighting / RGB",
         "Research scope only: no verified Colorful motherboard "
         "controller identification or protocol in this project; the "
         "single Colorful database record is a RAM family record and "
         "RAM is out of scope. No command is ever sent."},
        {"biostar-rgb", "Biostar", "motherboard lighting / RGB Sync",
         "Research scope only: no verified Biostar controller "
         "identification or protocol in this project. No command is "
         "ever sent."},
    };
    for (const auto& r : research) {
        BackendDescriptor b;
        b.backendId = r.id;
        b.brand = r.brand;
        b.ecosystem = r.ecosystem;
        b.categories = {"motherboard", "gpu"};
        b.label = SupportLabel::Unknown;
        b.protocol = ProtocolStatus::Unknown;
        b.implementation = {false, false, false};
        b.sdk = sdkForFamily(r.id, r.brand);
        b.transport = "unknown";
        b.headerInterfaces = {LightingInterface::Argb5V3Pin,
                              LightingInterface::Rgb12V4Pin};
        b.note = r.note;
        out.push_back(std::move(b));
    }
    return out;
}

} // namespace

const char* toString(SupportLabel l) {
    // Canonical five labels only, everywhere.
    switch (l) {
        case SupportLabel::Verified:
        case SupportLabel::Supported:
        case SupportLabel::PartiallySupported:
            return "VERIFIED";
        case SupportLabel::Compatible:
        case SupportLabel::CompatibleIdentificationOnly:
            return "COMPATIBLE";
        case SupportLabel::DetectedOnly: return "DETECTED ONLY";
        case SupportLabel::Unsupported: return "UNSUPPORTED";
        case SupportLabel::NotVerified:
        case SupportLabel::Unknown:
            return "NOT VERIFIED";
    }
    return "NOT VERIFIED";
}

SupportLabel supportLabelFor(CompatibilityStatus s) {
    switch (s) {
        case CompatibilityStatus::Verified:
        case CompatibilityStatus::FullySupported:
        case CompatibilityStatus::PartiallySupported:
            return SupportLabel::Verified;
        case CompatibilityStatus::Compatible:
            return SupportLabel::Compatible;
        case CompatibilityStatus::DetectedOnly:
            return SupportLabel::DetectedOnly;
        case CompatibilityStatus::Unsupported:
            return SupportLabel::Unsupported;
        case CompatibilityStatus::NotVerified:
        case CompatibilityStatus::ConflictDetected:
        case CompatibilityStatus::UnknownHardware:
            return SupportLabel::NotVerified;
    }
    return SupportLabel::NotVerified;
}

const char* toString(ProtocolStatus p) {
    switch (p) {
        case ProtocolStatus::VerifiedOnHardware:
            return "verified on hardware (probe)";
        case ProtocolStatus::ImplementedUnverified:
            return "implemented, hardware-unverified";
        case ProtocolStatus::IdentificationOnly:
            return "identification only, no protocol";
        case ProtocolStatus::Undocumented: return "undocumented";
        case ProtocolStatus::Unknown: return "unknown";
    }
    return "unknown";
}

bool sdkMayBeBundled(const SdkInfo& sdk, std::string& error) {
    if (!sdk.officialSdkExists) {
        error = "No official SDK verified; nothing may be bundled.";
        return false;
    }
    if (!sdk.licenceRead) {
        error = "SDK licence has not been read; bundling refused.";
        return false;
    }
    if (!sdk.redistributionVerified) {
        error = "SDK licence redistribution is not verified; "
                "bundling refused.";
        return false;
    }
    error.clear();
    return true;
}

bool BackendDescriptor::maySendHardwareCommand() const {
    return (label == SupportLabel::Verified ||
            label == SupportLabel::Supported ||
            label == SupportLabel::PartiallySupported) &&
           protocol == ProtocolStatus::VerifiedOnHardware &&
           implementation.implemented && !ramOutOfScope;
}

const std::vector<BackendDescriptor>& backendRegistry() {
    static const std::vector<BackendDescriptor> registry = buildRegistry();
    return registry;
}

const BackendDescriptor* findBackend(const std::string& backendId) {
    for (const auto& b : backendRegistry())
        if (b.backendId == backendId) return &b;
    return nullptr;
}

std::vector<const BackendDescriptor*> backendsForBrand(
    const std::string& brand) {
    std::vector<const BackendDescriptor*> out;
    const std::string want = lower(brand);
    for (const auto& b : backendRegistry())
        if (lower(b.brand) == want) out.push_back(&b);
    return out;
}

const BackendDescriptor* identifyBackend(uint16_t vid, uint16_t pid) {
    if (vid == 0 || pid == 0) return nullptr;
    const BackendDescriptor* found = nullptr;
    for (const auto& b : backendRegistry()) {
        for (const auto& id : b.exactIds) {
            if (id.first == vid && id.second == pid) {
                if (found && found != &b) return nullptr;  // ambiguous
                found = &b;
            }
        }
    }
    return found;
}

BackendCounts backendCounts() {
    BackendCounts c;
    for (const auto& b : backendRegistry()) {
        ++c.total;
        switch (b.label) {
            case SupportLabel::Verified:
            case SupportLabel::Supported: ++c.supported; break;
            case SupportLabel::PartiallySupported:
                ++c.partiallySupported; break;
            case SupportLabel::DetectedOnly: ++c.detectedOnly; break;
            case SupportLabel::Unsupported: ++c.unsupported; break;
            case SupportLabel::Compatible:
            case SupportLabel::CompatibleIdentificationOnly:
                ++c.compatibleIdentificationOnly; break;
            case SupportLabel::NotVerified:
            case SupportLabel::Unknown: ++c.unknown; break;
        }
        if (b.maySendHardwareCommand()) ++c.mayCommand;
        if (b.sdk.bundled) ++c.sdkBundled;
        if (b.implementation.hardwareVerified) ++c.hardwareVerified;
    }
    return c;
}

bool authorizeBackendCommand(const BackendDescriptor& backend,
                             const DeviceRecord& device,
                             std::string& error) {
    if (backend.ramOutOfScope || device.category == "ram") {
        error = "Refused: RAM is out of scope; no command is sent.";
        return false;
    }
    if (!backend.maySendHardwareCommand()) {
        error = "Refused: backend '" + backend.backendId + "' is " +
                toString(backend.label) + " (" +
                toString(backend.protocol) +
                "); identification is not support and no command "
                "is sent.";
        return false;
    }
    if (!mayReceiveCommands(device.status)) {
        error = "Refused: device status is " +
                std::string(toString(device.status)) +
                "; no command is sent.";
        return false;
    }
    if (!isVerifiedSupportedController(device.vid, device.pid)) {
        error = "Refused: this exact controller is not a verified "
                "supported controller; no command is sent.";
        return false;
    }
    bool exact = false;
    for (const auto& id : backend.exactIds)
        if (id.first == device.vid && id.second == device.pid)
            exact = true;
    if (!exact) {
        error = "Refused: device does not belong to backend '" +
                backend.backendId + "'; no command is sent.";
        return false;
    }
    error.clear();
    return true;
}

} // namespace urgb
