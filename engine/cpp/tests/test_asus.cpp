// ASUS universal backend tests: motherboard model parser (series,
// platform, brand check), controller-family classification, the
// 19AF-only command gate, 5V ARGB / 12V RGB separation, effects
// gating, probe-only header/zone counts and conflict refusal.
// Software behaviour only: no hardware is touched and nothing here
// proves hardware compatibility beyond what the registry claims.
#include "urgb/asus_backend.hpp"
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
    // ---- parser: series + platform + brand -------------------------
    {
        AsusModelInfo m = parseAsusMotherboardModel(
            "ASUSTeK COMPUTER INC.", "TUF GAMING B850M-E WIFI");
        CHECK(m.isAsus, "ASUSTeK maker is ASUS");
        CHECK(m.series == AsusSeries::TufGaming, "TUF Gaming series");
        CHECK(m.platform == AsusPlatform::Amd, "B850 is AMD");
        CHECK(m.chipset == "B850", "B850M token gives B850 chipset");
    }
    {
        AsusModelInfo m =
            parseAsusMotherboardModel("ASUS ROG Strix B650E-F Gaming WiFi");
        CHECK(m.isAsus && m.series == AsusSeries::RogStrix,
              "ROG Strix series (not plain ROG)");
        CHECK(m.platform == AsusPlatform::Amd && m.chipset == "B650E",
              "B650E is AMD, longest chipset token wins");
    }
    {
        AsusModelInfo m =
            parseAsusMotherboardModel("ROG STRIX Z790-E GAMING WIFI");
        CHECK(m.isAsus, "ROG Strix model alone is ASUS (series signal)");
        CHECK(m.series == AsusSeries::RogStrix &&
                  m.platform == AsusPlatform::Intel &&
                  m.chipset == "Z790",
              "ROG Strix Z790 is Intel");
    }
    {
        AsusModelInfo m =
            parseAsusMotherboardModel("ASUS", "ROG MAXIMUS Z890 HERO");
        CHECK(m.series == AsusSeries::Rog &&
                  m.platform == AsusPlatform::Intel,
              "plain ROG series, Z890 Intel");
    }
    {
        AsusModelInfo m =
            parseAsusMotherboardModel("ASUS", "ROG CROSSHAIR X870E HERO");
        CHECK(m.series == AsusSeries::Rog &&
                  m.platform == AsusPlatform::Amd &&
                  m.chipset == "X870E",
              "ROG Crosshair X870E is AMD");
    }
    {
        AsusModelInfo m =
            parseAsusMotherboardModel("ASUS", "PRIME B760M-A WIFI");
        CHECK(m.series == AsusSeries::Prime &&
                  m.platform == AsusPlatform::Intel &&
                  m.chipset == "B760",
              "Prime B760M is Intel");
    }
    {
        AsusModelInfo m =
            parseAsusMotherboardModel("ASUS", "PRIME A620M-K");
        CHECK(m.series == AsusSeries::Prime &&
                  m.platform == AsusPlatform::Amd,
              "Prime A620M is AMD (series does not imply platform)");
    }
    {
        AsusModelInfo m =
            parseAsusMotherboardModel("ASUS", "ProArt X670E-CREATOR WIFI");
        CHECK(m.series == AsusSeries::ProArt &&
                  m.platform == AsusPlatform::Amd &&
                  m.chipset == "X670E",
              "ProArt X670E is AMD");
    }
    {
        AsusModelInfo m =
            parseAsusMotherboardModel("ASUS", "ProArt Z790-CREATOR WIFI");
        CHECK(m.series == AsusSeries::ProArt &&
                  m.platform == AsusPlatform::Intel,
              "ProArt Z790 is Intel");
    }
    {
        AsusModelInfo m =
            parseAsusMotherboardModel("ASUS", "Pro WS W790-ACE");
        CHECK(m.series == AsusSeries::Ws &&
                  m.platform == AsusPlatform::Intel,
              "Pro WS W790 is WS series, Intel");
    }
    {
        AsusModelInfo m =
            parseAsusMotherboardModel("ASUS", "WS X299 SAGE");
        CHECK(m.series == AsusSeries::Ws &&
                  m.platform == AsusPlatform::Intel,
              "WS X299 is WS series, Intel");
    }
    {
        AsusModelInfo m =
            parseAsusMotherboardModel("ASUS", "TUF GAMING H610M-E D4");
        CHECK(m.series == AsusSeries::TufGaming &&
                  m.platform == AsusPlatform::Intel &&
                  m.chipset == "H610",
              "TUF H610M is Intel");
    }
    {
        // ASUS board, no known series, chipset still parsed.
        AsusModelInfo m =
            parseAsusMotherboardModel("ASUS", "EX-B760M-V5");
        CHECK(m.isAsus && m.series == AsusSeries::Unknown &&
                  m.platform == AsusPlatform::Intel,
              "unknown series stays unknown, chipset parsed");
    }
    {
        // No chipset token: no platform claim, ever.
        AsusModelInfo m = parseAsusMotherboardModel("ASUS", "ROG STRIX");
        CHECK(m.series == AsusSeries::RogStrix &&
                  m.platform == AsusPlatform::Unknown &&
                  m.chipset.empty(),
              "no chipset token, no platform guess");
    }
    {
        // Digit-suffix token is not a chipset (B8500 != B850).
        AsusModelInfo m = parseAsusMotherboardModel("ASUS", "PRIME B8500");
        CHECK(m.chipset.empty() && m.platform == AsusPlatform::Unknown,
              "B8500 does not match B850");
    }
    CHECK(std::string(toString(AsusSeries::RogStrix)) == "ROG Strix" &&
              std::string(toString(AsusSeries::TufGaming)) ==
                  "TUF Gaming" &&
              std::string(toString(AsusSeries::Ws)) == "WS / Pro WS",
          "series labels");
    CHECK(std::string(toString(AsusPlatform::Amd)) == "AMD" &&
              std::string(toString(AsusPlatform::Intel)) == "Intel",
          "platform labels");

    // ---- parser: brand rejection ------------------------------------
    {
        AsusModelInfo m = parseAsusMotherboardModel(
            "Micro-Star International", "MAG B760M MORTAR");
        CHECK(!m.isAsus && m.explicitNonAsus,
              "MSI manufacturer rejected");
    }
    {
        AsusModelInfo m =
            parseAsusMotherboardModel("MSI", "ROG STRIX B650E-F");
        CHECK(!m.isAsus && m.explicitNonAsus,
              "non-ASUS maker rejects even ASUS-looking model");
    }
    {
        AsusModelInfo m =
            parseAsusMotherboardModel("GIGABYTE B760M DS3H");
        CHECK(!m.isAsus && m.explicitNonAsus,
              "Gigabyte model rejected");
    }
    {
        AsusModelInfo m = parseAsusMotherboardModel("B760M DS3H");
        CHECK(!m.isAsus && !m.explicitNonAsus && !m.brandKnown,
              "brandless model is not claimed as ASUS");
        CHECK(m.platform == AsusPlatform::Intel,
              "brandless model still parses chipset");
    }
    {
        AsusModelInfo m = parseAsusMotherboardModel("", "");
        CHECK(!m.isAsus && m.series == AsusSeries::Unknown &&
                  m.platform == AsusPlatform::Unknown,
              "empty identity claims nothing");
    }

    // ---- controller classification ----------------------------------
    AsusControllerInfo verified = classifyAsusController(0x0B05, 0x19AF);
    CHECK(verified.controllerClass ==
                  AsusControllerClass::VerifiedBoardLighting19Af &&
              verified.isVerified(),
          "19AF is the verified family");
    CHECK(verified.label == SupportLabel::PartiallySupported,
          "19AF label stays PARTIALLY SUPPORTED");
    CHECK(verified.backendId == "asus-board-lighting-verified",
          "19AF maps to verified backend");

    // Every other known ASUS PID: DETECTED ONLY, never verified.
    int knownCount = 0;
    for (const auto& id : asusKnownControllerIds()) {
        ++knownCount;
        AsusControllerInfo c = classifyAsusController(id.first, id.second);
        if (id.second == 0x19AF) {
            CHECK(c.isVerified(), "known list: 19AF verified");
        } else {
            CHECK(c.controllerClass ==
                          AsusControllerClass::DetectedOnlyKnown &&
                      c.label == SupportLabel::DetectedOnly &&
                      !c.isVerified(),
                  (std::string("known ASUS PID detected only: ") +
                   std::to_string(id.second))
                      .c_str());
        }
    }
    CHECK(knownCount >= 30, "known ASUS ID list comes from registry");
    {
        std::set<std::pair<uint16_t, uint16_t>> seen;
        bool unique = true;
        for (const auto& id : asusKnownControllerIds())
            if (!seen.insert(id).second) unique = false;
        CHECK(unique, "known ASUS IDs de-duplicated");
    }
    // Named siblings from the existing families.
    for (uint16_t pid : {0x18F3, 0x1936, 0x1939, 0x1988, 0x1AA6, 0x1BED,
                         0x1845, 0x1C8D}) {
        AsusControllerInfo c = classifyAsusController(0x0B05, pid);
        CHECK(c.controllerClass ==
                  AsusControllerClass::DetectedOnlyKnown,
              "sibling/ROG PID detected only");
    }
    {
        AsusControllerInfo c = classifyAsusController(0x0B05, 0xFFFF);
        CHECK(c.controllerClass == AsusControllerClass::UnknownAsus &&
                  c.label == SupportLabel::Unsupported &&
                  !c.isVerified(),
              "unknown ASUS PID is UNSUPPORTED");
    }
    {
        AsusControllerInfo c = classifyAsusController(0x1462, 0x7C37);
        CHECK(c.controllerClass == AsusControllerClass::NotAsus &&
                  !c.isAsus() && !c.isVerified(),
              "non-ASUS VID rejected");
    }
    {
        // Right PID, wrong VID is not the verified controller.
        AsusControllerInfo c = classifyAsusController(0x1462, 0x19AF);
        CHECK(!c.isVerified(), "19AF under another VID is not verified");
    }

    // ---- command gate: only exact 19AF, conflict always refuses -----
    std::string err;
    CHECK(authorizeAsusCommand(verified, false, err) && err.empty(),
          "verified 19AF authorised");
    CHECK(!authorizeAsusCommand(verified, true, err) && !err.empty(),
          "conflict flag refuses even verified 19AF");
    for (const auto& id : asusKnownControllerIds()) {
        if (id.second == 0x19AF) continue;
        AsusControllerInfo c = classifyAsusController(id.first, id.second);
        CHECK(!authorizeAsusCommand(c, false, err),
              "known sibling never authorised");
    }
    CHECK(!authorizeAsusCommand(classifyAsusController(0x0B05, 0xFFFF),
                                false, err),
          "unknown ASUS never authorised");
    CHECK(!authorizeAsusCommand(classifyAsusController(0x1462, 0x7C37),
                                false, err),
          "non-ASUS never authorised");
    CHECK(!authorizeAsusCommand(classifyAsusController(0, 0), false, err),
          "zero VID/PID never authorised");
    {
        // Forged struct: claims verified class for a sibling PID.
        AsusControllerInfo forged;
        forged.controllerClass = AsusControllerClass::VerifiedBoardLighting19Af;
        forged.vid = 0x0B05;
        forged.pid = 0x1939;
        forged.label = SupportLabel::PartiallySupported;
        CHECK(!authorizeAsusCommand(forged, false, err),
              "forged verified struct refused (re-classified)");
        CHECK(asusSupportedEffects(forged).empty(),
              "forged verified struct gets no effects");
    }

    // ---- capabilities + effects gating -------------------------------
    {
        AsusCapabilities caps = asusCapabilities(verified);
        CHECK(!caps.effects.empty(), "verified controller has effects");
        CHECK(caps.effects == asusSupportedEffects(verified),
              "capability effects match supported list");
        bool hasStatic = false, hasRainbow = false;
        for (const std::string& e : caps.effects) {
            if (e == "static") hasStatic = true;
            if (e == "rainbow") hasRainbow = true;
        }
        CHECK(hasStatic && hasRainbow, "effect list carries real modes");
        CHECK(caps.argb5v.headerCount == -1 &&
                  caps.rgb12v.headerCount == -1 &&
                  caps.zoneCount == -1 && caps.onboardZoneCount == -1,
              "no probe: all counts unknown (-1)");
        CHECK(caps.argb5v.interface == LightingInterface::Argb5V3Pin &&
                  caps.rgb12v.interface == LightingInterface::Rgb12V4Pin,
              "5V and 12V are separate capability fields");
        CHECK(AsusArgb5VCapability::kVolts == 5 &&
                  AsusRgb12VCapability::kVolts == 12,
              "capability voltage facts");
        CHECK(caps.perHeaderColor && caps.brightnessApplies &&
                  !caps.speedVerified,
              "verified caps: per-header colour, no speed claim");
    }
    for (uint16_t pid : {0x1939, 0xFFFF}) {
        AsusControllerInfo c = classifyAsusController(0x0B05, pid);
        AsusCapabilities caps = asusCapabilities(c);
        CHECK(caps.effects.empty() && asusSupportedEffects(c).empty(),
              "non-verified controller: empty effects");
        CHECK(!caps.perHeaderColor && !caps.brightnessApplies,
              "non-verified controller: no colour capabilities");
        CHECK(!validateAsusEffect(c, "static", err) && !err.empty(),
              "effect request refused on non-verified controller");
    }
    CHECK(validateAsusEffect(verified, "static", err),
          "static allowed on verified controller");
    CHECK(validateAsusEffect(verified, "rainbow", err),
          "rainbow allowed on verified controller");
    CHECK(!validateAsusEffect(verified, "no-such-effect", err),
          "unknown effect refused even on verified controller");
    CHECK(!validateAsusEffect(classifyAsusController(0x1462, 0x7C37),
                              "static", err),
          "effect refused on non-ASUS controller");

    // ---- probe-only topology -----------------------------------------
    BoardLightingProbeResult probe;
    probe.present = true;
    probe.discovered = true;
    probe.firmware = "AULA3-AR32-0207";
    probe.argbChannels = 3;
    probe.rgbHeaders = 1;
    probe.mainboardLeds = 4;
    {
        AsusCapabilities caps = asusCapabilities(verified, probe);
        CHECK(caps.argb5v.headerCount == 3, "probe: 3x 5V ARGB headers");
        CHECK(caps.rgb12v.headerCount == 1, "probe: 1x 12V RGB header");
        CHECK(caps.onboardZoneCount == 1, "probe: onboard zone present");
        CHECK(caps.zoneCount == 5, "probe: zones = onboard + 5V + 12V");
    }
    {
        BoardLightingProbeResult noOnboard = probe;
        noOnboard.mainboardLeds = 0;
        noOnboard.rgbHeaders = 0;
        AsusCapabilities caps = asusCapabilities(verified, noOnboard);
        CHECK(caps.onboardZoneCount == 0 && caps.rgb12v.headerCount == 0 &&
                  caps.zoneCount == 3,
              "probe zeros are real answers, kept separate per voltage");
    }
    {
        BoardLightingProbeResult undiscovered = probe;
        undiscovered.discovered = false;
        AsusCapabilities caps = asusCapabilities(verified, undiscovered);
        CHECK(caps.argb5v.headerCount == -1 && caps.zoneCount == -1,
              "undiscovered probe: counts stay unknown");
    }
    {
        BoardLightingProbeResult implausible = probe;
        implausible.argbChannels = 9;
        AsusCapabilities caps = asusCapabilities(verified, implausible);
        CHECK(caps.argb5v.headerCount == -1 && caps.zoneCount == -1,
              "out-of-range probe counts are not trusted");
    }
    {
        // Probe data attached to a sibling controller is ignored.
        AsusControllerInfo sibling = classifyAsusController(0x0B05, 0x1939);
        AsusCapabilities caps = asusCapabilities(sibling, probe);
        CHECK(caps.argb5v.headerCount == -1 && caps.zoneCount == -1 &&
                  caps.effects.empty(),
              "probe topology never transfers to a sibling PID");
    }

    // ---- 5V / 12V header command validation ---------------------------
    {
        AsusCapabilities caps = asusCapabilities(verified, probe);
        CHECK(validateAsusHeaderCommand(verified, caps,
                                        LightingInterface::Argb5V3Pin,
                                        LightingInterface::Argb5V3Pin, err),
              "5V device on probed 5V header allowed");
        CHECK(!validateAsusHeaderCommand(verified, caps,
                                         LightingInterface::Rgb12V4Pin,
                                         LightingInterface::Rgb12V4Pin, err) &&
                  err.find("detected-only") != std::string::npos,
              "12V header detected-only: command refused even when counted");
        CHECK(!validateAsusHeaderCommand(verified, caps,
                                         LightingInterface::Argb5V3Pin,
                                         LightingInterface::Rgb12V4Pin,
                                         err) &&
                  !err.empty(),
              "12V device on 5V header refused (mismatch)");
        CHECK(!validateAsusHeaderCommand(verified, caps,
                                         LightingInterface::Rgb12V4Pin,
                                         LightingInterface::Argb5V3Pin,
                                         err),
              "5V device on 12V header refused (mismatch)");
        CHECK(!validateAsusHeaderCommand(verified, caps,
                                         LightingInterface::Unknown,
                                         LightingInterface::Argb5V3Pin,
                                         err),
              "unknown header voltage refused");
        CHECK(!validateAsusHeaderCommand(verified, caps,
                                         LightingInterface::Argb5V3Pin,
                                         LightingInterface::Unknown, err),
              "unknown device voltage refused");
    }
    {
        // No probe: header presence unknown, command refused.
        AsusCapabilities caps = asusCapabilities(verified);
        CHECK(!validateAsusHeaderCommand(verified, caps,
                                         LightingInterface::Argb5V3Pin,
                                         LightingInterface::Argb5V3Pin,
                                         err),
              "unprobed 5V header presence unknown: refused");
    }
    {
        // Probed board with no 12V header: 12V command refused,
        // 5V command still allowed (counts are per-voltage).
        BoardLightingProbeResult p = probe;
        p.rgbHeaders = 0;
        AsusCapabilities caps = asusCapabilities(verified, p);
        CHECK(!validateAsusHeaderCommand(verified, caps,
                                         LightingInterface::Rgb12V4Pin,
                                         LightingInterface::Rgb12V4Pin,
                                         err),
              "no 12V header on board: 12V command refused");
        CHECK(validateAsusHeaderCommand(verified, caps,
                                        LightingInterface::Argb5V3Pin,
                                        LightingInterface::Argb5V3Pin, err),
              "5V command unaffected by absent 12V header");
    }
    {
        // Matching voltages still refuse on a non-verified controller.
        AsusControllerInfo sibling = classifyAsusController(0x0B05, 0x1939);
        AsusCapabilities caps = asusCapabilities(verified, probe);
        CHECK(!validateAsusHeaderCommand(sibling, caps,
                                         LightingInterface::Argb5V3Pin,
                                         LightingInterface::Argb5V3Pin,
                                         err),
              "header command refused on detected-only controller");
        AsusControllerInfo unknown = classifyAsusController(0x0B05, 0xFFFF);
        CHECK(!validateAsusHeaderCommand(unknown, caps,
                                         LightingInterface::Argb5V3Pin,
                                         LightingInterface::Argb5V3Pin,
                                         err),
              "header command refused on unknown ASUS controller");
    }

    // ---- detection result ---------------------------------------------
    {
        AsusDetectionInput in;
        in.manufacturer = "ASUSTeK COMPUTER INC.";
        in.model = "TUF GAMING B850M-E WIFI";
        in.vid = 0x0B05;
        in.pid = 0x19AF;
        in.probe = &probe;
        AsusDetection d = detectAsus(in);
        CHECK(d.status == AsusStatusLabel::Verified, "detect: VERIFIED");
        CHECK(std::string(toString(d.status)) == "VERIFIED",
              "status label VERIFIED");
        CHECK(d.supportLabel == SupportLabel::PartiallySupported,
              "VERIFIED probe still PARTIALLY SUPPORTED support");
        CHECK(d.controllerId == "0B05:19AF", "controller ID formatted");
        CHECK(d.firmware == "AULA3-AR32-0207", "firmware from probe");
        CHECK(d.argb5vHeaderCount == 3 && d.rgb12vHeaderCount == 1 &&
                  d.zoneCount == 5,
              "detect counts from probe, per voltage");
        CHECK(d.model.series == AsusSeries::TufGaming &&
                  d.model.platform == AsusPlatform::Amd,
              "detect carries parsed model");
        CHECK(d.mayCommand, "detect: verified pair may command");
    }
    {
        AsusDetectionInput in;
        in.manufacturer = "ASUS";
        in.model = "ROG STRIX B650E-F GAMING WIFI";
        in.vid = 0x0B05;
        in.pid = 0x19AF;
        AsusDetection d = detectAsus(in);  // no probe
        CHECK(d.status == AsusStatusLabel::Compatible,
              "detect without probe: COMPATIBLE");
        CHECK(d.firmware.empty() && d.argb5vHeaderCount == -1 &&
                  d.rgb12vHeaderCount == -1 && d.zoneCount == -1,
              "no probe: firmware/counts unknown, not guessed");
        CHECK(d.mayCommand, "compatible 19AF may command via gate");
    }
    {
        AsusDetectionInput in;
        in.manufacturer = "ASUS";
        in.model = "TUF GAMING B850M-E WIFI";
        in.vid = 0x0B05;
        in.pid = 0x19AF;
        in.probe = &probe;
        in.conflictDetected = true;
        AsusDetection d = detectAsus(in);
        CHECK(d.status == AsusStatusLabel::Verified && !d.mayCommand,
              "conflict: verified identity, command refused");
    }
    {
        AsusDetectionInput in;
        in.manufacturer = "ASUS";
        in.model = "PRIME Z790-P";
        in.vid = 0x0B05;
        in.pid = 0x1939;
        in.probe = &probe;  // must be ignored for a sibling
        AsusDetection d = detectAsus(in);
        CHECK(d.status == AsusStatusLabel::DetectedOnly &&
                  std::string(toString(d.status)) == "DETECTED ONLY",
              "detect sibling: DETECTED ONLY");
        CHECK(!d.mayCommand && d.firmware.empty() &&
                  d.argb5vHeaderCount == -1 && d.zoneCount == -1,
              "sibling: no command, no probe claims");
    }
    {
        AsusDetectionInput in;
        in.manufacturer = "ASUS";
        in.model = "PRIME Z790-P";
        in.vid = 0x0B05;
        in.pid = 0xFFFF;
        AsusDetection d = detectAsus(in);
        CHECK(d.status == AsusStatusLabel::Unsupported && !d.mayCommand,
              "detect unknown ASUS PID: UNSUPPORTED");
    }
    {
        AsusDetectionInput in;
        in.manufacturer = "Micro-Star International";
        in.model = "MAG B760M MORTAR";
        in.vid = 0x0B05;
        in.pid = 0x19AF;  // identity mismatch: non-ASUS board
        in.probe = &probe;
        AsusDetection d = detectAsus(in);
        CHECK(d.status == AsusStatusLabel::Unsupported && !d.mayCommand,
              "non-ASUS board rejected even with 19AF present");
    }
    {
        AsusDetectionInput in;
        in.manufacturer = "ASUS";
        in.model = "PRIME Z790-P";
        in.vid = 0x1462;
        in.pid = 0x7C37;
        AsusDetection d = detectAsus(in);
        CHECK(d.status == AsusStatusLabel::Unsupported && !d.mayCommand,
              "non-ASUS controller on ASUS board: UNSUPPORTED");
    }
    {
        AsusDetection d = detectAsus(AsusDetectionInput{});
        CHECK(d.status == AsusStatusLabel::Unsupported && !d.mayCommand &&
                  d.controllerId.empty() && d.zoneCount == -1,
              "empty detection claims nothing");
    }

    std::printf("asus: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
