// N/RGB v0.14.0 ecosystem tests: sync/effects/designer/intelligence/
// conflict/profile presets. Software behaviour only; no hardware write.
#include "urgb/ecosystem.hpp"
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
using namespace urgb;
static int checks = 0, fails = 0;
#define CHECK(c) do { ++checks; if(!(c)) { ++fails; std::printf("FAIL %d: %s\n", __LINE__, #c); } } while(0)

static EcoDevice dev(const char* id, const char* cat, EcoStatus st) {
    EcoDevice d; d.id = id; d.manufacturer = "ASUS"; d.model = "TUF"; d.category = cat;
    d.status = st; d.present = true; d.owner = "us";
    d.effects = {"Static","Rainbow","Breathing","Wave","Gradient"};
    d.brightness = true; d.speed = true; d.ledCount = 60; return d;
}
int main() {
    CHECK(std::string(toString(EcoStatus::Verified)) == "VERIFIED");
    CHECK(ecoStatusFrom(CompatibilityStatus::DetectedOnly, true, false) == EcoStatus::DetectedOnly);
    CHECK(ecoStatusFrom(CompatibilityStatus::FullySupported, false, false) == EcoStatus::NotConnected);
    CHECK(ecoStatusFrom(CompatibilityStatus::FullySupported, true, true) == EcoStatus::Conflict);

    CHECK(ecoEffects().size() == 11);
    for (auto n : {"Static","Rainbow","Breathing","Color Cycle","Wave","Pulse",
                   "Spectrum","Gradient","Color Transition","Comet","Custom"})
        CHECK(findEcoEffect(n) != nullptr);
    CHECK(findEcoEffect("Nope") == nullptr);

    auto mobo = dev("mobo","motherboard",EcoStatus::Verified);
    auto argb = dev("argb1","argb",EcoStatus::Verified);
    auto ram = dev("ram1","ram",EcoStatus::DetectedOnly);
    ram.manufacturer = "G.SKILL";
    auto corsair = dev("ram2","ram",EcoStatus::Compatible);
    corsair.manufacturer = "CORSAIR"; corsair.dependency = "CORSAIR vendor peripheral lighting service";
    auto kb = dev("kb","peripheral",EcoStatus::Unsupported);
    CHECK(ecoMayWrite(mobo)); CHECK(!ecoMayWrite(ram)); CHECK(!ecoMayWrite(kb));
    // COMPATIBLE is identified-not-verified: never planned a write,
    // matching mayReceiveCommands(). The verified controller's
    // legacy PartiallySupported spelling maps to VERIFIED.
    CHECK(!ecoMayWrite(corsair));
    CHECK(ecoStatusFrom(CompatibilityStatus::PartiallySupported, true, false) == EcoStatus::Verified);
    CHECK(ecoStatusFrom(CompatibilityStatus::Compatible, true, false) == EcoStatus::Compatible);
    auto vendorOwned = mobo; vendorOwned.owner = "vendor"; CHECK(!ecoMayWrite(vendorOwned));

    CHECK(mapEffectForDevice(mobo, "Rainbow") == "Rainbow");
    CHECK(mapEffectForDevice(mobo, "Spectrum") == "Rainbow"); // approximation disclosed by plan
    CHECK(mapEffectForDevice(mobo, "Comet").empty());
    CHECK(mapEffectForDevice(mobo, "Nope").empty());

    SyncEngine sync; sync.setDevices({mobo, argb, ram, corsair, kb});
    auto presets = sync.presetGroups();
    CHECK(presets.size() == 3);
    std::string err;
    CHECK(sync.addGroup({"Mine", {"mobo","argb1"}}, err));
    CHECK(!sync.addGroup({"Mine", {"mobo"}}, err));
    CHECK(!sync.addGroup({"Bad", {"ghost"}}, err));
    CHECK(sync.removeGroup("Mine")); CHECK(!sync.removeGroup("Mine"));

    SyncSettings s; s.effect = "Rainbow";
    auto plan = sync.plan("All Supported Devices", s);
    CHECK(plan.entries.size() == 2);  // COMPATIBLE corsair excluded
    for (auto& e : plan.entries) CHECK(e.willWrite);
    // Global sync: unsupported/detected isolated, never written, never "synchronized".
    sync.setGlobalSync(true);
    auto g = sync.plan("", s);
    CHECK(g.entries.size() == 5);
    for (auto& e : g.entries) {
        if (e.deviceId == "ram1" || e.deviceId == "kb") {
            CHECK(!e.willWrite); CHECK(e.note.find("not synchronized") != std::string::npos);
        }
    }
    // Approximation disclosed.
    s.effect = "Spectrum";
    auto ap = sync.plan("", s, {"mobo"});
    CHECK(ap.entries[0].willWrite && ap.entries[0].approximated);
    // Unsupported effect isolated, others unaffected.
    s.effect = "Comet";
    auto iso = sync.plan("", s, {"mobo","argb1"});
    CHECK(!iso.entries[0].willWrite && !iso.entries[1].willWrite);
    // Pause/resume.
    sync.pause(); s.effect = "Rainbow";
    auto pp = sync.plan("", s, {"mobo"});
    CHECK(pp.paused && !pp.entries[0].willWrite);
    sync.resume();
    CHECK(sync.plan("", s, {"mobo"}).entries[0].willWrite);
    // Unknown group.
    CHECK(sync.plan("Nope", s).entries.empty());
    // Phase/latency/LED mapping.
    auto slow = mobo; slow.latencyMs = 100;
    CHECK(SyncEngine::devicePhase(s, slow, 0) != SyncEngine::devicePhase(s, mobo, 0));
    CHECK(SyncEngine::ledIndexAt(0.0, 60) == 0);
    CHECK(SyncEngine::ledIndexAt(1.0, 60) == 59);
    CHECK(SyncEngine::ledIndexAt(0.5, 0) == -1);
    CHECK(SyncEngine::ledIndexAt(2.0, 10) == 9);

    // Custom designer.
    CustomEffect ce; ce.name = "Sunset";
    ce.stops = {{0.0,{255,0,0}}, {0.5,{255,128,0}}, {1.0,{0,0,255}}};
    CHECK(validateCustomEffect(ce, err));
    auto bad = ce; bad.stops = {{0.0,{1,2,3}}}; CHECK(!validateCustomEffect(bad, err));
    bad = ce; bad.speed = 101; CHECK(!validateCustomEffect(bad, err));
    CHECK(gradientAt(ce, 0.0).r == 255);
    CHECK(gradientAt(ce, 1.0).b == 255);
    auto preview = customPreview(ce, 8);
    CHECK(preview.size() == 8);
    CHECK(customPreview(ce, 0).empty());
    auto dir = std::filesystem::temp_directory_path() / "nrgb-eco-test";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    CustomEffectStore store(dir / "custom.json");
    CHECK(store.load(err));
    CHECK(store.add(ce, err)); CHECK(!store.add(ce, err));
    CHECK(store.duplicate("Sunset", "Sunset 2", err));
    CHECK(store.rename("Sunset 2", "Dawn", err));
    CHECK(!store.rename("Dawn", "Sunset", err));
    CHECK(store.save(err));
    CustomEffectStore store2(dir / "custom.json");
    CHECK(store2.load(err)); CHECK(store2.all().size() == 2);
    CHECK(store2.all()[0].stops.size() == 3);
    CHECK(store2.remove("Dawn")); CHECK(!store2.remove("Dawn"));

    // Conflict manager.
    CHECK(summarizeConflict(mobo, true).state == "Ready");
    CHECK(summarizeConflict(corsair, false).state.find("SDK unavailable") != std::string::npos);
    CHECK(summarizeConflict(vendorOwned, true).recovery.find("never closes") != std::string::npos);
    auto gone = mobo; gone.present = false;
    CHECK(summarizeConflict(gone, true).state == "NOT CONNECTED");
    CHECK(summarizeConflict(ram, true).recovery.find("no commands") != std::string::npos);

    // Profile presets.
    auto profiles = ecoProfilePresets();
    CHECK(profiles.size() == 4);
    for (auto& p : profiles) CHECK(validateEcoProfile(p, err));
    auto badp = profiles[0]; badp.sync.effect = "Nope";
    CHECK(!validateEcoProfile(badp, err));

    // UI sections.
    auto sections = ecoUiSections(sync.devices(), sync);
    CHECK(sections.size() == 4);
    CHECK(sections[0].title == "Dashboard");
    CHECK(sections[1].title == "Lighting Studio");
    CHECK(sections[2].title == "Sync Center");
    CHECK(sections[3].title == "Compatibility Center");
    bool asusLine = false;
    for (auto& l : sections[3].lines) if (l.find("ASUS motherboards only") != std::string::npos) asusLine = true;
    CHECK(asusLine);

    // Numeric robustness + duplicate handling (professional pass).
    {
        const double nan = std::numeric_limits<double>::quiet_NaN();
        SyncSettings ns; ns.phase = nan;
        CHECK(SyncEngine::devicePhase(ns, mobo, 1000) >= 0.0);
        CHECK(SyncEngine::ledIndexAt(nan, 60) == -1);
        auto nanStop = ce; nanStop.stops[0].position = nan;
        CHECK(!validateCustomEffect(nanStop, err));
        CHECK(gradientAt(nanStop, nan).r == 255);
        CHECK(customPreview(ce, 100000).empty());
        CHECK(customPreview(ce, 60, nan).size() == 60);
        // Duplicate ids plan once.
        s.effect = "Rainbow";
        auto dup = sync.plan("", s, {"mobo", "mobo", "argb1"});
        CHECK(dup.entries.size() == 2);
        CHECK(dup.summary.find("2 of 2") == 0);
        // Corrupt custom-effect file: huge percent is a clean
        // error (no UB cast), duplicates refused.
        auto dir2 = std::filesystem::temp_directory_path() / "nrgb-eco-test2";
        std::filesystem::remove_all(dir2);
        std::filesystem::create_directories(dir2);
        {
            std::ofstream out(dir2 / "custom.json");
            out << R"({"customEffects":[{"name":"X","speed":1e20,"brightness":50,)"
                   R"("stops":[{"position":0,"color":"#FF0000"},)"
                   R"({"position":1,"color":"#0000FF"}]}]})";
        }
        CustomEffectStore badStore(dir2 / "custom.json");
        CHECK(!badStore.load(err));
        {
            std::ofstream out(dir2 / "custom.json");
            out << R"({"customEffects":[)"
                   R"({"name":"X","stops":[{"position":0,"color":"#FF0000"},{"position":1,"color":"#0000FF"}]},)"
                   R"({"name":"X","stops":[{"position":0,"color":"#FF0000"},{"position":1,"color":"#0000FF"}]}]})";
        }
        CHECK(!badStore.load(err));
        std::filesystem::remove_all(dir2);
    }

    std::printf("ecosystem: %d checks, %d fails\n", checks, fails);
    return fails ? 1 : 0;
}
