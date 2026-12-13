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
// Firmware placeholder strings carry no vendor evidence.
bool isPlaceholder(const std::string& upperTrimmed) {
    return upperTrimmed.empty() || upperTrimmed == "TO BE FILLED BY O.E.M." ||
           upperTrimmed == "DEFAULT STRING" || upperTrimmed == "UNKNOWN" ||
           upperTrimmed == "NOT APPLICABLE" || upperTrimmed == "NONE" ||
           upperTrimmed == "N/A" || upperTrimmed == "SYSTEM PRODUCT NAME";
}

const char* ramStatusWord(RamStatus s) {
    switch (s) {
        case RamStatus::Compatible: return "compatible";
        case RamStatus::Verified: return "compatible";  // none exist yet
        case RamStatus::DetectedOnly: return "detected-only";
        case RamStatus::Unsupported: return "unsupported";
    }
    return "unsupported";
}

}  // namespace

std::string classifyMotherboardVendor(const std::string& manufacturer,
                                      const std::string& model) {
    const std::string maker = upperOf(trim(manufacturer));
    const std::string board = upperOf(trim(model));
    const bool makerKnown = !isPlaceholder(maker);
    const bool boardKnown = !isPlaceholder(board);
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
        {"ASUS", "partially-supported",
         "Only the verified ASUS AURA LED controller (USB HID "
         "0B05:19AF) is supported, and only partially: effects stay "
         "unverified until each one is visually confirmed on real "
         "hardware. Other ASUS controllers receive no command."},
        {"MSI", "detected-only",
         "MSI boards can be identified from firmware strings, but "
         "no verified control path exists yet, so no command is "
         "sent."},
        {"Gigabyte", "detected-only",
         "Gigabyte boards can be identified from firmware strings, "
         "but no verified control path exists yet, so no command "
         "is sent."},
        {"ASRock", "detected-only",
         "ASRock boards can be identified from firmware strings, "
         "but no verified control path exists yet, so no command "
         "is sent."},
        {"Colorful", "unknown",
         "No verified identification or control path for Colorful "
         "boards yet; nothing is sent."},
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
            // official SDK path needs iCUE, the physical test is
            // still pending and no command is sent.
            row.note =
                "Compatible only through the official iCUE SDK: "
                "iCUE must be installed, running and owning the "
                "modules. The SDK is not bundled, the physical test "
                "is still pending, and N/RGB sends no RAM command "
                "today.";
        }
        rows.push_back(std::move(row));
    }
    return rows;
}

const char* rgb12vStatusText() { return "detected-only"; }

std::vector<std::string> controllableChannelsFor(bool probeOk,
                                                 bool safeMode,
                                                 bool halted,
                                                 int mainboardLeds,
                                                 int argbChannels) {
    std::vector<std::string> channels;
    if (!probeOk || safeMode || halted) return channels;
    if (mainboardLeds > 0) channels.push_back("onboard");
    for (int i = 1; i <= argbChannels; ++i)
        channels.push_back("argb" + std::to_string(i));
    return channels;
}

const char* backendProtocolVersion() { return "1.0"; }

std::vector<std::string> backendOperations() {
    return {"ping",           "detect",       "getCapabilities",
            "getDevices",     "getEffects",   "apply",
            "restore",        "custom-apply", "getStatus",
            "getConflicts",   "releaseOwnership",
            "profile-save",   "profile-list", "profile-load",
            "profile-apply",  "profile-delete"};
}

bool isBackendOperation(const std::string& name) {
    const auto ops = backendOperations();
    return std::find(ops.begin(), ops.end(), name) != ops.end();
}

bool backendOperationWritesLighting(const std::string& name) {
    return name == "apply" || name == "restore" ||
           name == "custom-apply" || name == "profile-apply";
}

}  // namespace urgb
