// N/RGB hardening tests (Dawood ki hidayat 2026-12-12):
// - Safety mein koi compromise nahi, code strong ho.
// - MSI Afterburner ke saath bilkul conflict na ho.
// - Kisi game ke saath conflict na ho (overlay/injection/hook nahi,
//   game mein CPU halka).
// - Har motherboard ki taraf kaam ho lekin jhooti claim kabhi na ho:
//   unknown motherboard par command kabhi nahi.
// - Low resources: frame generation naap kar dikhao, dawa mat karo.
#include "urgb/conflict.hpp"
#include "urgb/detection.hpp"
#include "urgb/device_database.hpp"
#include "urgb/effects_engine.hpp"
#include "urgb/game_guard.hpp"
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

using namespace urgb;
namespace fs = std::filesystem;
static int checks = 0, failures = 0;
#define CHECK(cond, msg)                                       \
    do {                                                       \
        ++checks;                                              \
        if (!(cond)) {                                         \
            ++failures;                                        \
            std::printf("FAIL: %s\n", msg);                    \
        }                                                      \
    } while (0)

struct MockTransport : IHidTransport {
    std::vector<HidDeviceInfo> devices;
    std::vector<HidDeviceInfo> enumerate() override { return devices; }
    std::unique_ptr<IHidSession> open(const HidDeviceInfo&,
                                      std::string& error) override {
        error = "mock: open nahi hota";
        return nullptr;
    }
};

static DeviceRecord motherboardRecord(CompatibilityStatus status) {
    DeviceRecord d;
    d.id = "test-board";
    d.manufacturer = "ASUS";
    d.model = "TUF GAMING B850M-E WIFI AURA LED Controller";
    d.category = "motherboard";
    d.connection = "usb-hid";
    d.vid = 0x0B05;
    d.pid = 0x19AF;
    d.effects = {"static", "rainbow"};
    d.driverVersion = "stage2-1";
    d.status = status;
    return d;
}

int main() {
    // --- MSI Afterburner: companion app, kabhi conflict nahi ---
    const auto* afterburner = findVendorAppByProcess("MSIAfterburner.exe");
    CHECK(afterburner && afterburner->name == "MSI Afterburner" &&
              !afterburner->controlsRgb,
          "Afterburner pehchana gaya, RGB nahi chalata");
    CHECK(isCompanionApp("MSIAfterburner") && isCompanionApp("rtss.exe") &&
              !isCompanionApp("MSI Center.exe") && !isCompanionApp("notepad"),
          "companion pehchan sirf Afterburner/RTSS par");
    {
        ConflictManager cm;
        ConflictObservation obs;
        obs.processOrService = "MSIAfterburner.exe";
        obs.deviceId = "motherboard-1";
        // Har qisam ke saboot par bhi Afterburner device ko read-only
        // nahi karega, kyunki woh RGB ki malik ho hi nahi sakti.
        for (auto ev : {OwnershipEvidence::VendorAppRunningOnly,
                        OwnershipEvidence::VerifiedVendorOwned,
                        OwnershipEvidence::ExclusiveAccessConflict,
                        OwnershipEvidence::UnknownOwnership}) {
            obs.evidence = ev;
            CHECK(cm.observe(obs) == ConflictVerdict::CompanionAppNotConflict &&
                      cm.mayWrite("motherboard-1") && !cm.hasConflict("motherboard-1"),
                  "Afterburner kisi saboot par bhi conflict nahi");
        }
        // Naam se observation aaye tab bhi yehi usool.
        obs.application = "MSI Afterburner";
        obs.processOrService = "";
        obs.evidence = OwnershipEvidence::VerifiedVendorOwned;
        CHECK(cm.observe(obs) == ConflictVerdict::CompanionAppNotConflict &&
                  cm.mayWrite("motherboard-1"),
              "Afterburner naam se bhi conflict nahi");
        // Asal conflict (MSI Center) maujood ho to Afterburner ki
        // observation usay saaf nahi karti — record waisa hi rehta hai.
        ConflictObservation real;
        real.application = "MSI Center";
        real.deviceId = "motherboard-1";
        real.evidence = OwnershipEvidence::VerifiedVendorOwned;
        CHECK(cm.observe(real) == ConflictVerdict::ConflictReadOnly,
              "asal MSI Center conflict read-only");
        obs.application = "";
        obs.processOrService = "RTSS.exe";
        CHECK(cm.observe(obs) == ConflictVerdict::CompanionAppNotConflict &&
                  cm.isReadOnly("motherboard-1"),
              "RTSS asal conflict ko saaf nahi karta");
    }

    // --- Har motherboard: verified hi supported, baaki no-command ---
    CHECK(assessMotherboard(motherboardRecord(
              CompatibilityStatus::PartiallySupported)) ==
              MotherboardCompat::VerifiedSupported,
          "verified motherboard supported");
    CHECK(assessMotherboard(motherboardRecord(
              CompatibilityStatus::UnknownHardware)) ==
              MotherboardCompat::UnknownNoCommands,
          "unknown motherboard: command kabhi nahi");
    CHECK(assessMotherboard(motherboardRecord(
              CompatibilityStatus::Unsupported)) ==
              MotherboardCompat::UnsupportedNoCommands,
          "unsupported motherboard: command kabhi nahi");
    CHECK(assessMotherboard(motherboardRecord(
              CompatibilityStatus::DetectedOnly)) ==
              MotherboardCompat::DetectedOnlyNoCommands,
          "detected-only motherboard: command kabhi nahi");
    {
        // Jhooti claim: supported likha hai lekin pehchan/driver nahi.
        DeviceRecord fake = motherboardRecord(CompatibilityStatus::FullySupported);
        fake.vid = 0;
        fake.pid = 0;
        std::string why;
        CHECK(!supportedClaimIsCredible(fake, why) && !why.empty(),
              "VID/PID baghair supported claim credible nahi");
        CHECK(assessMotherboard(fake) ==
                  MotherboardCompat::DetectedOnlyNoCommands,
              "jhooti claim wali board par command nahi");
        DeviceRecord noDriver =
            motherboardRecord(CompatibilityStatus::PartiallySupported);
        noDriver.driverVersion = "";
        CHECK(!supportedClaimIsCredible(noDriver, why),
              "driver baghair supported claim credible nahi");
        DeviceRecord noEffects =
            motherboardRecord(CompatibilityStatus::PartiallySupported);
        noEffects.effects.clear();
        CHECK(!supportedClaimIsCredible(noEffects, why),
              "effects baghair supported claim credible nahi");
    }
    {
        // Database file se jhooti claim load par downgrade ho jati hai.
        fs::path dir = fs::temp_directory_path() / "nrgb-hardening-test";
        fs::create_directories(dir);
        fs::path dbFile = dir / "db.json";
        {
            std::ofstream out(dbFile);
            out << R"({"devices":[{"id":"fake-board","manufacturer":"X",)"
                   R"("model":"Y","category":"motherboard","connection":"usb-hid",)"
                   R"("vid":"0x0000","pid":"0x0000","status":"FULLY SUPPORTED"}]})";
        }
        DeviceDatabase db;
        std::string err;
        CHECK(db.load(dbFile, err) && db.devices().size() == 1 &&
                  !mayReceiveCommands(db.devices()[0].status),
              "jhooti supported claim load par downgrade, command band");
        {
            std::ofstream out(dbFile);
            out << R"({"devices":[{"id":"a","status":"DETECTED ONLY"},)"
                   R"({"id":"a","status":"DETECTED ONLY"}]})";
        }
        CHECK(!db.load(dbFile, err), "duplicate record id load refuse");
        fs::remove_all(dir);
    }
    {
        // Unknown motherboard controller detect ho to UNKNOWN rehta
        // hai aur command ki ijazat kabhi nahi milti.
        DeviceDatabase db;
        db.add(motherboardRecord(CompatibilityStatus::PartiallySupported));
        auto mock = std::make_shared<MockTransport>();
        HidDeviceInfo unknownBoard;
        unknownBoard.vid = 0x1462;  // kisi aur board ka controller farz karo
        unknownBoard.pid = 0x7C01;
        mock->devices = {unknownBoard};
        DetectionEngine engine(db, mock);
        DetectionResult result = engine.scan();
        bool unknownFound = false, unknownMayCommand = true;
        for (const auto& d : result.devices) {
            if (d.vid == 0x1462) {
                unknownFound = d.present &&
                               d.status == CompatibilityStatus::UnknownHardware;
                unknownMayCommand = mayReceiveCommands(d.status);
            }
        }
        CHECK(unknownFound && !unknownMayCommand,
              "unknown motherboard detect hua, command kabhi nahi");
    }

    // --- Game guard: overlay/injection/hook band, game mein halka ---
    {
        GameGuardInput in;
        in.fullscreenGameRunning = true;
        in.windowVisible = true;
        in.animationActive = true;
        in.requestedFpsCap = 60;
        in.requestedPollingMs = 500;
        GameGuardPolicy p = gameGuardPolicy(in);
        CHECK(!p.overlayAllowed && !p.injectionAllowed && !p.hookAllowed &&
                  !p.readGameMemoryAllowed,
              "overlay/injection/hook/game-memory hamesha band");
        CHECK(p.animationFpsCap == kGameAnimationFpsCap,
              "game mein animation FPS cap gir jata hai");
        CHECK(p.pollingIntervalMs >= kGamePollingIntervalMs,
              "game mein polling sust");
        CHECK(p.hardwareEffectMayContinue,
              "hardware effect game mein bhi chalta rehta hai");
        CHECK(gameGuardFrameBudgetMs(p) >= 100,
              "game mein frame budget 100ms se kam nahi");
    }
    {
        // Tray/background: animation timer band, polling sust.
        GameGuardInput in;
        in.windowVisible = false;
        in.animationActive = true;
        GameGuardPolicy p = gameGuardPolicy(in);
        CHECK(p.animationFpsCap == 0 && gameGuardFrameBudgetMs(p) == 0,
              "tray mein animation timer band");
        CHECK(p.pollingIntervalMs >= kIdlePollingIntervalMs,
              "tray mein polling sust");
    }
    {
        // Aam halat: setting ki hadd ke andar, polling hadd se tez nahi.
        GameGuardInput in;
        in.animationActive = true;
        in.requestedFpsCap = 30;
        in.requestedPollingMs = 50;  // hadd se tez maanga gaya
        GameGuardPolicy p = gameGuardPolicy(in);
        CHECK(p.animationFpsCap == 30, "aam halat mein FPS cap setting jaisa");
        CHECK(p.pollingIntervalMs >= kMinPollingIntervalMsGuard,
              "polling minimum hadd se tez kabhi nahi");
    }

    // --- Low resources: frame generation naapo, dawa mat karo ---
    {
        EffectsEngine engine;
        EffectParams params;
        params.kind = EffectKind::Rainbow;
        params.brightness = 100;
        params.speed = 50;
        const int ledCount = 120;  // fans + headers ka bhara hua frame
        engine.render(params, ledCount, 0);
        size_t capAfterWarmup = engine.bufferCapacity();
        const int iterations = 2000;
        auto start = std::chrono::steady_clock::now();
        size_t totalLeds = 0;
        for (int i = 0; i < iterations; ++i)
            totalLeds += engine.render(params, ledCount, i * 16).size();
        auto end = std::chrono::steady_clock::now();
        double totalMs =
            std::chrono::duration<double, std::milli>(end - start).count();
        double avgMs = totalMs / iterations;
        std::printf("benchmark: %d frames x %d LEDs, avg %.4f ms/frame "
                    "(naapa gaya, target ka dawa nahi)\n",
                    iterations, ledCount, avgMs);
        CHECK(totalLeds == (size_t)iterations * (size_t)ledCount,
              "har frame poora bana");
        CHECK(engine.bufferCapacity() == capAfterWarmup,
              "per-frame allocation nahi, buffer reuse");
        // Sakht lekin mehfooz hadd: ek frame 2ms se zyada kabhi nahi
        // hona chahiye is machine par; game ke 16ms frame ka chhota
        // hissa hi lagega, aur game mode mein cap 10 FPS hai.
        CHECK(avgMs < 2.0, "frame generation halki hai (avg < 2ms)");
    }

    std::printf("%d checks, %d failures\n", checks, failures);
    std::printf(failures ? "\n%d FAILURES\n" : "\nALL TESTS PASSED\n", failures);
    return failures ? 1 : 0;
}
