// Neuro Engine SDK tests: apni API, har brand ka module, capture
// workbench, promotion gate. Mock/synthetic captures hain — ye
// software ka saboot hai, hardware ka nahi. Synthetic packet yahan
// test ke liye banaya gaya hai, kisi device ka asal packet nahi.
#include "urgb/neuro_sdk.hpp"
#include "urgb/device_catalogue.hpp"
#include "urgb/motherboard_drivers.hpp"
#include "urgb/modules/ram/ram_drivers.hpp"
#include "urgb/modules/peripherals/modules.hpp"
#include "urgb/modules/smartlights/modules.hpp"

#include <cstdio>
#include <set>
#include <string>
#include <vector>

using namespace urgb;
namespace neuro = urgb::neuro;
static int checks = 0, failures = 0;
#define CHECK(cond, msg)                                       \
    do {                                                       \
        ++checks;                                              \
        if (!(cond)) {                                         \
            ++failures;                                        \
            std::printf("FAIL: %s\n", msg);                    \
        }                                                      \
    } while (0)

namespace {

// Synthetic device packet: [0xA5, zone=2, G, R, B, checksum-sum]
std::vector<uint8_t> syntheticPacket(RgbColor c) {
    std::vector<uint8_t> p = {0xA5, 0x02, c.g, c.r, c.b, 0};
    uint32_t sum = 0;
    for (size_t i = 0; i + 1 < p.size(); ++i) sum += p[i];
    p.back() = static_cast<uint8_t>(sum & 0xFF);
    return p;
}

neuro::CaptureSample sample(const char* label, RgbColor c) {
    neuro::CaptureSample s;
    s.label = label;
    s.hasColour = true;
    s.requested = c;
    s.bytes = syntheticPacket(c);
    return s;
}

}  // namespace

int main() {
    // --- Registry: har brand ka apna module ---
    const auto& modules = neuro::neuroDriverModules();
    CHECK(modules.size() >= 78, "registry mein merged modules samet 78+");
    CHECK(neuro::findNeuroModule("mb-msi") != nullptr, "MSI motherboard module merged");
    CHECK(neuro::findNeuroModule("mb-gigabyte") != nullptr, "Gigabyte module merged");
    CHECK(neuro::findNeuroModule("mb-asrock") != nullptr, "ASRock module merged");
    CHECK(neuro::findNeuroModule("ram-kingston-fury") != nullptr, "RAM module merged");
    CHECK(neuro::findNeuroModule("smart-hue") != nullptr, "Hue module merged");
    CHECK(neuro::findNeuroModule("peri-glorious") != nullptr, "Glorious module merged");
    CHECK(catalogue::totalModules() == 196 && catalogue::totalSignatures() == 2160,
          "catalogue 196 modules / 2160 signatures");
    CHECK(motherboard::families().size() == 5, "paanch motherboard families");
    const auto* msi = motherboard::findFamily("msi-board");
    CHECK(msi && motherboard::applyGate(*msi, true, true).ok,
          "MSI EXPERIMENTAL gate owner ke saath khulta hai");
    CHECK(msi && !motherboard::applyGate(*msi, true, false).ok,
          "MSI owner baghair gate band");
    CHECK(msi && !motherboard::applyGate(*msi, false, true).ok,
          "MSI template baghair gate band");
    const auto* asusFam = motherboard::findFamily("asus-board-lighting");
    CHECK(asusFam && motherboard::applyGate(*asusFam, true, true).ok, "verified ASUS gate khula");
    CHECK(asusFam && !motherboard::applyGate(*asusFam, false, true).ok, "template baghair gate band");
    const auto frame = motherboard::encodeFrame({{255, 255, 0}}, 100);
    CHECK(frame.size() == 3 && frame[0] == 255 && frame[1] == 255 && frame[2] == 0,
          "motherboard encoder pure yellow exact");
    std::set<std::string> ids;
    for (const auto& m : modules) {
        CHECK(!m.familyId.empty() && !m.displayName.empty(),
              "module ki pehchan khaali nahi");
        CHECK(ids.insert(m.familyId).second, "familyId dohra nahi");
        CHECK(!m.mechanism.empty(), "mechanism study likhi hai");
        CHECK(!m.nextStep.empty(), "agla qadam likha hai");
        if (m.state == neuro::OwnDriverState::BlockedDangerous)
            CHECK(!m.danger.empty(), "blocked module ki wajah likhi hai");
        if (m.controllableToday)
            CHECK(m.state == neuro::OwnDriverState::VerifiedOwn,
                  "controllable sirf verified own driver");
    }
    const auto summary = neuro::neuroSdkSummary();
    CHECK(summary.total == static_cast<int>(modules.size()), "summary total");
    CHECK(summary.verifiedOwn >= 1, "ASUS verified own driver hai");
    CHECK(summary.controllableToday == summary.verifiedOwn,
          "controllable = verified own hi");
    CHECK(summary.captureReady >= 15, "capture-ready modules kasrat se");
    CHECK(summary.blockedDangerous >= 8, "RAM/GPU blocked wajah ke saath");

    const auto* asus = neuro::findNeuroModule("asus-board-lighting-verified");
    CHECK(asus && asus->controllableToday, "ASUS 19AF controllable");
    CHECK(asus && !asus->vendorAppRequired, "ASUS ko vendor app nahi chahiye");
    const auto* razer = neuro::findNeuroModule("razer-rest");
    CHECK(razer && razer->state == neuro::OwnDriverState::OfficialSdkClient,
          "Razer official SDK client");
    CHECK(razer && razer->vendorAppRequired, "Peripheral Lighting Service lazmi, saaf likha");
    CHECK(razer && !razer->controllableToday, "Razer verified dawa nahi");
    const auto* corsairRam = neuro::findNeuroModule("corsair-ram");
    CHECK(corsairRam && corsairRam->risk == neuro::RiskClass::Critical,
          "Corsair RAM critical risk");
    CHECK(corsairRam && !corsairRam->danger.empty(), "RAM khatra likha hai");
    const auto* gskill = neuro::findNeuroModule("gskill-ram");
    CHECK(gskill && gskill->state == neuro::OwnDriverState::BlockedDangerous,
          "G.SKILL RAM SMBus blocked");
    for (const char* id : {"msi-board", "gigabyte-board",
                           "asrock-board", "colorful-board",
                           "logitech-g", "steelseries-gg", "hyperx-lighting",
                           "hp-omen", "nzxt-cooling", "lian-li-fan-lighting",
                           "keychron-qmk", "bloody-a4tech", "glorious-core",
                           "redragon", "gpu-lighting", "kingston-ram",
                           "adata-ram", "teamgroup-ram"}) {
        CHECK(neuro::findNeuroModule(id) != nullptr, "brand module maujood hai");
    }
    CHECK(neuro::findNeuroModule("koi-aisa-brand-nahi") == nullptr,
          "na-maloom brand ka module nahi banta");

    // --- Apni API: rang, order, frame ---
    CHECK(neuro::scaleBrightness({255, 128, 0}, 100).r == 255,
          "brightness 100 rang waisa hi");
    CHECK(neuro::scaleBrightness({255, 128, 0}, 0).g == 0,
          "brightness 0 band");
    CHECK(neuro::scaleBrightness({200, 100, 50}, 50).r == 100,
          "brightness 50 aadha");
    const auto packed = neuro::packFrame({{1, 2, 3}}, neuro::ColourOrder::Grb);
    CHECK(packed.size() == 3 && packed[0] == 2 && packed[1] == 1 &&
              packed[2] == 3,
          "GRB order sahi pack hota hai");
    const auto staticFrame =
        neuro::renderFrame("static", 4, {255, 0, 0}, {}, 0.0, 100);
    CHECK(staticFrame.size() == 4 && staticFrame[3].r == 255,
          "static frame poora laal");
    const auto offFrame = neuro::renderFrame("off", 4, {255, 0, 0}, {}, 0.0, 100);
    CHECK(offFrame.size() == 4 && offFrame[0].r == 0, "off frame band");
    const auto rainbow =
        neuro::renderFrame("rainbow", 6, {0, 0, 0}, {}, 0.0, 100);
    CHECK(rainbow.size() == 6 && rainbow[0].r == 255 && rainbow[0].g == 0,
          "rainbow pehla rang laal");
    CHECK(rainbow[3].r != rainbow[0].r || rainbow[3].g != rainbow[0].g,
          "rainbow aage badalta hai");
    const auto gradient = neuro::renderFrame(
        "gradient", 3, {0, 0, 0}, {{255, 0, 0}, {0, 0, 255}}, 0.0, 100);
    CHECK(gradient.size() == 3 && gradient[0].r == 255 &&
              gradient[2].b == 255 && gradient[1].r > 0 && gradient[1].b > 0,
          "gradient dono kinare aur darmiyan");
    CHECK(neuro::renderFrame("gradient", 3, {0, 0, 0}, {{255, 0, 0}}, 0.0, 100)
              .empty(),
          "ek stop gradient refuse");
    CHECK(neuro::renderFrame("koi-effect-nahi", 4, {1, 2, 3}, {}, 0.0, 100)
              .empty(),
          "na-maloom effect fake frame nahi");
    CHECK(neuro::renderFrame("static", 0, {1, 2, 3}, {}, 0.0, 100).empty(),
          "zero LED khaali frame");
    const auto breathing0 =
        neuro::renderFrame("breathing", 2, {255, 255, 255}, {}, 0.0, 100);
    const auto breathingMid =
        neuro::renderFrame("breathing", 2, {255, 255, 255}, {}, 0.5, 100);
    CHECK(breathing0[0].r < breathingMid[0].r, "breathing upar neeche hota hai");
    const auto dimmed =
        neuro::renderFrame("static", 2, {255, 255, 255}, {}, 0.0, 10);
    CHECK(dimmed[0].r < 40, "dimmed static halka hota hai");

    // --- Workbench: capture tajziya ---
    std::vector<neuro::CaptureSample> samples = {
        sample("off", {0, 0, 0}), sample("red", {255, 0, 0}),
        sample("green", {0, 255, 0}), sample("blue", {0, 0, 255}),
        sample("purple", {128, 0, 255})};
    const auto analysis = neuro::analyzeCaptures(samples);
    CHECK(analysis.ok, "synthetic capture tajziya ok");
    CHECK(analysis.packetLength == 6, "packet lambai sahi");
    CHECK(analysis.roles[0] == neuro::ByteRole::Constant, "header constant");
    CHECK(analysis.roles[1] == neuro::ByteRole::Constant, "zone constant");
    CHECK(analysis.roles[2] == neuro::ByteRole::ColourGreen, "G offset pehchana");
    CHECK(analysis.roles[3] == neuro::ByteRole::ColourRed, "R offset pehchana");
    CHECK(analysis.roles[4] == neuro::ByteRole::ColourBlue, "B offset pehchana");
    CHECK(analysis.roles[5] == neuro::ByteRole::ChecksumSum,
          "checksum-sum pehchana");
    CHECK(analysis.colourOrder == "GRB", "colour order GRB nikla");
    CHECK(analysis.unknownChangingBytes == 0, "unknown byte koi nahi");
    CHECK(analysis.warnings.empty(), "poora capture set, warning nahi");

    const auto tmpl = neuro::buildTemplate(analysis, samples[1]);
    CHECK(tmpl.valid, "template banta hai");
    const auto rendered = tmpl.render({10, 20, 30});
    CHECK(rendered == syntheticPacket({10, 20, 30}),
          "template render asal packet jaisa (checksum samet)");
    CHECK(tmpl.render({0, 0, 0}) == syntheticPacket({0, 0, 0}),
          "template off render sahi");

    // Adhoora capture set refuse hota hai, andaza nahi.
    CHECK(!neuro::analyzeCaptures({sample("red", {255, 0, 0}),
                                   sample("green", {0, 255, 0})})
               .ok,
          "2 samples refuse");
    auto mismatched = samples;
    mismatched[2].bytes.push_back(0x00);
    CHECK(!neuro::analyzeCaptures(mismatched).ok, "lambai mismatch refuse");
    std::vector<neuro::CaptureSample> oneColour = {
        sample("red", {255, 0, 0}), sample("red2", {255, 0, 0}),
        sample("red3", {255, 0, 0})};
    CHECK(!neuro::analyzeCaptures(oneColour).ok, "ek hi rang refuse");

    // Unknown badalti byte: template nahi banta.
    auto noisy = samples;
    noisy[0].bytes[1] = 0x10;
    noisy[1].bytes[1] = 0x77;
    noisy[2].bytes[1] = 0x03;
    noisy[3].bytes[1] = 0x99;
    noisy[4].bytes[1] = 0x42;
    // checksum bhi tod do taake woh bhi unknown rahe
    for (auto& s : noisy) s.bytes[5] = 0x00;
    noisy[1].bytes[5] = 0x55;
    const auto noisyAnalysis = neuro::analyzeCaptures(noisy);
    CHECK(noisyAnalysis.ok && noisyAnalysis.unknownChangingBytes > 0,
          "unknown byte pehchani jati hai");
    CHECK(!neuro::buildTemplate(noisyAnalysis, noisy[0]).valid,
          "unknown byte par template mana hai");

    // Counter byte pehchan.
    std::vector<neuro::CaptureSample> counterSamples;
    const RgbColor colours[4] = {{0, 0, 0}, {255, 0, 0}, {0, 255, 0}, {0, 0, 255}};
    for (int i = 0; i < 4; ++i) {
        neuro::CaptureSample s;
        s.hasColour = true;
        s.requested = colours[i];
        s.bytes = {0x01, static_cast<uint8_t>(i), colours[i].r, colours[i].g,
                   colours[i].b};
        counterSamples.push_back(s);
    }
    const auto counterAnalysis = neuro::analyzeCaptures(counterSamples);
    CHECK(counterAnalysis.ok &&
              counterAnalysis.roles[1] == neuro::ByteRole::Counter,
          "counter byte pehchani");
    CHECK(counterAnalysis.colourOrder == "RGB", "RGB order nikla");

    // --- Promotion gate ---
    neuro::PromotionEvidence none;
    const auto denied = neuro::evaluatePromotion(none);
    CHECK(!denied.controllable && denied.missing.size() == 7,
          "saboot na ho to gate band, 7 cheezein baaki");
    neuro::PromotionEvidence almost;
    almost.exactIdentity = true;
    almost.captureSetComplete = true;
    almost.templateValidated = true;
    almost.mockTestsPass = true;
    almost.restoreVerified = true;
    almost.volatileOnly = true;
    const auto stillDenied = neuro::evaluatePromotion(almost);
    CHECK(!stillDenied.controllable && stillDenied.missing.size() == 1,
          "physical test ke baghair controllable nahi");
    almost.physicalTestOwnerPresent = true;
    const auto allowed = neuro::evaluatePromotion(almost);
    CHECK(allowed.controllable && allowed.missing.empty(),
          "poora saboot ho to gate khulta hai");

    std::printf("neuro_sdk: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
