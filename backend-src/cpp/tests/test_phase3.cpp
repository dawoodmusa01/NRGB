// Phase 3 tests: universal backend registry honesty, SDK licence
// gate, 5V ARGB vs 12V RGB separation, DLL/plugin/update security,
// path traversal, vendor-conflict catalogue coverage and the backend
// status page model. Software behaviour only: no hardware is touched
// and nothing here proves hardware compatibility.
#include "urgb/backend_registry.hpp"
#include "urgb/conflict.hpp"
#include "urgb/lighting_interface.hpp"
#include "urgb/pages.hpp"
#include "urgb/security.hpp"
#include <cstdio>
#include <set>
#include <string>

static int checks = 0;
static int failures = 0;
#define CHECK(cond, name) do { \
    ++checks; \
    if (cond) std::printf("PASS %s\n", name); \
    else { std::printf("FAIL %s\n", name); ++failures; } \
} while (0)

using namespace urgb;

int main() {
    // ---- registry completeness: named brands + database families --
    const auto& reg = backendRegistry();
    CHECK(reg.size() >= 42, "registry covers families + research brands");
    for (const char* brand :
         {"ASUS", "MSI", "Gigabyte", "ASRock", "Colorful", "Biostar",
          "NZXT", "Razer", "Corsair", "Logitech", "SteelSeries"})
        CHECK(!backendsForBrand(brand).empty(),
              (std::string("backend exists for ") + brand).c_str());
    CHECK(findBackend("asus-aura-verified") != nullptr, "verified ASUS backend");
    CHECK(findBackend("colorful-igame") != nullptr, "Colorful backend slot");
    CHECK(findBackend("biostar-rgb") != nullptr, "Biostar backend slot");
    CHECK(findBackend("no-such-backend") == nullptr, "unknown backend is null");
    {
        std::set<std::string> ids;
        bool unique = true;
        for (const auto& b : reg)
            if (!ids.insert(b.backendId).second) unique = false;
        CHECK(unique, "backend ids are unique");
    }

    // ---- label honesty: exactly one partial, zero supported -------
    BackendCounts c = backendCounts();
    CHECK(c.supported == 0, "no backend claims SUPPORTED");
    CHECK(c.partiallySupported == 1, "exactly one PARTIALLY SUPPORTED");
    CHECK(c.mayCommand == 1, "exactly one backend may send commands");
    CHECK(c.hardwareVerified == 0,
          "no backend claims hardware-verified colour control");
    CHECK(c.sdkBundled == 0, "no vendor SDK DLL is bundled");
    CHECK(c.unknown >= 2, "Colorful/Biostar stay UNKNOWN");
    // v1.1.0: compatibility labels are exactly five canonical
    // statuses; legacy enum values map onto them.
    CHECK(std::string(toString(SupportLabel::Supported)) == "VERIFIED",
          "label text VERIFIED");
    CHECK(std::string(toString(SupportLabel::CompatibleIdentificationOnly)) ==
              "COMPATIBLE",
          "label text COMPATIBLE");
    CHECK(supportLabelFor(CompatibilityStatus::UnknownHardware) ==
              SupportLabel::NotVerified,
          "unknown hardware maps to NOT VERIFIED");
    CHECK(supportLabelFor(CompatibilityStatus::DetectedOnly) ==
              SupportLabel::DetectedOnly,
          "detected only never upgrades");

    const BackendDescriptor* asus = findBackend("asus-aura-verified");
    CHECK(asus && asus->maySendHardwareCommand(),
          "verified ASUS backend passes command gate");
    CHECK(asus && !asus->implementation.hardwareVerified,
          "ASUS colour output still hardware-unverified");
    for (const char* id : {"msi-mystic-light", "gigabyte-rgb-fusion",
                           "asrock-polychrome", "nzxt-cam",
                           "colorful-igame", "biostar-rgb",
                           "asus-aura-usb", "ram-smbus-out-of-scope"}) {
        const BackendDescriptor* b = findBackend(id);
        CHECK(b && !b->maySendHardwareCommand(),
              (std::string("no command via ") + id).c_str());
    }
    const BackendDescriptor* colorful = findBackend("colorful-igame");
    CHECK(colorful && colorful->label == SupportLabel::Unknown &&
              colorful->exactIds.empty(),
          "Colorful: UNKNOWN, no exact ID claimed");
    const BackendDescriptor* biostar = findBackend("biostar-rgb");
    CHECK(biostar && biostar->label == SupportLabel::Unknown &&
              !biostar->implementation.implemented,
          "Biostar: UNKNOWN, not implemented");

    // Identification never grants command permission.
    CHECK(identifyBackend(0x0B05, 0x19AF) == asus,
          "19AF identifies as verified backend");
    const BackendDescriptor* msi = identifyBackend(0x1462, 0x7C37);
    CHECK(msi && msi->backendId == "msi-mystic-light" &&
              !msi->maySendHardwareCommand(),
          "MSI identification does not grant commands");
    CHECK(identifyBackend(0xFFFF, 0xFFFF) == nullptr,
          "unknown VID/PID identifies as nothing");
    CHECK(identifyBackend(0, 0) == nullptr, "zero VID/PID is not identity");

    // authorizeBackendCommand: all gates must pass together.
    {
        DeviceRecord d;
        d.category = "motherboard"; d.vid = 0x0B05; d.pid = 0x19AF;
        d.status = CompatibilityStatus::PartiallySupported;
        std::string err;
        CHECK(authorizeBackendCommand(*asus, d, err),
              "verified pair authorised");
        DeviceRecord sibling = d; sibling.pid = 0x1939;
        CHECK(!authorizeBackendCommand(*asus, sibling, err) &&
                  !err.empty(),
              "sibling ASUS PID refused");
        DeviceRecord detected = d;
        detected.status = CompatibilityStatus::DetectedOnly;
        CHECK(!authorizeBackendCommand(*asus, detected, err),
              "detected-only record refused");
        const BackendDescriptor* msiB = findBackend("msi-mystic-light");
        DeviceRecord msiDev;
        msiDev.category = "motherboard"; msiDev.vid = 0x1462;
        msiDev.pid = 0x7C37;
        msiDev.status = CompatibilityStatus::PartiallySupported;
        CHECK(!authorizeBackendCommand(*msiB, msiDev, err),
              "MSI backend refused even with supported-looking record");
        DeviceRecord ram;
        ram.category = "ram";
        ram.status = CompatibilityStatus::FullySupported;
        CHECK(!authorizeBackendCommand(*asus, ram, err),
              "RAM always refused");
    }

    // ---- SDK licensing gate ----------------------------------------
    for (const auto& b : reg) {
        std::string err;
        CHECK(!sdkMayBeBundled(b.sdk, err) && !b.sdk.bundled,
              (std::string("SDK gate closed: ") + b.backendId).c_str());
    }
    {
        SdkInfo sdk;
        sdk.officialSdkExists = true; sdk.sdkName = "Example SDK";
        std::string err;
        CHECK(!sdkMayBeBundled(sdk, err), "unread licence refuses bundling");
        sdk.licenceRead = true;
        CHECK(!sdkMayBeBundled(sdk, err),
              "read licence without redistribution still refuses");
        sdk.redistributionVerified = true;
        CHECK(sdkMayBeBundled(sdk, err),
              "verified redistribution is the only way through");
    }
    CHECK(asus->sdk.officialSdkExists && !asus->sdk.bundled,
          "ASUS Aura SDK exists but is not bundled");
    const BackendDescriptor* razer = findBackend("razer-chroma");
    CHECK(razer && razer->sdk.officialSdkExists && !razer->sdk.bundled,
          "Razer Chroma SDK exists but is not bundled");

    // ---- 5V ARGB vs 12V RGB separation ------------------------------
    std::string err;
    CHECK(validateHeaderCommand(LightingInterface::Argb5V3Pin,
                                LightingInterface::Argb5V3Pin, err),
          "5V device on 5V header allowed");
    CHECK(validateHeaderCommand(LightingInterface::Rgb12V4Pin,
                                LightingInterface::Rgb12V4Pin, err),
          "12V device on 12V header allowed");
    CHECK(!validateHeaderCommand(LightingInterface::Argb5V3Pin,
                                 LightingInterface::Rgb12V4Pin, err),
          "12V device on 5V header refused");
    CHECK(!validateHeaderCommand(LightingInterface::Rgb12V4Pin,
                                 LightingInterface::Argb5V3Pin, err),
          "5V device on 12V header refused");
    CHECK(!validateHeaderCommand(LightingInterface::Unknown,
                                 LightingInterface::Argb5V3Pin, err),
          "unknown header refused");
    CHECK(!validateHeaderCommand(LightingInterface::Argb5V3Pin,
                                 LightingInterface::Unknown, err),
          "unknown device refused");
    CHECK(Argb5VHeader::kVolts == 5 && Argb5VHeader::kPins == 3 &&
              Argb5VHeader::kAddressable,
          "5V header type facts");
    CHECK(Rgb12VHeader::kVolts == 12 && Rgb12VHeader::kPins == 4 &&
              !Rgb12VHeader::kAddressable,
          "12V header type facts");
    CHECK(std::string(interfaceBadge(LightingInterface::Argb5V3Pin)) ==
              "5V ARGB",
          "badge always shows 5V");
    CHECK(std::string(interfaceBadge(LightingInterface::Rgb12V4Pin)) ==
              "12V RGB",
          "badge always shows 12V");
    CHECK(identifyLightingInterface("5V ARGB header") ==
              LightingInterface::Argb5V3Pin,
          "label identifies 5V ARGB");
    CHECK(identifyLightingInterface("12V RGB header") ==
              LightingInterface::Rgb12V4Pin,
          "label identifies 12V RGB");
    CHECK(identifyLightingInterface("RGB header") ==
              LightingInterface::Unknown,
          "bare RGB label stays unknown");
    CHECK(identifyLightingInterface("5V 12V ARGB RGB") ==
              LightingInterface::Unknown,
          "conflicting label stays unknown");
    // Existing safety validation agrees with the type system.
    CHECK(voltageCompatible(InterfaceVoltage::V5Addressable,
                            InterfaceVoltage::V5Addressable, err),
          "safety layer agrees on 5V");
    CHECK(!voltageCompatible(InterfaceVoltage::V12AnalogRgb,
                             InterfaceVoltage::V5Addressable, err),
          "safety layer refuses mismatch");

    // ---- security: hashes -------------------------------------------
    CHECK(sha256Hex("") ==
              "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
          "SHA-256 empty vector");
    CHECK(sha256Hex("abc") ==
              "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
          "SHA-256 abc vector");
    CHECK(isValidSha256Hex(sha256Hex("x")), "hash hex format valid");
    CHECK(!isValidSha256Hex("xyz"), "short hash invalid");
    CHECK(constantTimeEqual("abcd", "abcd") &&
              !constantTimeEqual("abcd", "abce") &&
              !constantTimeEqual("abc", "abcd"),
          "constant-time equality");

    // ---- security: paths / traversal --------------------------------
    CHECK(isPathWithinDirectory("C:\\Apps\\NRGB\\plugin.dll",
                                "C:\\Apps\\NRGB"),
          "inside install dir");
    CHECK(!isPathWithinDirectory("C:\\Apps\\NRGB\\..\\evil.dll",
                                 "C:\\Apps\\NRGB"),
          "traversal out refused");
    CHECK(isPathWithinDirectory("C:\\Apps\\NRGB\\sub\\..\\plugin.dll",
                                "C:\\Apps\\NRGB"),
          "internal .. that stays inside is normalised");
    CHECK(!isPathWithinDirectory("plugin.dll", "C:\\Apps\\NRGB"),
          "relative path refused");
    CHECK(!isPathWithinDirectory("C:plugin.dll", "C:\\Apps\\NRGB"),
          "drive-relative path refused");
    CHECK(!isPathWithinDirectory("\\\\server\\share\\evil.dll",
                                 "C:\\Apps\\NRGB"),
          "UNC path refused");
    CHECK(!isPathWithinDirectory("C:\\Apps\\NRGB\\plugin.dll:stream",
                                 "C:\\Apps\\NRGB"),
          "alternate data stream refused");
    CHECK(!isPathWithinDirectory("D:\\Apps\\NRGB\\plugin.dll",
                                 "C:\\Apps\\NRGB"),
          "other drive refused");
    CHECK(isSafeFileName("profile.json", err), "safe file name");
    CHECK(!isSafeFileName("../evil.json", err), "traversal name refused");
    CHECK(!isSafeFileName("a/b.json", err), "separator refused");
    CHECK(!isSafeFileName("CON.json", err), "reserved name refused");
    CHECK(!isSafeFileName("file.json ", err), "trailing space refused");
    CHECK(!isSafeFileName("", err), "empty name refused");

    // ---- security: DLL / plugin / update policy ----------------------
    const std::string hash = sha256Hex("library-bytes");
    {
        LibraryLoadRequest r;
        r.path = "comdlg32.dll";  // bare name: sideloading risk
        r.installDir = "C:\\Apps\\NRGB";
        r.systemDir = "C:\\Windows\\System32";
        r.signatureVerified = true;
        CHECK(!evaluateLibraryLoad(r).allowed,
              "bare DLL name refused (sideloading)");
        r.path = "C:\\Users\\x\\Downloads\\evil.dll";
        CHECK(!evaluateLibraryLoad(r).allowed,
              "downloads folder DLL refused");
        r.path = "C:\\Windows\\System32\\comdlg32.dll";
        CHECK(evaluateLibraryLoad(r).allowed,
              "signed System32 DLL allowed");
        r.signatureVerified = false;
        CHECK(!evaluateLibraryLoad(r).allowed,
              "unsigned unpinned DLL refused");
        r.expectedSha256 = hash; r.actualSha256 = hash;
        CHECK(evaluateLibraryLoad(r).allowed,
              "hash-pinned DLL allowed");
        r.actualSha256 = sha256Hex("tampered");
        CHECK(!evaluateLibraryLoad(r).allowed,
              "tampered DLL hash refused");
        r.path = "C:\\Apps\\NRGB\\helper.exe";
        r.actualSha256 = hash;
        CHECK(!evaluateLibraryLoad(r).allowed, "non-DLL refused");
    }
    {
        LibraryLoadRequest r;
        r.path = "C:\\Apps\\NRGB\\plugin.dll";
        r.installDir = "C:\\Apps\\NRGB";
        r.systemDir = "C:\\Windows\\System32";
        r.signatureVerified = true;
        r.expectedSha256 = hash; r.actualSha256 = hash;
        CHECK(evaluatePluginLoad(r).allowed,
              "signed hash-pinned install-dir plugin allowed");
        r.signatureVerified = false;
        CHECK(!evaluatePluginLoad(r).allowed,
              "plugin needs signature AND hash");
        r.signatureVerified = true;
        r.path = "C:\\Windows\\System32\\plugin.dll";
        CHECK(!evaluatePluginLoad(r).allowed,
              "plugin from System32 refused");
    }
    {
        UpdatePackage u;
        u.sourceUrl = "https://example.invalid/NRGB-Setup.exe";
        u.signatureVerified = true;
        u.expectedSha256 = hash; u.actualSha256 = hash;
        u.userInitiated = true;
        CHECK(evaluateUpdatePackage(u).allowed,
              "user-initiated signed hashed HTTPS update allowed");
        u.userInitiated = false;
        CHECK(!evaluateUpdatePackage(u).allowed,
              "silent update refused");
        u.userInitiated = true; u.signatureVerified = false;
        CHECK(!evaluateUpdatePackage(u).allowed,
              "unsigned remote code refused");
        u.signatureVerified = true;
        u.sourceUrl = "http://example.invalid/NRGB-Setup.exe";
        CHECK(!evaluateUpdatePackage(u).allowed, "plain HTTP refused");
        u.sourceUrl = "https://example.invalid/NRGB-Setup.exe";
        u.actualSha256 = sha256Hex("tampered");
        CHECK(!evaluateUpdatePackage(u).allowed,
              "update hash mismatch refused");
    }
    CHECK(validateBoundedText("normal label", 64, err), "bounded text ok");
    CHECK(!validateBoundedText(std::string(65, 'x'), 64, err),
          "overlong text refused");
    CHECK(!validateBoundedText(std::string("bad\0text", 8), 64, err),
          "NUL in text refused");

    // ---- conflict catalogue covers every backend brand --------------
    for (const char* proc : {"MSICenter", "ArmouryCrate", "GCC",
                             "PolychromeRGB", "iGameCenter",
                             "VividLedDj", "NZXT CAM", "iCUE", "lghub",
                             "RazerAppEngine", "SteelSeriesGG",
                             "L-Connect", "TTRGBPlus", "NGENUITY",
                             "GloriousCore", "KeyDominator"}) {
        CHECK(findVendorAppByProcess(proc) != nullptr,
              (std::string("conflict catalogue knows ") + proc).c_str());
    }
    CHECK(isCompanionApp("MSIAfterburner.exe"),
          "Afterburner stays a companion, never a conflict");
    CHECK(!isCompanionApp("MSICenter"), "MSI Center is an RGB app");

    // ---- backend status page model -----------------------------------
    BackendStatusPage page = buildBackendStatusPage();
    CHECK(!page.rows.empty(), "backend page has rows");
    bool ramShown = false, anyCommand = false;
    int commandRows = 0;
    for (const auto& row : page.rows) {
        if (row.category == "ram") ramShown = true;
        if (row.mayCommand) { anyCommand = true; ++commandRows; }
        CHECK(!row.labelText.empty(), "every row has an honest label");
    }
    CHECK(!ramShown, "RAM never appears on the backend page");
    CHECK(anyCommand && commandRows == 1,
          "exactly one command-capable row on the page");
    CHECK(page.voltageLegend.find("5V ARGB") != std::string::npos &&
              page.voltageLegend.find("12V RGB") != std::string::npos,
          "voltage legend separates 5V and 12V");
    CHECK(page.counts.total == c.total, "page counts match registry");

    std::printf("phase3: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
