// Universal engine tests: canonical statuses, PRIME X570 board
// profiles, independent adapters, protocol selection, safety
// decisions, lighting catalogue and roadmap. No hardware.
#include "urgb/gpu_backend.hpp"
#include "urgb/streaming.hpp"
#include "urgb/universal_engine.hpp"

#include <cstdio>
#include <set>
#include <string>

using namespace urgb;

static int checks = 0;
static int failures = 0;
#define CHECK(cond, name)                                     \
    do {                                                      \
        ++checks;                                             \
        if (!(cond)) {                                        \
            ++failures;                                       \
            std::printf("FAIL %s\n", name);                   \
        }                                                     \
    } while (0)

int main() {
    // Exactly five canonical labels.
    std::set<std::string> labels;
    for (auto status : {CanonicalStatus::Verified,
                        CanonicalStatus::Compatible,
                        CanonicalStatus::DetectedOnly,
                        CanonicalStatus::Unsupported,
                        CanonicalStatus::NotVerified}) {
        labels.insert(toString(status));
        CHECK(isCanonicalStatusLabel(toString(status)),
              "canonical label");
    }
    CHECK(labels.size() == 5, "exactly five status labels");
    CanonicalStatus parsed;
    CHECK(canonicalStatusFromString("PARTIALLY SUPPORTED", parsed) &&
              parsed == CanonicalStatus::Verified,
          "legacy partially maps to VERIFIED label");
    CHECK(canonicalStatusFromString("unknown", parsed) &&
              parsed == CanonicalStatus::NotVerified,
          "legacy unknown maps to NOT VERIFIED");
    CHECK(!isCanonicalStatusLabel("SUPPORTED"),
          "SUPPORTED is not a canonical label");
    CHECK(!mayReceiveCommands(CompatibilityStatus::Compatible),
          "COMPATIBLE never receives commands");
    CHECK(!mayReceiveCommands(CompatibilityStatus::NotVerified),
          "NOT VERIFIED never receives commands");
    CHECK(std::string(toString(CompatibilityStatus::UnknownHardware)) ==
              "NOT VERIFIED",
          "unknown hardware label is NOT VERIFIED");

    // PRIME X570 family: four profiles, COMPATIBLE, never VERIFIED,
    // never controllable without a physical test.
    const auto& profiles = boardProfiles();
    CHECK(profiles.size() == 4, "four PRIME X570 profiles");
    std::set<std::string> models;
    for (const auto& profile : profiles) {
        models.insert(profile.model);
        CHECK(profile.status == CanonicalStatus::Compatible,
              "X570 profile COMPATIBLE");
        CHECK(!profile.controllable, "X570 profile not controllable");
        CHECK(!profile.physicalTestVerified,
              "X570 physical test not verified");
        CHECK(profile.argbHeaders == 1, "X570 one ARGB header");
        CHECK(profile.rgb12vHeaders == 2, "X570 two 12V headers");
        CHECK(profile.onboardZones == -1,
              "X570 onboard zones not guessed");
        CHECK(profile.controllerType.find("motherboard lighting") !=
                  std::string::npos,
              "X570 motherboard lighting controller type");
        CHECK(profile.protocol.find("USB HID") != std::string::npos,
              "X570 protocol USB HID preferred");
    }
    CHECK(models.count("PRIME X570-P") &&
              models.count("PRIME X570-P/CSM") &&
              models.count("PRIME X570-PRO") &&
              models.count("PRIME X570-PRO/CSM"),
          "all four X570 models present");
    const BoardProfile* csm =
        findBoardProfile("ASUSTeK COMPUTER INC.", "PRIME X570-PRO/CSM");
    CHECK(csm && csm->model == "PRIME X570-PRO/CSM",
          "CSM matches its own profile, not the base model");
    CHECK(findBoardProfile("MSI", "PRIME X570-P") == nullptr,
          "another brand never matches an ASUS profile");
    CHECK(findBoardProfile("ASUS", "TUF GAMING B850M-E WIFI") ==
              nullptr,
          "unprofiled board has no profile");

    // Independent adapters: only ASUS controllable today.
    const auto& adapters = universalAdapters();
    CHECK(adapters.size() == 8, "eight vendor adapters (Razer/Corsair/OMEN add)");
    int controllable = 0;
    for (const auto& adapter : adapters) {
        if (adapter.controllable) ++controllable;
        CHECK(isCanonicalStatusLabel(toString(adapter.status)),
              "adapter status canonical");
        if (adapter.vendor != "ASUS")
            CHECK(!adapter.controllable,
                  "non-ASUS adapter has no fake control");
    }
    CHECK(controllable == 1, "exactly one controllable adapter");
    CHECK(adapters[0].status == CanonicalStatus::Verified,
          "ASUS adapter VERIFIED for the exact controller");
    CHECK(adapters.back().status == CanonicalStatus::NotVerified,
          "Colorful NOT VERIFIED");

    // Protocol selection order; blind SMBus never selected.
    ProtocolEvidence evidence;
    evidence.knownIdentity = true;
    auto selection = selectProtocol(evidence);
    CHECK(selection.kind == ProtocolKind::DetectionOnly &&
              !selection.mayCommand,
          "known identity alone is detection only");
    evidence.sdkLicensed = true;
    selection = selectProtocol(evidence);
    CHECK(selection.kind == ProtocolKind::Sdk && selection.mayCommand,
          "licensed SDK fallback");
    evidence.smbusVerified = true;
    selection = selectProtocol(evidence);
    CHECK(selection.kind == ProtocolKind::Smbus,
          "verified SMBus beats SDK");
    evidence.usbHidVerified = true;
    selection = selectProtocol(evidence);
    CHECK(selection.kind == ProtocolKind::UsbHid,
          "verified USB HID preferred");
    ProtocolEvidence blind;
    blind.knownIdentity = true;  // SMBus present but unverified
    CHECK(selectProtocol(blind).kind == ProtocolKind::DetectionOnly,
          "no blind SMBus writes");

    // Safety manager.
    SafetyInput input;
    input.status = CanonicalStatus::Compatible;
    input.ownershipKnown = true;
    auto decision = safetyDecision(input);
    CHECK(decision.safeMode && decision.readOnly &&
              !decision.mayCommand && !decision.terminateVendorApp,
          "COMPATIBLE is READ-ONLY / SAFE MODE");
    input.status = CanonicalStatus::Verified;
    input.conflictDetected = true;
    decision = safetyDecision(input);
    CHECK(decision.safeMode && !decision.terminateVendorApp,
          "conflict is SAFE MODE, vendor app never terminated");
    input.conflictDetected = false;
    input.ownershipKnown = false;
    decision = safetyDecision(input);
    CHECK(decision.safeMode && !decision.mayCommand,
          "unknown ownership is SAFE MODE");
    input.ownershipKnown = true;
    input.vendorAppRunning = true;
    decision = safetyDecision(input);
    CHECK(decision.mayCommand && decision.rollbackAvailable &&
              decision.simultaneousWritesPrevented &&
              !decision.terminateVendorApp,
          "verified + ownership known may command with rollback");

    // Lighting catalogue + renderers for the new effects.
    std::set<std::string> effectNames;
    for (const auto& effect : lightingEngineEffects())
        effectNames.insert(effect.name);
    for (const char* name :
         {"wave", "comet", "gradient", "color-cycle", "per-led",
          "custom"})
        CHECK(effectNames.count(name), "lighting catalogue effect");
    StreamChannel channel;
    channel.key = "argb1";
    channel.ledCount = 60;
    channel.colour = {160, 32, 240};
    EffectSettings settings;
    settings.customStops = {{255, 0, 0}, {0, 87, 255}};
    for (const char* name : {"comet", "gradient", "color-cycle",
                             "per-led"}) {
        settings.effect = name;
        CHECK(effectStreams(settings), "new effect streams");
        auto frame = renderStreamFrame(settings, channel, 0.25);
        CHECK(frame.size() == 60, "new effect renders a frame");
    }
    settings.effect = "per-led";
    CHECK(!effectIsAnimated("per-led"), "per-led has no fake speed");
    auto perLedA = renderStreamFrame(settings, channel, 0.0);
    auto perLedB = renderStreamFrame(settings, channel, 0.5);
    auto framesEqual = [](const std::vector<RgbColor>& a,
                          const std::vector<RgbColor>& b) {
        if (a.size() != b.size()) return false;
        for (size_t i = 0; i < a.size(); ++i)
            if (a[i].r != b[i].r || a[i].g != b[i].g || a[i].b != b[i].b)
                return false;
        return true;
    };
    CHECK(framesEqual(perLedA, perLedB),
          "per-led frame is static per LED");
    settings.effect = "comet";
    auto cometA = renderStreamFrame(settings, channel, 0.0);
    auto cometB = renderStreamFrame(settings, channel, 0.5);
    CHECK(!framesEqual(cometA, cometB), "comet moves with phase");
    settings.effect = "gradient";
    CHECK(effectUsesGradient("gradient") &&
              effectUsesGradient("per-led"),
          "gradient/per-led use stops");

    // Roadmap P1-P10, canonical statuses.
    const auto& roadmap = universalRoadmap();
    CHECK(roadmap.size() == 10, "roadmap P1-P10");
    for (size_t i = 0; i < roadmap.size(); ++i) {
        CHECK(roadmap[i].id == "P" + std::to_string(i + 1),
              "roadmap phase id");
        CHECK(isCanonicalStatusLabel(toString(roadmap[i].status)),
              "roadmap status canonical");
    }

    // GPU: EVGA GTX 960 detection truth, no fake control.
    {
        auto gpu = classifyGpu(
            "NVIDIA GeForce GTX 960",
            "PCI\\VEN_10DE&DEV_1401&SUBSYS_29643842");
        CHECK(gpu.vendor == "EVGA", "GPU EVGA from subsystem vendor");
        CHECK(gpu.model == "GeForce GTX 960", "GPU model extracted");
        CHECK(gpu.status == "DETECTED ONLY", "GPU DETECTED ONLY");
        CHECK(!gpu.controllable && !gpu.rgbVerified,
              "GPU no fake RGB control");
        CHECK(gpu.note.find("no addressable RGB") !=
                  std::string::npos,
              "GTX 960 RGB truth in note");
        auto named = classifyGpu("EVGA GeForce GTX 960", "");
        CHECK(named.vendor == "EVGA" &&
                  named.model == "GeForce GTX 960",
              "GPU EVGA from name");
        auto other = classifyGpu("AMD Radeon RX 7800 XT",
                                 "PCI\\VEN_1002&DEV_747E");
        CHECK(other.vendor == "AMD" &&
                  other.status == "DETECTED ONLY" &&
                  !other.controllable,
              "other GPU also DETECTED ONLY");
    }

    std::printf("universal checks: %d, failures: %d\n", checks,
                failures);
    return failures == 0 ? 0 : 1;
}
