#pragma once
#include "urgb/board_lighting_driver.hpp"
#include "urgb/backend_registry.hpp"
#include "urgb/lighting_interface.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace urgb {

// ASUS universal backend layer.
//
// One place that answers, for any ASUS motherboard/controller pair:
// what series and platform is the board, which controller family is
// this, what may be claimed about it, and may a command be sent?
//
// Honesty/safety rules, enforced here (not just documented):
//   * Exactly one controller may receive commands: the verified motherboard lighting
//     controller 0B05:19AF, and only through the existing registry
//     gate (backend_registry.hpp). Its support label stays PARTIALLY
//     SUPPORTED: probe/firmware/channel discovery are verified on
//     real hardware, colour output is still hardware-UNVERIFIED.
//   * Every other ASUS VID/PID already known to the registry/database
//     is DETECTED ONLY: identification, never a command.
//   * An unknown ASUS PID is UNSUPPORTED (unknown controller): no
//     command, no effects, no guessed header counts.
//   * A non-ASUS VID, or a board whose manufacturer/model names a
//     different brand, is rejected outright.
//   * Header/zone counts come only from a discovered probe result.
//     Without probe data they stay -1 (unknown), never guessed from
//     the model name or the series.
//   * 5V ARGB and 12V RGB capabilities are separate struct fields;
//     a voltage mismatch (or an unknown side) is refused.
//   * A vendor-app conflict flag refuses every command, including
//     to the verified controller.
//   * The validate/authorize functions re-classify from VID/PID
//     instead of trusting the class field of a caller-built struct,
//     so a forged "verified" info object cannot open the gate.

// ---- Motherboard model parsing --------------------------------------

enum class AsusSeries {
    Unknown,
    Rog,        // ROG (non-Strix)
    RogStrix,   // ROG Strix
    TufGaming,  // TUF Gaming (a bare TUF token counts too)
    Prime,      // Prime
    ProArt,     // ProArt / Pro Art
    Ws          // WS and Pro WS workstation boards
};
const char* toString(AsusSeries s);

enum class AsusPlatform { Unknown, Intel, Amd };
const char* toString(AsusPlatform p);

struct AsusModelInfo {
    bool isAsus = false;          // brand check passed
    bool brandKnown = false;      // a brand signal was present at all
    bool explicitNonAsus = false; // another brand was named: reject
    std::string manufacturer;     // as supplied
    std::string model;            // as supplied
    AsusSeries series = AsusSeries::Unknown;
    AsusPlatform platform = AsusPlatform::Unknown;
    std::string chipset;          // "B850", "Z790", ...; "" = unknown
};

// Parse an SMBIOS-style manufacturer + model pair, e.g.
// ("ASUSTeK COMPUTER INC.", "TUF GAMING B850M-E WIFI") or
// ("ASUS", "ROG Strix Z790-E Gaming WiFi").
//
// Brand check: an ASUS/ASUSTeK manufacturer token, an ASUS token in
// the model, or an ASUS-exclusive series token (ROG, TUF, Prime,
// ProArt, WS) makes it ASUS. A non-ASUS manufacturer, or another
// brand named in the model, is an explicit rejection even if the
// rest of the string looks ASUS-like. Series/platform are still
// parsed on rejection so callers can show what was seen; isAsus is
// the field that gates everything else.
//
// Platform comes only from the chipset token table (B850/X870/B650/
// X670/A620/... = AMD, Z890/Z790/B760/H610/... = Intel). No chipset
// token, no platform claim.
AsusModelInfo parseAsusMotherboardModel(const std::string& manufacturer,
                                        const std::string& model);
// Model-string-only convenience form (manufacturer unknown).
AsusModelInfo parseAsusMotherboardModel(const std::string& model);

// ---- Controller-family classification --------------------------------

enum class AsusControllerClass {
    NotAsus,            // VID is not ASUS 0B05: rejected
    VerifiedBoardLighting19Af,   // 0B05:19AF, the one command-capable family
    DetectedOnlyKnown,  // known ASUS PID in the registry/database
    UnknownAsus         // ASUS VID, PID not known: UNSUPPORTED
};
const char* toString(AsusControllerClass c);

struct AsusControllerInfo {
    AsusControllerClass controllerClass = AsusControllerClass::NotAsus;
    uint16_t vid = 0;
    uint16_t pid = 0;
    // Registry support label for this controller. Verified 19AF is
    // PartiallySupported (never upgraded here); known siblings are
    // DetectedOnly; unknown ASUS and non-ASUS are Unsupported.
    SupportLabel label = SupportLabel::Unsupported;
    std::string backendId;  // registry backend that identifies it, ""
    std::string note;       // honest one-line status
    bool isAsus() const { return vid == BoardLightingDriver::kVid; }
    bool isVerified() const {
        return controllerClass == AsusControllerClass::VerifiedBoardLighting19Af &&
               vid == BoardLightingDriver::kVid && pid == BoardLightingDriver::kPid;
    }
};

// Classify by exact VID/PID. Known-PID knowledge is read from the
// existing backend registry (the verified backend, the ASUS motherboard lighting
// sibling family and the ROG peripheral family), never from a second
// hand-maintained list that could drift from the database.
AsusControllerInfo classifyAsusController(uint16_t vid, uint16_t pid);
// Every ASUS VID/PID pair the registry knows, de-duplicated and
// sorted. Identification only: presence here is not support.
std::vector<std::pair<uint16_t, uint16_t>> asusKnownControllerIds();

// ---- Capabilities -----------------------------------------------------
// 5V ARGB and 12V RGB are separate fields with separate counts. There
// is deliberately no combined "rgbHeaders" number and no conversion
// between the two: commanding one as the other can damage hardware.

struct AsusArgb5VCapability {
    LightingInterface interface = LightingInterface::Argb5V3Pin;
    static constexpr int kVolts = 5;
    static constexpr int kPins = 3;
    static constexpr bool kAddressable = true;
    int headerCount = -1;  // -1 = unknown (no probe data), never guessed
};
struct AsusRgb12VCapability {
    LightingInterface interface = LightingInterface::Rgb12V4Pin;
    static constexpr int kVolts = 12;
    static constexpr int kPins = 4;
    static constexpr bool kAddressable = false;
    int headerCount = -1;  // -1 = unknown (no probe data), never guessed
};

struct AsusCapabilities {
    AsusArgb5VCapability argb5v;
    AsusRgb12VCapability rgb12v;
    int onboardZoneCount = -1;  // -1 unknown; 0/1 from probe only
    int zoneCount = -1;         // onboard + 5V + 12V zones, probe only
    // Firmware effect names. Non-empty only for the verified 19AF
    // controller; every other family gets an empty list.
    std::vector<std::string> effects;
    bool perHeaderColor = false;    // verified controller only
    bool brightnessApplies = false; // colour scaling, verified only
    // No verified speed byte exists on 19AF (firmware runs at
    // controller speed), so this is false for every family.
    bool speedVerified = false;
};

// Capabilities without probe data: effects for the verified
// controller, all header/zone counts unknown (-1).
AsusCapabilities asusCapabilities(const AsusControllerInfo& controller);
// Capabilities with probe data. Counts are taken only when the
// controller is the verified 19AF *and* the probe actually
// discovered the config table with in-range values; probe data
// attached to any other controller is ignored, not trusted.
AsusCapabilities asusCapabilities(const AsusControllerInfo& controller,
                                  const BoardLightingProbeResult& probe);

// Effect names this controller may be offered. Empty unless verified.
std::vector<std::string> asusSupportedEffects(
    const AsusControllerInfo& controller);
// One effect request: refused for non-verified controllers and for
// effect names the verified controller does not implement.
bool validateAsusEffect(const AsusControllerInfo& controller,
                        const std::string& effectName, std::string& error);

// Header command gate: verified controller only, 5V/12V must match
// exactly (existing validateHeaderCommand), and the header type must
// be known to exist from probe data (count > 0). A header type whose
// presence is unknown, or known to be absent, is refused: probe
// first, then command.
bool validateAsusHeaderCommand(const AsusControllerInfo& controller,
                               const AsusCapabilities& capabilities,
                               LightingInterface header,
                               LightingInterface attachedDevice,
                               std::string& error);

// ---- Command authorisation -------------------------------------------
// The ASUS-layer gate above the driver. True only for the exact
// verified 0B05:19AF pair passing the existing registry gate, with
// no vendor-app conflict. Unknown/detected-only/non-ASUS controllers
// always refuse, and so does any conflict flag.
bool authorizeAsusCommand(const AsusControllerInfo& controller,
                          bool conflictDetected, std::string& error);

// ---- Detection result --------------------------------------------------

enum class AsusStatusLabel {
    Verified,     // 19AF + discovered probe (colour still partial)
    Compatible,   // 19AF identified, probe not (yet) discovered
    DetectedOnly, // known ASUS PID, identification only
    Unsupported   // unknown ASUS, non-ASUS, or brand mismatch
};
const char* toString(AsusStatusLabel s);

struct AsusDetectionInput {
    std::string manufacturer;  // SMBIOS manufacturer, may be ""
    std::string model;         // SMBIOS model, may be ""
    uint16_t vid = 0;
    uint16_t pid = 0;
    // Probe result when one was run (firmware + header topology).
    // nullptr = no probe data: firmware unknown, counts -1.
    const BoardLightingProbeResult* probe = nullptr;
    bool conflictDetected = false;  // vendor RGB app also driving it
};

struct AsusDetection {
    AsusModelInfo model;
    AsusControllerInfo controller;
    std::string controllerId;  // "0B05:19AF"; "" when no ID supplied
    std::string firmware;      // from probe only; "" = unknown
    int argb5vHeaderCount = -1;
    int rgb12vHeaderCount = -1;
    int zoneCount = -1;
    AsusStatusLabel status = AsusStatusLabel::Unsupported;
    SupportLabel supportLabel = SupportLabel::Unsupported;
    bool conflictDetected = false;
    // True only when authorizeAsusCommand passes for this detection.
    bool mayCommand = false;
    std::string note;
};

AsusDetection detectAsus(const AsusDetectionInput& input);

} // namespace urgb
