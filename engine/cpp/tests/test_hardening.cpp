// N/RGB hardening tests (Dawood ki hidayat 2026-12-12):
// - Safety mein koi compromise nahi, code strong ho.
// - System Telemetry Utility ke saath bilkul conflict na ho.
// - Kisi game ke saath conflict na ho (overlay/injection/hook nahi,
//   game mein CPU halka).
// - Har motherboard ki taraf kaam ho lekin jhooti claim kabhi na ho:
//   unknown motherboard par command kabhi nahi.
// - Low resources: frame generation naap kar dikhao, dawa mat karo.
#include "urgb/app_settings.hpp"
#include "urgb/board_lighting_driver.hpp"
#include "urgb/config.hpp"
#include "urgb/conflict.hpp"
#include "urgb/effects.hpp"
#include "urgb/json.hpp"
#include "urgb/logger.hpp"
#include "urgb/peripheral_drivers.hpp"
#include "urgb/profiles.hpp"
#include "urgb/safety.hpp"
#include "urgb/selection.hpp"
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
    d.model = "TUF GAMING B850M-E WIFI motherboard LED controller";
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
    // --- System Telemetry Utility: companion app, kabhi conflict nahi ---
    const auto* telemetry = findVendorAppByProcess("gpu-telemetry.exe");
    CHECK(telemetry && telemetry->name == "System Telemetry Utility" &&
              !telemetry->controlsRgb,
          "telemetry utility pehchana gaya, RGB nahi chalata");
    CHECK(isCompanionApp("gpu-telemetry") && isCompanionApp("frame-overlay.exe") &&
              !isCompanionApp("Motherboard Lighting Service.exe") && !isCompanionApp("notepad"),
          "companion pehchan sirf telemetry utility/frame-overlay par");
    {
        ConflictManager cm;
        ConflictObservation obs;
        obs.processOrService = "gpu-telemetry.exe";
        obs.deviceId = "motherboard-1";
        // Har qisam ke saboot par bhi telemetry utility device ko read-only
        // nahi karega, kyunki woh RGB ki malik ho hi nahi sakti.
        for (auto ev : {OwnershipEvidence::VendorAppRunningOnly,
                        OwnershipEvidence::VerifiedVendorOwned,
                        OwnershipEvidence::ExclusiveAccessConflict,
                        OwnershipEvidence::UnknownOwnership}) {
            obs.evidence = ev;
            CHECK(cm.observe(obs) == ConflictVerdict::CompanionAppNotConflict &&
                      cm.mayWrite("motherboard-1") && !cm.hasConflict("motherboard-1"),
                  "telemetry utility kisi saboot par bhi conflict nahi");
        }
        // Naam se observation aaye tab bhi yehi usool.
        obs.application = "System Telemetry Utility";
        obs.processOrService = "";
        obs.evidence = OwnershipEvidence::VerifiedVendorOwned;
        CHECK(cm.observe(obs) == ConflictVerdict::CompanionAppNotConflict &&
                  cm.mayWrite("motherboard-1"),
              "telemetry utility naam se bhi conflict nahi");
        // Asal conflict (Motherboard Lighting Service) maujood ho to telemetry utility ki
        // observation usay saaf nahi karti — record waisa hi rehta hai.
        ConflictObservation real;
        real.application = "Motherboard Lighting Service";
        real.deviceId = "motherboard-1";
        real.evidence = OwnershipEvidence::VerifiedVendorOwned;
        CHECK(cm.observe(real) == ConflictVerdict::ConflictReadOnly,
              "asal Motherboard Lighting Service conflict read-only");
        obs.application = "";
        obs.processOrService = "frame-overlay.exe";
        CHECK(cm.observe(obs) == ConflictVerdict::CompanionAppNotConflict &&
                  cm.isReadOnly("motherboard-1"),
              "frame-overlay asal conflict ko saaf nahi karta");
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

    // ================================================================
    // Master repair (2026-12-12) naye tests: jo pehle missing thay.
    // ================================================================
    {
        std::string err;
        // --- JSON sakhti ---
        Json j;
        CHECK(!Json::parse("{\"a\":1-2}", j, err), "json: 1-2 number refuse");
        CHECK(!Json::parse("{\"a\":01}", j, err), "json: leading zero refuse");
        CHECK(!Json::parse("{\"a\":1,\"a\":2}", j, err), "json: duplicate key refuse");
        CHECK(!Json::parse("[1,]", j, err), "json: trailing comma refuse");
        std::string deep(200, '[');
        CHECK(!Json::parse(deep, j, err), "json: gehri nesting crash nahi, refuse");
        CHECK(Json::parse("{\"a\":\"\\uD83D\\uDE00\"}", j, err) &&
                  j.find("a")->asString().size() == 4,
              "json: surrogate pair sahi UTF-8");
        CHECK(!Json::parse("{\"a\":\"\\uD83D\"}", j, err),
              "json: lone surrogate refuse");
        CHECK(Json::parse("\xEF\xBB\xBF{\"a\":1}", j, err),
              "json: BOM wala file parha jata hai");
        CHECK(Json(1.0/0.0).dump() == "null", "json: infinity dump valid JSON");

        // --- Safety: brightness/speed sirf supported par, verified effects lazmi ---
        CommandRequest req;
        req.deviceId = "d1";
        req.status = CompatibilityStatus::PartiallySupported;
        req.category = "motherboard";
        req.ownershipGranted = true;
        req.identityVerified = true;
        req.devicePresent = true;
        req.verifiedEffects = {"static"};
        CHECK(validateCommand(req).allowed, "safety: durust command allowed");
        CommandRequest r2 = req; r2.verifiedEffects.clear();
        CHECK(!validateCommand(r2).allowed,
              "safety: verified effects khaali hon to refuse");
        r2 = req; r2.brightnessSupported = false; r2.settings.brightness = 50;
        CHECK(validateCommand(r2).error == SafetyError::BrightnessNotSupported,
              "safety: unsupported brightness refuse");
        r2 = req; r2.speedSupported = false; r2.settings.speed = 90;
        CHECK(validateCommand(r2).error == SafetyError::SpeedNotSupported,
              "safety: unsupported speed refuse");
        r2 = req; r2.ledCount = -5;
        CHECK(!validateCommand(r2).allowed, "safety: ledCount -5 refuse");
        r2 = req; r2.category = "RAM";
        CHECK(validateCommand(r2).error == SafetyError::RamGate,
              "safety: RAM gate case-insensitive");

        // --- Conflict: MSI + vendor motherboard utility dono, companion mismatch ---
        {
            ConflictManager cm;
            ConflictObservation obs;
            obs.deviceId = "mobo";
            obs.application = "vendor motherboard utility";
            obs.processOrService = "motherboard-lighting.exe ";
            obs.evidence = OwnershipEvidence::VerifiedVendorOwned;
            CHECK(cm.observe(obs) == ConflictVerdict::ConflictReadOnly &&
                      cm.isReadOnly("mobo"),
                  "conflict: vendor motherboard utility verified-owned read-only");
            obs.application = "Motherboard Lighting Service";
            obs.processOrService = "gpu-telemetry.exe";
            obs.evidence = OwnershipEvidence::ExclusiveAccessConflict;
            CHECK(cm.observe(obs) == ConflictVerdict::ConflictReadOnly,
                  "conflict: companion naam ke peeche asal conflict nahi chhupta");
            CHECK(findVendorAppByProcess("  mb-rgb-service.exe") != nullptr,
                  "conflict: process naam trim+exe pehchana gaya");
            bool ramHint = false;
            for (const auto& app : vendorAppCatalogue())
                for (const auto& hint : app.deviceHints)
                    if (hint == "ram") ramHint = true;
            CHECK(!ramHint, "conflict: catalogue mein RAM hint nahi (RAM out)");
        }

        // --- Effects parse/NaN hifazat ---
        RgbColor col;
        CHECK(!parseRgbColor("rgb(99999999999999999999,0,0)", col),
              "effects: rgb overflow refuse, crash nahi");
        CHECK(!parseRgbColor("foo(1,2,3)", col) &&
                  !parseRgbColor("rgb(1,2,3)extra", col),
              "effects: ghalat rgb wrapper refuse");
        CHECK(parseRgbColor("rgb( 10 , 20 , 30 )", col) && col.g == 20,
              "effects: sahi rgb parse");
        RgbColor nanCol = hsvToRgb(1.0/0.0, 1, 1);
        CHECK(nanCol.r == 255, "effects: NaN hue crash nahi");
        {
            EffectsEngine eng;
            eng.reactiveTrigger(100000000, 0);
            CHECK(eng.render(EffectParams{}, 4, 0).size() == 4,
                  "effects: huge reactive index allocation refuse");
            CHECK(eng.render(EffectParams{}, 100000000, 0).empty(),
                  "effects: huge ledCount frame refuse");
        }

        // --- Database sakhti ---
        fs::path dir = fs::temp_directory_path() / "nrg-master-tests";
        fs::remove_all(dir);
        fs::create_directories(dir);
        auto writeDb = [&](const std::string& text) {
            std::ofstream out(dir / "db.json"); out << text;
        };
        DeviceDatabase db;
        writeDb(R"({"devices":[{"id":"a","manufacturer":"ASUS","model":"motherboard lighting","category":"motherboard","connection":"usb-hid","vid":"0xZZZZ","pid":"0x19AF","status":"PARTIALLY SUPPORTED","effects":["static"],"driverVersion":"t1"}]})");
        CHECK(!db.load(dir / "db.json", err), "database: ghalat VID refuse");
        writeDb(R"({"devices":[{"id":"a","manufacturer":"ASUS","model":"motherboard lighting","category":"motherboard","connection":"usb-hid","vid":"0x0B05","pid":"0x19AF","status":"FULLY SUPPORTED","effects":["static"],"driverVersion":"t1"}]})");
        CHECK(db.load(dir / "db.json", err) &&
                  db.devices()[0].status == CompatibilityStatus::PartiallySupported,
              "database: FULLY claim PARTIALLY par capped (hardware unverified)");
        writeDb(R"({"devices":[{"id":"a","manufacturer":"X","model":"Y","category":"RAM","connection":"SMBus","vid":"0x0B05","pid":"0x19AF","status":"FULLY SUPPORTED","effects":["static"],"driverVersion":"t1"}]})");
        CHECK(db.load(dir / "db.json", err) &&
                  !mayReceiveCommands(db.devices()[0].status),
              "database: RAM case badal kar supported nahi banta");
        writeDb(R"({"devices":[{"id":"a","status":"DETECTED ONLY","vid":"0x1234","pid":"0x5678"},{"id":"b","status":"UNSUPPORTED","vid":"0x1234","pid":"0x5678"}]})");
        CHECK(!db.load(dir / "db.json", err),
              "database: duplicate VID/PID pehchan mashkook, load refuse");

        // --- Detection transport fail ---
        {
            struct ThrowTransport : IHidTransport {
                std::vector<HidDeviceInfo> enumerate() override {
                    throw std::runtime_error("boom");
                }
                std::unique_ptr<IHidSession> open(const HidDeviceInfo&,
                                                  std::string&) override {
                    return nullptr;
                }
            };
            DeviceDatabase emptyDb;
            DetectionEngine engine(emptyDb, std::make_shared<ThrowTransport>());
            DetectionResult res = engine.scan();
            CHECK(!res.transportAvailable,
                  "detection: transport exception sachhai se report, crash nahi");
        }

        // --- HID failure: probe fail par purani topology saaf ---
        {
            struct FailTransport : IHidTransport {
                std::vector<HidDeviceInfo> enumerate() override { return {}; }
                std::unique_ptr<IHidSession> open(const HidDeviceInfo&,
                                                  std::string& e) override {
                    e = "nope"; return nullptr;
                }
            };
            BoardLightingDriver boardLighting(std::make_shared<FailTransport>());
            BoardLightingProbeResult probe;
            probe.present = true; probe.discovered = true; probe.argbChannels = 3;
            boardLighting.adoptProbeResult(probe);
            BoardLightingProbeResult out;
            CHECK(!boardLighting.probeHardware(out, err) && !boardLighting.lastProbe().discovered,
                  "hid: probe fail par purani topology saaf, stale write nahi");
            CHECK(boardLightingPacket({1,2,3}).size() == 65 &&
                      boardLightingDirectPackets(0, 300, {255,0,0}).empty(),
                  "motherboard lighting: 255 se zyada LED frame refuse (offset byte)");
            MouseConfigInfo mouse;
            CHECK(!parseMouseConfig(std::vector<uint8_t>(60, 0), mouse) &&
                      !mouse.parsed,
                  "mouse: aadha config verified nahi mana jata");
        }

        // --- Profiles/settings/config sakhti ---
        {
            ProfileStore store(dir / "profiles");
            CHECK(store.create("Gaming", err), "profiles: create");
            CHECK(!store.create("Gaming", err), "profiles: duplicate create refuse");
            CHECK(!store.create("a.b", err) && !store.create("CON", err) &&
                      !store.create("../evil", err),
                  "profiles: collision/reserved/traversal naam refuse");
            Profile p; p.name = "Gaming";
            p.devices["mobo"] = {true, {"spectrum-cycle", {1,2,3}, 80, 40, "alternate"}};
            CHECK(store.save(p, err), "profiles: motherboard lighting effect + alternate direction save");
            p.devices["mobo"].settings.direction = "left";
            CHECK(!store.save(p, err),
                  "profiles: safety se bahar direction save refuse");
            p.devices["mobo"].settings.direction = "forward";
            CHECK(store.duplicate("Gaming", "Gaming Copy", err),
                  "profiles: duplicate");
            CHECK(store.setDefault("Gaming", err), "profiles: set default");
            CHECK(!store.remove("Gaming", err),
                  "profiles: default delete refuse");
            CHECK(store.rename("Gaming", "Renamed", err) &&
                      store.defaultProfile() == "Renamed",
                  "profiles: rename par default marker saath chalta hai");
            CHECK(!store.exportProfile("Renamed", dir / "profiles" / "x.json", err),
                  "profiles: export profile directory ke andar refuse");
            CHECK(store.exportProfile("Renamed", dir / "export.json", err),
                  "profiles: export bahar theek");
            // Import traversal naam
            { std::ofstream out(dir / "evil.json");
              out << R"({"schemaVersion":1,"name":"../evil","devices":{}})"; }
            std::string imported;
            CHECK(!store.importProfile(dir / "evil.json", false, imported, err),
                  "profiles: import traversal naam refuse");
            // Corrupt main + backup: backup() achhi .bak kharab nahi karega
            Profile q; q.name = "Renamed";
            q.devices["mobo"] = {true, {"static", {9,9,9}, 70, 40, "forward"}};
            CHECK(store.save(q, err), "profiles: save dobara (bak banta hai)");
            { std::ofstream bad(dir / "profiles" / "Renamed.json"); bad << "{corrupt"; }
            bool repaired = false;
            CHECK(store.backup("Renamed", err),
                  "profiles: corrupt main par backup phir bhi banta hai");
            Profile loaded; bool recovered = false;
            CHECK(store.load("Renamed", loaded, err, recovered) && recovered,
                  "profiles: corrupt main se .bak recovery barqarar");
            CHECK(store.repairFromBackup("Renamed", repaired, err) && repaired,
                  "profiles: repair from backup");
            CHECK(store.load("Renamed", loaded, err, recovered) && !recovered,
                  "profiles: repair ke baad main file theek");
            // Strict types
            { std::ofstream out(dir / "profiles" / "Strict.json");
              out << R"({"schemaVersion":1,"name":"Strict","devices":{"m":{"selected":true,"effect":"static","brightness":"abc","speed":50,"direction":"forward","color":[1,2,3]}}})"; }
            CHECK(!store.load("Strict", loaded, err, recovered),
                  "profiles: brightness string chup chaap default nahi banta");
        }
        {
            AppSettingsManager mgr(dir / "settings.json");
            AppSettings s = defaultAppSettings();
            s.pollingIntervalMs = 10;  // hadd se bahar
            CHECK(!mgr.save(s, err) && !err.empty(),
                  "settings: hadd se bahar save error surface, silent clamp nahi");
            s = defaultAppSettings();
            CHECK(mgr.save(s, err), "settings: durust save");
            AppSettingsManager badMgr(dir / "no-dir" / "sub" / "settings.json");
            AppSettings out; out.activeProfile = "KeepMe";
            // reset fail ho to out nahi badalta (path ko file bana kar roko)
            { std::ofstream blocker(dir / "blocker"); blocker << "x"; }
            AppSettingsManager blocked(dir / "blocker" / "settings.json");
            CHECK(!blocked.reset(out, err) && out.activeProfile == "KeepMe",
                  "settings: reset fail par out purana, error saaf");
            AppSettings plan = defaultAppSettings();
            plan.startWithWindows = true;
            CHECK(!planStartWithWindows(plan, "C:\\x\" & evil.exe").complete(),
                  "settings: registry command quote injection refuse");
        }
        {
            // Atomic write symlink ke peeche nahi likhta
            fs::path target = dir / "target.txt";
            { std::ofstream out(target); out << "original"; }
            fs::path link = dir / "link.txt";
            std::error_code ec;
            fs::create_symlink(target, link, ec);
            if (!ec) {
                CHECK(!atomicWriteFile(link, "evil", err),
                      "config: symlink target par write refuse");
                std::string content;
                CHECK(readFile(target, content) && content == "original",
                      "config: symlink ke peeche wali file mehfooz");
            }
            CHECK(!readFile(dir, err), "config: directory read refuse");
        }
        {
            // Logger rotation + newline forging band
            fs::path logPath = dir / "test.log";
            Logger logger(logPath.string());
            logger.setMaxFileBytes(200);
            for (int i = 0; i < 20; ++i)
                logger.info("mod\nFAKE", "line " + std::to_string(i));
            logger.flush();
            CHECK(fs::exists(logPath.string() + ".1"),
                  "logger: size hadd par rotation");
            CHECK(logger.lastLine().find('\n') == std::string::npos,
                  "logger: newline injection band");
        }
    }

    // --- Selection/driver: Check Again, disconnect, exact restore ---
    {
        struct MockDriver : IDriver {
            int applies = 0, restores = 0;
            std::string name() const override { return "mock"; }
            bool probe(const DeviceRecord& d, std::string&) override {
                return mayReceiveCommands(d.status);
            }
            bool apply(const DeviceRecord&, const EffectSettings&,
                       std::string&) override { ++applies; return true; }
            bool restore(const DeviceRecord&, std::string&) override {
                ++restores; return true;
            }
        };
        auto makeDev = [](const std::string& id, bool present) {
            DeviceRecord d;
            d.id = id; d.category = "motherboard"; d.connection = "usb-hid";
            d.status = CompatibilityStatus::PartiallySupported;
            d.present = present;
            d.effects = {"static", "rainbow"};
            d.brightnessSupport = true; d.speedSupport = true;
            d.saveRestoreSupport = true;
            return d;
        };
        std::string reason, warning, err;
        EffectSettings settings;
        {
            Logger logger; OwnershipManager ownership;
            DriverManager drivers(ownership, logger);
            auto mock = std::make_shared<MockDriver>();
            drivers.addDriver(mock);
            drivers.addDriver(nullptr);  // crash nahi hona chahiye
            SelectionManager sel(ownership, drivers, logger);
            sel.registerDevices({makeDev("mobo", true), makeDev("gpu", true)});
            CHECK(sel.select("mobo", reason) && sel.select("gpu", reason),
                  "selection: dono select");
            // Check Again par vendor saboot: safe mode, auto-resume nahi
            CHECK(!sel.checkAgain("mobo", OwnershipEvidence::VerifiedVendorOwned) &&
                      sel.safeMode("mobo") && !sel.isActive("mobo") &&
                      mock->restores == 0,
                  "check-again: vendor saboot par safe mode, restore write nahi");
            CHECK(sel.isActive("gpu"), "check-again: doosra device chalta raha");
            CHECK(sel.checkAgain("mobo", OwnershipEvidence::VerifiedFree) &&
                      !sel.isActive("mobo") && !sel.isDesired("mobo"),
                  "check-again: free honay par bhi deselected, explicit select lazmi");
            // Driver restore conflict par refuse
            sel.select("mobo", reason);
            ConflictInfo conflict;
            conflict.application = "Motherboard Lighting Service"; conflict.deviceId = "mobo";
            sel.noteConflict(conflict);
            CHECK(!drivers.restore(makeDev("mobo", true), err) &&
                      mock->restores == 0,
                  "driver: conflict mein restore write refuse");
            CHECK(sel.checkAgain("mobo", OwnershipEvidence::VerifiedFree) &&
                      !ownership.hasConflict("mobo") && !sel.isActive("mobo"),
                  "check-again: noteConflict verified-free par saaf, deselected");
            // Disconnect: scan se ghayab = disappeared + ownership release
            sel.select("mobo", reason);
            DetectionResult scan;
            scan.devices = {makeDev("gpu", true)};  // mobo scan mein hi nahi
            HotPlugReport rep = sel.refresh(scan);
            CHECK(rep.disappeared.size() == 1 && !sel.isActive("mobo"),
                  "disconnect: scan se ghayab device ki ownership release");
            // Status gir jaye to active ownership release
            DetectionResult back;
            back.devices = {makeDev("mobo", true), makeDev("gpu", true)};
            sel.refresh(back);  // desired tick se recovery
            CHECK(sel.isActive("mobo"), "hot-plug: desired tick recovery");
            DeviceRecord downgraded = makeDev("mobo", true);
            downgraded.status = CompatibilityStatus::DetectedOnly;
            DetectionResult down;
            down.devices = {downgraded, makeDev("gpu", true)};
            sel.refresh(down);
            CHECK(!sel.isActive("mobo"),
                  "hot-plug: status girne par ownership release");
            // restoreSelection exact: profile mein nahi = deselect
            DetectionResult up;
            up.devices = {makeDev("mobo", true), makeDev("gpu", true)};
            sel.refresh(up);
            sel.select("gpu", reason);
            Profile profile;
            profile.devices["mobo"].selected = true;
            profile.devices["gpu"].selected = false;
            sel.restoreSelection(profile);
            CHECK(sel.isActive("mobo") && !sel.isActive("gpu") &&
                      !sel.isDesired("gpu"),
                  "profiles: restoreSelection exact, purani selection nahi rehti");
            // Queue bound
            int queued = 0;
            for (int i = 0; i < 300; ++i)
                if (drivers.queueApply(makeDev("mobo", true), settings, err))
                    ++queued;
            CHECK(queued == 256, "driver: write queue bounded (256)");
            drivers.shutdown();
            CHECK(!drivers.restore(makeDev("mobo", true), err),
                  "driver: shutdown ke baad restore write bhi band");
        }
    }

    // --- UI worker gaps: motherboard lighting effect naam, logger API, evidence facts ---
    {
        std::string err;
        fs::path dir = fs::temp_directory_path() / "nrg-ui-gap-tests";
        fs::remove_all(dir);
        ProfileStore store(dir / "profiles");
        bool allBoardLighting = true;
        for (const auto& effect : boardLightingEffects()) {
            Profile p;
            p.name = "VendorLightingFx";
            p.devices["mobo"] = {true, {effect.name, {1,2,3}, 80, 40, "forward"}};
            if (!store.save(p, err)) {
                std::printf("motherboard lighting effect profile save fail: %s (%s)\n",
                            effect.name, err.c_str());
                allBoardLighting = false;
            }
        }
        CHECK(allBoardLighting, "profiles: saare boardLightingEffects naam save hote hain");

        Logger logger((dir / "a.log").string());
        logger.info("ui", "pehli line");
        logger.warn("ui", "doosri line");
        auto entries = logger.recentEntries();
        CHECK(entries.size() == 2 &&
                  entries[1].find("doosri line") != std::string::npos &&
                  logger.recentEntries(1).size() == 1,
              "logger: recentEntries UI ko milti hain");
        CHECK(logger.path().find("a.log") != std::string::npos &&
                  logger.setPath((dir / "b.log").string(), err) &&
                  logger.path().find("b.log") != std::string::npos,
              "logger: path parhna aur badalna");
        logger.info("ui", "nayi file line");
        logger.flush();
        std::string content;
        CHECK(readFile(dir / "b.log", content) &&
                  content.find("nayi file line") != std::string::npos,
              "logger: setPath ke baad nayi file mein likhta hai");

        OwnershipProbeFacts facts;
        CHECK(evidenceFromFacts(facts) == OwnershipEvidence::UnknownOwnership,
              "evidence: facts na hon to unknown, write nahi");
        facts.identityProbeResponded = true;
        CHECK(evidenceFromFacts(facts) == OwnershipEvidence::VerifiedFree,
              "evidence: vendor maujood nahi + probe jawab = verified free");
        facts.vendorAppRunning = true;
        CHECK(evidenceFromFacts(facts) ==
                  OwnershipEvidence::VendorAppRunningOnly,
              "evidence: vendor chal raha, saboot nahi = running-only");
        facts.exclusiveAccessError = true;
        CHECK(evidenceFromFacts(facts) ==
                  OwnershipEvidence::ExclusiveAccessConflict,
              "evidence: exclusive error sab par bhaari");
        facts = OwnershipProbeFacts{};
        facts.backendReportsFree = true;
        facts.vendorServiceRunning = true;
        CHECK(evidenceFromFacts(facts) == OwnershipEvidence::VerifiedFree,
              "evidence: backend verified-free");
        facts.probeComplete = false;
        CHECK(evidenceFromFacts(facts) ==
                  OwnershipEvidence::UnknownOwnership,
              "evidence: adhoora probe = unknown, verified-free nahi");
        facts.exclusiveAccessError = true;
        CHECK(evidenceFromFacts(facts) ==
                  OwnershipEvidence::ExclusiveAccessConflict,
              "evidence: exclusive saboot adhoore probe par bhi conflict");

        // --- Shipped Win32 wiring ke pure hisse: process naam
        // matching aur facts banana (Toolhelp32 list yahan nakli hai,
        // logic asal hai jo app istemal karti hai). ---
        auto msi = matchVendorProcesses({"explorer.exe", "motherboard-lighting.exe"});
        CHECK(msi.size() == 1 && msi[0].application == "Motherboard Lighting Service" &&
                  msi[0].controlsRgb,
              "wiring: motherboard-lighting.exe = Motherboard Lighting Service pehchana gaya");
        auto boardSvc = matchVendorProcesses({"motherboard-lighting.exe", "mb-rgb-service.exe"});
        CHECK(boardSvc.size() == 2 &&
                  boardSvc[0].application == "Motherboard Lighting Service" &&
                  boardSvc[1].application == "Motherboard Lighting Service",
              "wiring: motherboard-lighting + motherboard-lighting = Motherboard Lighting Service");
        auto asus = matchVendorProcesses({"external-rgb-controller.exe", "system-lighting-svc.exe"});
        CHECK(asus.size() == 2 && asus[0].application == "External Lighting Controller" &&
                  asus[1].application == "External Lighting Controller" &&
                  asus[1].serviceName,
              "wiring: external controller + service pehchane");
        auto mixedCase = matchVendorProcesses({"MOTHERBOARD-LIGHTING.EXE", "peripheral-lighting.exe"});
        CHECK(mixedCase.size() == 2,
              "wiring: case-insensitive aur .exe ignore hota hai");
        CHECK(matchVendorProcesses({"notepad.exe", "chrome.exe"}).empty(),
              "wiring: anjaan process par andaza nahi, koi match nahi");
        auto companion =
            matchVendorProcesses({"gpu-telemetry.exe", "frame-overlay.exe"});
        CHECK(companion.size() == 2 && !companion[0].controlsRgb &&
                  !companion[1].controlsRgb,
              "wiring: telemetry utility/frame-overlay companion hain, RGB nahi chalate");

        OwnershipProbeInputs inputs;
        inputs.processScanComplete = true;
        inputs.probeComplete = true;
        inputs.identityProbeResponded = true;
        inputs.runningProcesses = {"gpu-telemetry.exe", "frame-overlay.exe"};
        auto assessed = assessOwnershipProbe(inputs);
        CHECK(!assessed.facts.vendorAppRunning &&
                  assessed.evidence == OwnershipEvidence::VerifiedFree,
              "wiring: sirf companion chal raha = vendor nahi, verified free");
        inputs.runningProcesses = {"motherboard-lighting.exe"};
        assessed = assessOwnershipProbe(inputs);
        CHECK(assessed.facts.vendorAppRunning &&
                  assessed.primaryApplication == "Motherboard Lighting Service" &&
                  assessed.evidence ==
                      OwnershipEvidence::VendorAppRunningOnly,
              "wiring: Motherboard Lighting Service chal raha = running-only, conflict nahi");
        inputs.runningProcesses = {"mb-rgb-service.exe"};
        assessed = assessOwnershipProbe(inputs);
        CHECK(assessed.facts.vendorServiceRunning &&
                  assessed.evidence ==
                      OwnershipEvidence::VendorAppRunningOnly,
              "wiring: vendor service chal rahi = running-only");
        inputs.runningProcesses = {};
        assessed = assessOwnershipProbe(inputs);
        CHECK(assessed.evidence == OwnershipEvidence::VerifiedFree,
              "wiring: vendor nahi + identity jawab = verified free");
        inputs.processScanComplete = false;
        assessed = assessOwnershipProbe(inputs);
        CHECK(assessed.evidence == OwnershipEvidence::UnknownOwnership &&
                  !assessed.facts.probeComplete,
              "wiring: process scan adhoora = unknown, write nahi");
        inputs.processScanComplete = true;
        inputs.probeComplete = false;
        inputs.identityProbeResponded = false;
        assessed = assessOwnershipProbe(inputs);
        CHECK(assessed.evidence == OwnershipEvidence::UnknownOwnership,
              "wiring: probe fail/adhoora = unknown ownership");
        inputs.exclusiveAccessError = true;
        assessed = assessOwnershipProbe(inputs);
        CHECK(assessed.evidence ==
                  OwnershipEvidence::ExclusiveAccessConflict,
              "wiring: exclusive-access saboot = conflict");

        CHECK(isExclusiveAccessErrorText(
                  "CreateFile(HID) failed, Win32 error 32"),
              "wiring: HID open error 32 = exclusive-access");
        CHECK(isExclusiveAccessErrorText(
                  "CreateFile(HID) failed, Win32 error 5"),
              "wiring: HID open error 5 = exclusive-access");
        CHECK(!isExclusiveAccessErrorText(
                  "CreateFile(HID) failed, Win32 error 2"),
              "wiring: HID open error 2 exclusive nahi, unknown rahega");
        CHECK(!isExclusiveAccessErrorText("motherboard lighting controller nahi mila"),
              "wiring: controller na milna exclusive conflict nahi");
        CHECK(!isExclusiveAccessErrorText(
                  "WriteFile failed, Win32 error 5"),
              "wiring: write error ownership ka saboot nahi");
    }

    std::printf("%d checks, %d failures\n", checks, failures);
    std::printf(failures ? "\n%d FAILURES\n" : "\nALL TESTS PASSED\n", failures);
    return failures ? 1 : 0;
}
