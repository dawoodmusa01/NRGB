// N/RGB v0.13.0 RGB RAM tests. Detection/classification/gate logic
// only: the SMBIOS table here is synthetic (simulated), the apply
// transport is fake (simulated), and no hardware is touched. Physical
// RAM verification remains pending and nothing may claim VERIFIED.
#include "urgb/ram_backend.hpp"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace urgb;
static int checks = 0, failures = 0;
#define CHECK(cond, msg)                                       \
    do {                                                       \
        ++checks;                                              \
        if (!(cond)) {                                         \
            ++failures;                                        \
            std::printf("FAIL: %s\n", msg);                    \
        }                                                      \
    } while (0)

static void appendType17(std::vector<uint8_t>& t, uint16_t handle,
                         uint16_t sizeMb, const std::string& locator,
                         const std::string& maker, const std::string& part) {
    const size_t start = t.size();
    t.resize(start + 0x1B, 0);
    t[start] = 17;
    t[start + 1] = 0x1B;
    t[start + 2] = static_cast<uint8_t>(handle & 0xFF);
    t[start + 3] = static_cast<uint8_t>(handle >> 8);
    t[start + 0x0C] = static_cast<uint8_t>(sizeMb & 0xFF);
    t[start + 0x0D] = static_cast<uint8_t>(sizeMb >> 8);
    t[start + 0x10] = 1;  // locator string index
    t[start + 0x17] = 2;  // manufacturer
    t[start + 0x1A] = 3;  // part number
    for (const std::string& s : {locator, maker, part}) {
        t.insert(t.end(), s.begin(), s.end());
        t.push_back(0);
    }
    t.push_back(0);
}

int main() {
    // Backend catalogue: all nine named brands + extensible Other.
    CHECK(ramBackends().size() == 10, "10 RAM backends");
    for (RamBrand b : {RamBrand::GSkill, RamBrand::Corsair,
                       RamBrand::Kingston, RamBrand::Adata,
                       RamBrand::TeamGroup, RamBrand::Crucial, RamBrand::Geil,
                       RamBrand::Patriot, RamBrand::Klevv, RamBrand::Other}) {
        CHECK(ramBackendFor(b) != nullptr, "backend exists per brand");
    }
    // Honesty: nothing VERIFIED without a physical test.
    for (const auto& b : ramBackends())
        CHECK(b.status != RamStatus::Verified, "no brand VERIFIED yet");
    CHECK(ramBackendFor(RamBrand::Corsair)->status == RamStatus::Compatible,
          "Corsair COMPATIBLE via vendor peripheral lighting SDK path");
    CHECK(ramBackendFor(RamBrand::GSkill)->status ==
              RamStatus::DetectedOnly,
          "G.SKILL DETECTED ONLY");
    CHECK(ramBackendFor(RamBrand::Crucial)->status ==
              RamStatus::Unsupported,
          "Crucial UNSUPPORTED");
    CHECK(ramBackendFor(RamBrand::Klevv)->status == RamStatus::Unsupported,
          "KLEVV UNSUPPORTED");

    // Classification from firmware strings.
    auto gskill = classifyRamModule("DIMM 1", "G.Skill Intl",
                                    "F5-6000J3636F16GX2-TZ5NR", 16384);
    CHECK(gskill.brand == RamBrand::GSkill, "G.Skill brand");
    CHECK(gskill.rgbCapable, "Trident Z5 Neo RGB identified");
    CHECK(gskill.status == RamStatus::DetectedOnly, "G.Skill status");
    auto corsair = classifyRamModule("DIMM 1", "Corsair",
                                     "CMH32GX5M2B6000C30", 16384);
    CHECK(corsair.brand == RamBrand::Corsair && corsair.rgbCapable,
          "Corsair Vengeance RGB identified");
    CHECK(corsair.status == RamStatus::Compatible, "Corsair status");
    auto plain = classifyRamModule("DIMM 1", "Kingston", "KVR32N22S8/16",
                                   16384);
    CHECK(!plain.rgbCapable, "plain module not assumed RGB");
    CHECK(plain.status == RamStatus::Unsupported, "plain module status");
    auto unknown = classifyRamModule("DIMM 1", "", "", 8192);
    CHECK(unknown.brand == RamBrand::Unknown && !unknown.rgbCapable,
          "unknown RAM never compatible");
    auto kingston = classifyRamModule("DIMM 2", "Kingston",
                                      "KF560C36BBEAK2-32 RGB", 16384);
    CHECK(kingston.brand == RamBrand::Kingston && kingston.rgbCapable,
          "Kingston FURY RGB identified");

    // Simulated SMBIOS table: 2 populated DIMMs + 1 empty slot.
    std::vector<uint8_t> table;
    appendType17(table, 0x1100, 16384, "DIMM 1", "G.Skill Intl",
                 "F5-6000J3636F16GX2-TZ5NR");
    appendType17(table, 0x1101, 16384, "DIMM 2", "G.Skill Intl",
                 "F5-6000J3636F16GX2-TZ5NR");
    appendType17(table, 0x1102, 0, "DIMM 3", "", "");
    table.insert(table.end(), {127, 4, 0, 0, 0, 0});
    auto modules = parseSmbiosMemoryDevices(table.data(), table.size());
    CHECK(modules.size() == 2, "empty slot skipped, 2 DIMMs detected");
    if (modules.size() == 2) {
        CHECK(modules[0].capacityMb == 16384, "capacity parsed");
        CHECK(modules[0].locator == "DIMM 1", "locator parsed");
        CHECK(modules[1].brand == RamBrand::GSkill, "second DIMM brand");
    }
    // Malformed input never crashes / invents.
    CHECK(parseSmbiosMemoryDevices(nullptr, 0).empty(), "null table safe");
    const uint8_t junk[] = {17, 0xFF, 1, 2, 3};
    CHECK(parseSmbiosMemoryDevices(junk, sizeof(junk)).empty(),
          "truncated structure safe");

    // Apply gate: physical always refused today, simulated labelled.
    RamApplyRequest req;
    req.module = gskill;
    req.settings.effect = "static";
    auto refused = applyRamLighting(req);
    CHECK(!refused.accepted && !refused.simulated,
          "physical RAM apply refused (no verified path)");
    CHECK(refused.reason.find("DETECTED ONLY") != std::string::npos,
          "refusal explains status");
    req.simulated = true;
    auto sim = applyRamLighting(req);
    CHECK(sim.accepted && sim.simulated, "simulated apply labelled");
    CHECK(sim.reason.find("SIMULATED") != std::string::npos,
          "simulated wording explicit");
    req.settings.effect = "meteor";  // not a verified RAM capability
    CHECK(!applyRamLighting(req).accepted,
          "unverified effect refused even simulated");
    req.module = plain;
    req.settings.effect = "static";
    CHECK(!applyRamLighting(req).accepted, "non-RGB module refused");

    // Conflict + compatibility reporting.
    CHECK(!ramConflictAppNames(RamBrand::Corsair).empty(),
          "vendor peripheral lighting service conflict named");
    auto rows = ramCompatibilityRows();
    CHECK(rows.size() == ramBackends().size(), "compatibility rows complete");
    for (const auto& r : rows)
        CHECK(r.status != "VERIFIED", "no VERIFIED row without test");

    std::printf("ram tests: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
