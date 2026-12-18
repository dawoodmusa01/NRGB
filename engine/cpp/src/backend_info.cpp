#include "urgb/backend_info.hpp"

#include "urgb/ram_backend.hpp"

#include <algorithm>
#include <cctype>

namespace urgb {
namespace {

std::string upperOf(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return (char)std::toupper(c); });
    return s;
}
std::string trim(const std::string& s) {
    const size_t b = s.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return "";
    const size_t e = s.find_last_not_of(" \t\r\n");
    return s.substr(b, e - b + 1);
}
bool contains(const std::string& hay, const char* needle) {
    return hay.find(needle) != std::string::npos;
}
// OEM filler firmware strings carry no vendor evidence.
bool isOemFiller(const std::string& upperTrimmed) {
    return upperTrimmed.empty() || upperTrimmed == "TO BE FILLED BY O.E.M." ||
           upperTrimmed == "DEFAULT STRING" || upperTrimmed == "UNKNOWN" ||
           upperTrimmed == "NOT APPLICABLE" || upperTrimmed == "NONE" ||
           upperTrimmed == "N/A" || upperTrimmed == "SYSTEM PRODUCT NAME";
}

const char* ramStatusWord(RamStatus s) {
    switch (s) {
        case RamStatus::Compatible: return "COMPATIBLE";
        case RamStatus::Verified: return "VERIFIED";
        case RamStatus::DetectedOnly: return "DETECTED ONLY";
        case RamStatus::Unsupported: return "UNSUPPORTED";
    }
    return "UNSUPPORTED";
}

}  // namespace

std::string classifyMotherboardVendor(const std::string& manufacturer,
                                      const std::string& model) {
    const std::string maker = upperOf(trim(manufacturer));
    const std::string board = upperOf(trim(model));
    const bool makerKnown = !isOemFiller(maker);
    const bool boardKnown = !isOemFiller(board);
    if (!makerKnown && !boardKnown) return "Unknown";
    // Manufacturer first (strongest evidence), then explicit brand
    // tokens in the model string. Sub-brand lines (AORUS) count for
    // their vendor; vague model words never do.
    const std::string& primary = makerKnown ? maker : board;
    auto match = [](const std::string& text, std::string& vendor) {
        if (contains(text, "ASUSTEK") || contains(text, "ASUS"))
            vendor = "ASUS";
        else if (contains(text, "MICRO-STAR") || contains(text, "MICRO STAR") ||
                 contains(text, "MSI"))
            vendor = "MSI";
        else if (contains(text, "GIGABYTE") || contains(text, "AORUS"))
            vendor = "Gigabyte";
        else if (contains(text, "ASROCK"))
            vendor = "ASRock";
        else if (contains(text, "COLORFUL"))
            vendor = "Colorful";
        else
            return false;
        return true;
    };
    std::string vendor;
    if (match(primary, vendor)) return vendor;
    if (makerKnown && boardKnown && match(board, vendor)) return vendor;
    return "Other";
}

std::vector<VendorSupportInfo> motherboardVendorSupport() {
    return {
        {"ASUS", "VERIFIED",
         "Only the verified ASUS motherboard LED controller (USB HID "
         "0B05:19AF) is supported, and only partially: static and "
         "breathing are hardware-verified on the owner's TUF "
         "B850M-E WIFI (both ARGB headers); streamed effects are "
         "not hardware-verified yet. Other ASUS controllers "
         "receive no command."},
        {"MSI", "EXPERIMENTAL",
         "N/RGB's own Motherboard Lighting Service driver is implemented for the "
         "catalogue controller identities; it sends only on exact "
         "identity match with the owner present, and stays "
         "EXPERIMENTAL until a physical test on that exact board "
         "passes."},
        {"Gigabyte", "EXPERIMENTAL",
         "N/RGB's own onboard lighting driver is implemented for ITE USB "
         "controllers; SMBus variants stay refused. Exact identity "
         "plus owner-present confirmation required; EXPERIMENTAL "
         "until a physical test on that exact board passes."},
        {"ASRock", "EXPERIMENTAL",
         "N/RGB's own onboard lighting USB driver is implemented; the "
         "SMBus generation stays refused and the save-to-flash "
         "commit is never sent. EXPERIMENTAL until a physical test "
         "on that exact board passes."},
        {"Colorful", "NOT VERIFIED",
         "No established Colorful controller identity or packet "
         "template yet — pending capture on a real board; nothing "
         "is sent."},
    };
}

std::vector<RamBrandSupportInfo> ramBrandSupport() {
    std::vector<RamBrandSupportInfo> rows;
    for (const auto& backend : ramBackends()) {
        RamBrandSupportInfo row;
        row.brand = toString(backend.brand);
        row.family = backend.family;
        row.status = ramStatusWord(backend.status);
        row.note = backend.controlPath;
        if (backend.status == RamStatus::Compatible) {
            // "compatible" must never read as "works today": the
            // official SDK path needs vendor peripheral lighting service, the physical test is
            // still pending and no command is sent.
            row.note =
                "Compatible only through the official vendor peripheral lighting SDK: "
                "vendor peripheral lighting service must be installed, running and owning the "
                "modules. The SDK is not bundled, the physical test "
                "is still pending, and N/RGB sends no RAM command "
                "today.";
        }
        rows.push_back(std::move(row));
    }
    return rows;
}

const char* rgb12vStatusText() { return "DETECTED ONLY"; }

std::vector<std::string> controllableChannelsFor(bool probeOk,
                                                 bool safeMode,
                                                 bool halted,
                                                 int mainboardLeds,
                                                 int argbChannels) {
    std::vector<std::string> channels;
    if (!probeOk || safeMode || halted) return channels;
    // Implausible topology is unknown topology, not a channel
    // list: the config table bounds are 1..4 ARGB headers and
    // 0..16 mainboard LEDs (parseBoardLightingConfigTable enforces them).
    if (argbChannels < 1 || argbChannels > 4 || mainboardLeds < 0 ||
        mainboardLeds > 16)
        return channels;
    if (mainboardLeds > 0) channels.push_back("onboard");
    for (int i = 1; i <= argbChannels; ++i)
        channels.push_back("argb" + std::to_string(i));
    return channels;
}

const char* backendProtocolVersion() { return "1.1"; }

std::vector<std::string> backendOperations() {
    return {"ping",           "detect",       "getCapabilities",
            "getDevices",     "getEffects",   "apply",
            "restore",        "custom-apply", "getStatus",
            "getConflicts",   "releaseOwnership",
            "profile-save",   "profile-list", "profile-load",
            "profile-apply",  "profile-delete", "stream-stop",
            "getDiagnostics", "getResearchCatalog",
            "peripheral-apply", "neuro-sdk",
            "neuro-analyze"};
}

bool isBackendOperation(const std::string& name) {
    const auto ops = backendOperations();
    return std::find(ops.begin(), ops.end(), name) != ops.end();
}

bool backendOperationWritesLighting(const std::string& name) {
    return name == "apply" || name == "restore" ||
           name == "custom-apply" || name == "profile-apply" ||
           name == "peripheral-apply";
}

}  // namespace urgb
