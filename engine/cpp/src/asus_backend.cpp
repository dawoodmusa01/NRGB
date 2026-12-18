#include "urgb/asus_backend.hpp"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <set>

namespace urgb {
namespace {

// Uppercase alphanumeric tokens: "TUF GAMING B850M-E WIFI" ->
// {TUF, GAMING, B850M, E, WIFI}. Punctuation is a separator, never
// part of a token, so series/chipset matching is whole-token based
// and cannot fire on a substring of an unrelated word.
std::vector<std::string> tokensOf(const std::string& text) {
    std::vector<std::string> out;
    std::string current;
    for (char ch : text) {
        const unsigned char c = static_cast<unsigned char>(ch);
        if (std::isalnum(c)) {
            current += static_cast<char>(std::toupper(c));
        } else if (!current.empty()) {
            out.push_back(current);
            current.clear();
        }
    }
    if (!current.empty()) out.push_back(current);
    return out;
}

bool hasToken(const std::vector<std::string>& tokens, const char* want) {
    return std::find(tokens.begin(), tokens.end(), want) != tokens.end();
}

bool hasPair(const std::vector<std::string>& tokens, const char* first,
             const char* second) {
    for (size_t i = 0; i + 1 < tokens.size(); ++i)
        if (tokens[i] == first && tokens[i + 1] == second) return true;
    return false;
}

AsusSeries seriesFromTokens(const std::vector<std::string>& t) {
    // Most specific first: ROG Strix is not plain ROG, Pro WS is not
    // Prime, and a bare STRIX/WS token still names its series.
    if (hasPair(t, "ROG", "STRIX") || hasToken(t, "STRIX"))
        return AsusSeries::RogStrix;
    if (hasToken(t, "PROART") || hasPair(t, "PRO", "ART"))
        return AsusSeries::ProArt;
    if (hasToken(t, "TUF")) return AsusSeries::TufGaming;
    if (hasPair(t, "PRO", "WS") || hasToken(t, "WS"))
        return AsusSeries::Ws;
    if (hasToken(t, "PRIME")) return AsusSeries::Prime;
    if (hasToken(t, "ROG") || hasPair(t, "REPUBLIC", "OF"))
        return AsusSeries::Rog;
    return AsusSeries::Unknown;
}

struct ChipsetEntry {
    const char* token;
    AsusPlatform platform;
};

// Chipset -> platform table. Platform is claimed only from a token
// in this table; the series name alone never implies Intel or AMD
// (ROG Strix, TUF, Prime and ProArt all exist on both platforms).
const ChipsetEntry kChipsets[] = {
    // AMD (AM4/AM5 + Threadripper workstation)
    {"TRX50", AsusPlatform::Amd}, {"WRX90", AsusPlatform::Amd},
    {"X870E", AsusPlatform::Amd}, {"X870", AsusPlatform::Amd},
    {"B850", AsusPlatform::Amd},  {"B840", AsusPlatform::Amd},
    {"A620", AsusPlatform::Amd},  {"X670E", AsusPlatform::Amd},
    {"X670", AsusPlatform::Amd},  {"B650E", AsusPlatform::Amd},
    {"B650", AsusPlatform::Amd},  {"X570", AsusPlatform::Amd},
    {"B550", AsusPlatform::Amd},  {"A520", AsusPlatform::Amd},
    {"X470", AsusPlatform::Amd},  {"B450", AsusPlatform::Amd},
    {"A320", AsusPlatform::Amd},  {"X399", AsusPlatform::Amd},
    {"B350", AsusPlatform::Amd},
    // Intel (desktop + workstation)
    {"W790", AsusPlatform::Intel}, {"W680", AsusPlatform::Intel},
    {"C621", AsusPlatform::Intel}, {"C422", AsusPlatform::Intel},
    {"X299", AsusPlatform::Intel}, {"Z890", AsusPlatform::Intel},
    {"B860", AsusPlatform::Intel}, {"H810", AsusPlatform::Intel},
    {"Q870", AsusPlatform::Intel}, {"Z790", AsusPlatform::Intel},
    {"B760", AsusPlatform::Intel}, {"H770", AsusPlatform::Intel},
    {"H610", AsusPlatform::Intel}, {"Q670", AsusPlatform::Intel},
    {"Z690", AsusPlatform::Intel}, {"B660", AsusPlatform::Intel},
    {"H670", AsusPlatform::Intel}, {"Z590", AsusPlatform::Intel},
    {"B560", AsusPlatform::Intel}, {"H570", AsusPlatform::Intel},
    {"H510", AsusPlatform::Intel}, {"Z490", AsusPlatform::Intel},
    {"B460", AsusPlatform::Intel}, {"H470", AsusPlatform::Intel},
    {"H410", AsusPlatform::Intel}, {"Z390", AsusPlatform::Intel},
    {"B365", AsusPlatform::Intel}, {"B360", AsusPlatform::Intel},
    {"H370", AsusPlatform::Intel}, {"H310", AsusPlatform::Intel},
    {"Z370", AsusPlatform::Intel}, {"Z270", AsusPlatform::Intel},
    {"H270", AsusPlatform::Intel}, {"B250", AsusPlatform::Intel},
    {"Z170", AsusPlatform::Intel}, {"B150", AsusPlatform::Intel},
    {"H110", AsusPlatform::Intel},
};

// A model token matches a chipset when it is the chipset itself or
// the chipset plus a short form-factor/feature suffix of letters
// only: B850M, B760I, Z790A, H610M. A digit in the suffix (B8500)
// or a long suffix is a different token, not this chipset. The
// longest matching chipset wins, so X670E beats X670 + suffix "E".
const ChipsetEntry* chipsetForToken(const std::string& token) {
    const ChipsetEntry* best = nullptr;
    for (const auto& entry : kChipsets) {
        const std::string chip = entry.token;
        if (token.size() < chip.size()) continue;
        if (token.compare(0, chip.size(), chip) != 0) continue;
        const std::string suffix = token.substr(chip.size());
        if (suffix.size() > 2) continue;
        bool lettersOnly = true;
        for (char c : suffix)
            if (c < 'A' || c > 'Z') lettersOnly = false;
        if (!lettersOnly) continue;
        if (!best || chip.size() > std::string(best->token).size())
            best = &entry;
    }
    return best;
}

bool namesOtherBrand(const std::vector<std::string>& t) {
    for (const char* brand : {"MSI", "GIGABYTE", "ASROCK", "BIOSTAR",
                              "COLORFUL", "EVGA", "SUPERMICRO", "NZXT"})
        if (hasToken(t, brand)) return true;
    return hasPair(t, "MICRO", "STAR");  // Micro-Star = MSI
}

std::string controllerIdText(uint16_t vid, uint16_t pid) {
    if (vid == 0 && pid == 0) return "";
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%04X:%04X", vid, pid);
    return buf;
}

// Re-classify from VID/PID alone. Every gate below uses this instead
// of the caller-supplied class field, so a hand-built struct that
// claims VerifiedBoardLighting19Af for a sibling PID still refuses.
AsusControllerInfo reclassified(const AsusControllerInfo& controller) {
    return classifyAsusController(controller.vid, controller.pid);
}

bool probeTopologyUsable(const BoardLightingProbeResult& probe) {
    // Counts are trusted only from a discovered config table with
    // in-range values (the ranges parseBoardLightingConfigTable enforces).
    // Anything else is unknown topology, not a guessed count.
    return probe.discovered && probe.argbChannels >= 1 &&
           probe.argbChannels <= 4 && probe.rgbHeaders >= 0 &&
           probe.rgbHeaders <= 4 && probe.mainboardLeds >= 0 &&
           probe.mainboardLeds <= 16;
}

} // namespace

const char* toString(AsusSeries s) {
    switch (s) {
        case AsusSeries::Rog: return "ROG";
        case AsusSeries::RogStrix: return "ROG Strix";
        case AsusSeries::TufGaming: return "TUF Gaming";
        case AsusSeries::Prime: return "Prime";
        case AsusSeries::ProArt: return "ProArt";
        case AsusSeries::Ws: return "WS / Pro WS";
        case AsusSeries::Unknown: return "Unknown series";
    }
    return "Unknown series";
}

const char* toString(AsusPlatform p) {
    switch (p) {
        case AsusPlatform::Intel: return "Intel";
        case AsusPlatform::Amd: return "AMD";
        case AsusPlatform::Unknown: return "Unknown platform";
    }
    return "Unknown platform";
}

AsusModelInfo parseAsusMotherboardModel(const std::string& manufacturer,
                                        const std::string& model) {
    AsusModelInfo info;
    info.manufacturer = manufacturer;
    info.model = model;
    const std::vector<std::string> makerTokens = tokensOf(manufacturer);
    const std::vector<std::string> modelTokens = tokensOf(model);

    info.series = seriesFromTokens(modelTokens);
    for (const std::string& token : modelTokens) {
        if (const ChipsetEntry* chip = chipsetForToken(token)) {
            info.chipset = chip->token;
            info.platform = chip->platform;
            break;  // first chipset token in the model wins
        }
    }

    const bool makerGiven = !makerTokens.empty();
    const bool makerIsAsus = hasToken(makerTokens, "ASUS") ||
                             hasToken(makerTokens, "ASUSTEK");
    const bool modelNamesAsus = hasToken(modelTokens, "ASUS") ||
                                hasToken(modelTokens, "ASUSTEK");
    const bool modelNamesOther = namesOtherBrand(modelTokens);
    // ROG/TUF/Prime/ProArt/WS are ASUS-exclusive series names, so a
    // model string carrying one is an ASUS board even when the
    // manufacturer field is missing (SMBIOS model alone).
    const bool seriesSignal = info.series != AsusSeries::Unknown;

    info.brandKnown = makerGiven || modelNamesAsus || modelNamesOther ||
                      seriesSignal;
    if (makerGiven) {
        // The manufacturer field is authoritative: a non-ASUS maker
        // rejects the board even if the model text looks ASUS-like.
        info.isAsus = makerIsAsus;
        info.explicitNonAsus = !makerIsAsus;
    } else if (modelNamesOther) {
        // Another brand named in the model: reject, even alongside
        // an ASUS-looking token (conflicting identity).
        info.isAsus = false;
        info.explicitNonAsus = true;
    } else {
        info.isAsus = modelNamesAsus || seriesSignal;
        info.explicitNonAsus = false;
    }
    return info;
}

AsusModelInfo parseAsusMotherboardModel(const std::string& model) {
    return parseAsusMotherboardModel("", model);
}

const char* toString(AsusControllerClass c) {
    switch (c) {
        case AsusControllerClass::NotAsus: return "NOT ASUS";
        case AsusControllerClass::VerifiedBoardLighting19Af:
            return "VERIFIED motherboard lighting 19AF";
        case AsusControllerClass::DetectedOnlyKnown:
            return "DETECTED ONLY (known ASUS)";
        case AsusControllerClass::UnknownAsus:
            return "UNSUPPORTED (unknown ASUS)";
    }
    return "UNSUPPORTED (unknown ASUS)";
}

std::vector<std::pair<uint16_t, uint16_t>> asusKnownControllerIds() {
    std::set<std::pair<uint16_t, uint16_t>> ids;
    for (const BackendDescriptor* backend : backendsForBrand("ASUS"))
        for (const auto& id : backend->exactIds) ids.insert(id);
    return {ids.begin(), ids.end()};
}

AsusControllerInfo classifyAsusController(uint16_t vid, uint16_t pid) {
    AsusControllerInfo info;
    info.vid = vid;
    info.pid = pid;
    if (vid != BoardLightingDriver::kVid) {
        info.controllerClass = AsusControllerClass::NotAsus;
        info.label = SupportLabel::Unsupported;
        info.note = "Not an ASUS controller (VID is not 0B05); "
                    "rejected by the ASUS backend.";
        return info;
    }
    if (pid == BoardLightingDriver::kPid) {
        info.controllerClass = AsusControllerClass::VerifiedBoardLighting19Af;
        info.label = SupportLabel::PartiallySupported;
        info.backendId = "asus-board-lighting-verified";
        info.note = "Verified motherboard lighting controller 0B05:19AF: PARTIALLY "
                    "SUPPORTED (probe verified, colour output "
                    "hardware-unverified).";
        return info;
    }
    // Known sibling: identification knowledge comes from the existing
    // registry/database families, never a duplicate list here.
    for (const BackendDescriptor* backend : backendsForBrand("ASUS")) {
        for (const auto& id : backend->exactIds) {
            if (id.first == vid && id.second == pid) {
                info.controllerClass =
                    AsusControllerClass::DetectedOnlyKnown;
                info.label = SupportLabel::DetectedOnly;
                info.backendId = backend->backendId;
                info.note = "Known ASUS controller " +
                            controllerIdText(vid, pid) +
                            ": DETECTED ONLY (identification only, "
                            "no command is ever sent).";
                return info;
            }
        }
    }
    info.controllerClass = AsusControllerClass::UnknownAsus;
    info.label = SupportLabel::Unsupported;
    info.note = "Unknown ASUS controller " + controllerIdText(vid, pid) +
                ": UNSUPPORTED (not in the identification database; "
                "no command, no guessed capabilities).";
    return info;
}

std::vector<std::string> asusSupportedEffects(
    const AsusControllerInfo& controller) {
    std::vector<std::string> out;
    if (!reclassified(controller).isVerified()) return out;
    for (const BoardLightingEffect& effect : boardLightingEffects()) out.push_back(effect.name);
    return out;
}

AsusCapabilities asusCapabilities(const AsusControllerInfo& controller) {
    AsusCapabilities caps;
    const bool verified = reclassified(controller).isVerified();
    caps.effects = asusSupportedEffects(controller);
    caps.perHeaderColor = verified;
    caps.brightnessApplies = verified;
    caps.speedVerified = false;  // no verified speed byte on 19AF
    // Header/zone counts stay -1: without probe data they are
    // unknown and are never derived from model or series.
    return caps;
}

AsusCapabilities asusCapabilities(const AsusControllerInfo& controller,
                                  const BoardLightingProbeResult& probe) {
    AsusCapabilities caps = asusCapabilities(controller);
    // Probe topology is meaningful only for the verified controller
    // it was read from; attached to anything else it is ignored.
    if (!reclassified(controller).isVerified() ||
        !probeTopologyUsable(probe))
        return caps;
    caps.argb5v.headerCount = probe.argbChannels;
    caps.rgb12v.headerCount = probe.rgbHeaders;
    caps.onboardZoneCount = probe.mainboardLeds > 0 ? 1 : 0;
    caps.zoneCount = caps.onboardZoneCount + caps.argb5v.headerCount +
                     caps.rgb12v.headerCount;
    return caps;
}

bool validateAsusEffect(const AsusControllerInfo& controller,
                        const std::string& effectName, std::string& error) {
    const AsusControllerInfo real = reclassified(controller);
    if (!real.isVerified()) {
        error = "Refused: effect '" + effectName +
                "' requested on a " + toString(real.label) +
                " ASUS controller; effects exist only on the "
                "verified 0B05:19AF and nothing was sent.";
        return false;
    }
    if (!findBoardLightingEffect(effectName)) {
        error = "Refused: effect '" + effectName +
                "' is not implemented on the verified motherboard lighting "
                "controller; nothing was sent.";
        return false;
    }
    error.clear();
    return true;
}

bool validateAsusHeaderCommand(const AsusControllerInfo& controller,
                               const AsusCapabilities& capabilities,
                               LightingInterface header,
                               LightingInterface attachedDevice,
                               std::string& error) {
    const AsusControllerInfo real = reclassified(controller);
    if (!real.isVerified()) {
        error = "Refused: header command on a " +
                std::string(toString(real.label)) +
                " ASUS controller; only the verified 0B05:19AF may "
                "receive commands and nothing was sent.";
        return false;
    }
    // Voltage separation first: 5V ARGB and 12V RGB never mix, and
    // an unknown side refuses (existing Phase 3 gate).
    if (!validateHeaderCommand(header, attachedDevice, error))
        return false;
    // 12V RGB headers are detected-only: the probe may count them,
    // but no 12V write is verified on this controller, so a 12V
    // command is refused even when a 12V header is present.
    // Counting a header is never proof of a writable path.
    if (header == LightingInterface::Rgb12V4Pin) {
        error = "Refused: 12V RGB headers are detected-only (no "
                "verified 12V write on this controller); nothing "
                "was sent.";
        return false;
    }
    const int count = header == LightingInterface::Argb5V3Pin
                          ? capabilities.argb5v.headerCount
                          : capabilities.rgb12v.headerCount;
    if (count < 0) {
        error = std::string("Refused: ") + interfaceBadge(header) +
                " header presence is unknown (no probe data); "
                "probe first, nothing was sent.";
        return false;
    }
    if (count == 0) {
        error = std::string("Refused: this board has no ") +
                interfaceBadge(header) +
                " header (probe count is 0); nothing was sent.";
        return false;
    }
    error.clear();
    return true;
}

bool authorizeAsusCommand(const AsusControllerInfo& controller,
                          bool conflictDetected, std::string& error) {
    if (conflictDetected) {
        error = "Refused: a vendor RGB application conflict is "
                "flagged; no command is sent to any ASUS controller "
                "until the conflict is cleared.";
        return false;
    }
    const AsusControllerInfo real = reclassified(controller);
    if (!real.isVerified()) {
        error = "Refused: " + real.note + " No command is sent.";
        return false;
    }
    // The existing registry gate decides: PARTIALLY SUPPORTED +
    // verified protocol + exact VID/PID belonging to the backend.
    const BackendDescriptor* backend = findBackend("asus-board-lighting-verified");
    if (!backend) {
        error = "Refused: verified ASUS backend is missing from the "
                "registry; no command is sent.";
        return false;
    }
    DeviceRecord device;
    device.category = "motherboard";
    device.connection = "usb-hid";
    device.vid = real.vid;
    device.pid = real.pid;
    device.status = CompatibilityStatus::PartiallySupported;
    return authorizeBackendCommand(*backend, device, error);
}

const char* toString(AsusStatusLabel s) {
    switch (s) {
        case AsusStatusLabel::Verified: return "VERIFIED";
        case AsusStatusLabel::Compatible: return "COMPATIBLE";
        case AsusStatusLabel::DetectedOnly: return "DETECTED ONLY";
        case AsusStatusLabel::Unsupported: return "UNSUPPORTED";
    }
    return "UNSUPPORTED";
}

AsusDetection detectAsus(const AsusDetectionInput& input) {
    AsusDetection out;
    out.model = parseAsusMotherboardModel(input.manufacturer, input.model);
    out.controller = classifyAsusController(input.vid, input.pid);
    out.controllerId = controllerIdText(input.vid, input.pid);
    out.conflictDetected = input.conflictDetected;
    out.supportLabel = out.controller.label;

    // A board explicitly naming another brand cannot pair with an
    // ASUS controller claim: identity mismatch refuses everything.
    if (out.model.explicitNonAsus) {
        out.status = AsusStatusLabel::Unsupported;
        out.supportLabel = SupportLabel::Unsupported;
        out.note = "Board identity is not ASUS; rejected by the ASUS "
                   "backend (no command, no capabilities claimed).";
        return out;
    }

    const bool verified = out.controller.isVerified();
    const bool probeUsable =
        verified && input.probe && probeTopologyUsable(*input.probe);

    if (verified) {
        // Firmware and topology come from the probe only.
        if (input.probe && !input.probe->firmware.empty())
            out.firmware = input.probe->firmware;
        if (probeUsable) {
            const AsusCapabilities caps =
                asusCapabilities(out.controller, *input.probe);
            out.argb5vHeaderCount = caps.argb5v.headerCount;
            out.rgb12vHeaderCount = caps.rgb12v.headerCount;
            out.zoneCount = caps.zoneCount;
            out.status = AsusStatusLabel::Verified;
            out.note = "Verified motherboard lighting controller 0B05:19AF with "
                       "discovered probe topology; support stays "
                       "PARTIALLY SUPPORTED until colour output is "
                       "confirmed on hardware.";
        } else {
            out.status = AsusStatusLabel::Compatible;
            out.note = "Verified motherboard lighting controller 0B05:19AF "
                       "identified (COMPATIBLE); header/zone counts "
                       "unknown until a probe discovers them.";
        }
    } else if (out.controller.controllerClass ==
               AsusControllerClass::DetectedOnlyKnown) {
        out.status = AsusStatusLabel::DetectedOnly;
        out.note = out.controller.note;
    } else {
        out.status = AsusStatusLabel::Unsupported;
        out.note = out.controller.note;
    }

    std::string error;
    out.mayCommand =
        authorizeAsusCommand(out.controller, input.conflictDetected, error);
    if (input.conflictDetected && verified)
        out.note += " Command refused: vendor-app conflict flagged.";
    return out;
}

} // namespace urgb
