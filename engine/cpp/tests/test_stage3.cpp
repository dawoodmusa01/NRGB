// Stage 3 unit tests: device selection system. Mock driver only; these
// prove selection/ownership/restore/hot-plug logic, never hardware
// compatibility (spec Stage 10). Hardware test light aane ke baad PC par.
#include "urgb/device_database.hpp"
#include "urgb/logger.hpp"
#include "urgb/board_lighting_driver.hpp"
#include "urgb/selection.hpp"
#include "urgb/ui_model.hpp"
#include <cstdio>
#include <filesystem>

static int failures = 0;
#define CHECK(cond, name) do { \
    if (cond) std::printf("PASS %s\n", name); \
    else { std::printf("FAIL %s\n", name); ++failures; } \
} while (0)

using namespace urgb;
namespace fs = std::filesystem;

struct MockDriver : IDriver {
    int applyCount = 0;
    int restoreCount = 0;
    bool restoreOk = true;
    std::string name() const override { return "mock"; }
    bool probe(const DeviceRecord& d, std::string&) override {
        return d.status == CompatibilityStatus::PartiallySupported ||
               d.status == CompatibilityStatus::FullySupported;
    }
    bool apply(const DeviceRecord&, const EffectSettings&, std::string&) override {
        ++applyCount; return true;
    }
    bool restore(const DeviceRecord&, std::string& error) override {
        ++restoreCount;
        if (!restoreOk) error = "mock restore fail";
        return restoreOk;
    }
};

static DeviceRecord make(const std::string& id, const std::string& category,
                         CompatibilityStatus status, bool present, bool restore = true) {
    DeviceRecord d;
    d.id = id; d.category = category; d.status = status; d.present = present;
    d.connection = category == "ram" ? "smbus" : "usb-hid";
    d.saveRestoreSupport = restore;
    d.effects = {"static", "rainbow"};
    d.brightnessSupport = true;
    d.speedSupport = true;
    return d;
}

static std::vector<DeviceRecord> rig(bool boardLightingPresent = true) {
    return {
        make("asus-board-lighting-0b05-19af", "motherboard",
             CompatibilityStatus::PartiallySupported, boardLightingPresent),
        make("glorious-model-o-258a-0036", "mouse",
             CompatibilityStatus::DetectedOnly, true, false),
        make("bloody-ms68-1956-ba11", "keyboard",
             CompatibilityStatus::Unsupported, true, false),
        make("gskill-trident-z5-neo", "ram",
             CompatibilityStatus::DetectedOnly, false, false),
        make("unknown-1234-5678", "unknown",
             CompatibilityStatus::UnknownHardware, true, false),
        make("fan-controller-x", "fan",
             CompatibilityStatus::FullySupported, true),
    };
}

int main(int argc, char** argv) {
    Logger logger;
    OwnershipManager ownership;
    DriverManager drivers(ownership, logger);
    auto mock = std::make_shared<MockDriver>();
    drivers.addDriver(mock);
    SelectionManager selection(ownership, drivers, logger);
    selection.registerDevices(rig());
    std::string reason, warning;

    // Individual select/deselect, saaf ON/OFF
    CHECK(selection.select("asus-board-lighting-0b05-19af", reason), "motherboard lighting select hota hai");
    auto v = selection.view("asus-board-lighting-0b05-19af");
    CHECK(v.desired == SelectionState::On && v.active && v.inGlobalSync,
          "select par desired ON, active, global sync mein");
    CHECK(selection.globalSyncDevices().size() == 1, "global sync mein sirf selected");
    CHECK(selection.deselect("asus-board-lighting-0b05-19af", warning) && warning.empty(),
          "deselect par restore supported, warning nahi");
    CHECK(mock->restoreCount == 1, "deselect par driver restore chala");
    v = selection.view("asus-board-lighting-0b05-19af");
    CHECK(v.desired == SelectionState::Off && !v.active && !v.inGlobalSync,
          "deselect par OFF, commands band, sync se bahar");

    // Pabandiyan: RAM/mouse/keyboard/unknown kabhi select nahi
    CHECK(!selection.select("gskill-trident-z5-neo", reason) &&
          reason.find("RAM selection is disabled") != std::string::npos, "RAM select disabled, wajah saaf");
    CHECK(!selection.select("glorious-model-o-258a-0036", reason) &&
          reason.find("Lighting test pending") != std::string::npos, "mouse select nahi, write test baaki");
    CHECK(!selection.select("bloody-ms68-1956-ba11", reason), "keyboard select nahi");
    CHECK(!selection.select("unknown-1234-5678", reason), "unknown select nahi");
    CHECK(!selection.view("gskill-trident-z5-neo").selectable, "RAM tick disabled dikhta hai");

    // RAM gate status badalne par bhi nahi khulta
    {
        OwnershipManager o2; DriverManager d2(o2, logger);
        SelectionManager s2(o2, d2, logger);
        auto ram = make("ram-x", "ram", CompatibilityStatus::FullySupported, true);
        s2.registerDevices({ram});
        CHECK(!s2.select("ram-x", reason), "RAM gate status se nahi khulta, Dawood ke kehne par");
    }

    // Select All / Deselect All: refused wajah ke saath, baaki chalte hain
    auto all = selection.selectAll();
    CHECK(all.changed.size() == 2 && all.refused.size() == 4,
          "select all: sirf supported select, baaki refused wajah ke saath");
    CHECK(selection.globalSyncDevices().size() == 2, "select all ke baad sync mein 2");
    auto none = selection.deselectAll();
    CHECK(none.changed.size() == 2 && selection.globalSyncDevices().empty(),
          "deselect all: sab OFF, sync khaali");

    // Category select/deselect
    auto cat = selection.selectCategory("fan");
    CHECK(cat.changed.size() == 1 && selection.isActive("fan-controller-x"),
          "category fan select");
    auto catOff = selection.deselectCategory("fan");
    CHECK(catOff.changed.size() == 1 && !selection.isActive("fan-controller-x"),
          "category fan deselect");
    auto catRam = selection.selectCategory("ram");
    CHECK(catRam.changed.empty() && catRam.refused.size() == 1,
          "category ram select refused");

    // Restore supported na ho to saaf warning, lighting off/reset nahi
    {
        OwnershipManager o3; DriverManager d3(o3, logger);
        auto m3 = std::make_shared<MockDriver>(); d3.addDriver(m3);
        SelectionManager s3(o3, d3, logger);
        s3.registerDevices({make("no-restore-x", "fan",
                                 CompatibilityStatus::FullySupported, true, false)});
        CHECK(s3.select("no-restore-x", reason), "no-restore device select");
        CHECK(s3.deselect("no-restore-x", warning) &&
              warning.find("supported nahi") != std::string::npos &&
              m3->restoreCount == 0,
              "restore unsupported par warning, restore try nahi, off/reset nahi");
    }
    // Restore fail ho to warning, deselect phir bhi mukammal
    {
        OwnershipManager o4; DriverManager d4(o4, logger);
        auto m4 = std::make_shared<MockDriver>(); m4->restoreOk = false; d4.addDriver(m4);
        SelectionManager s4(o4, d4, logger);
        s4.registerDevices({make("restore-fail-x", "fan",
                                 CompatibilityStatus::FullySupported, true)});
        s4.select("restore-fail-x", reason);
        CHECK(s4.deselect("restore-fail-x", warning) &&
              warning.find("restore nahi ho saki") != std::string::npos &&
              !s4.isActive("restore-fail-x"),
              "restore fail par warning, ownership phir bhi release");
    }

    // Selection save / last selection restore (profile roundtrip)
    selection.select("asus-board-lighting-0b05-19af", reason);
    Profile profile;
    profile.devices["asus-board-lighting-0b05-19af"].settings.brightness = 42;
    selection.saveSelection(profile);
    CHECK(profile.devices["asus-board-lighting-0b05-19af"].selected &&
          profile.devices["asus-board-lighting-0b05-19af"].settings.brightness == 42,
          "selection save, effect settings nahi chhedi");
    CHECK(!profile.devices["gskill-trident-z5-neo"].selected, "RAM profile mein OFF save");
    {
        OwnershipManager o5; DriverManager d5(o5, logger);
        SelectionManager s5(o5, d5, logger);
        s5.registerDevices(rig());
        auto rep = s5.restoreSelection(profile);
        CHECK(rep.changed.size() == 1 && s5.isActive("asus-board-lighting-0b05-19af"),
              "last selection restore active ho gayi");
    }
    // Profile mein RAM/keyboard/unknown selected ho to bhi refuse
    {
        Profile bad;
        bad.devices["gskill-trident-z5-neo"].selected = true;
        bad.devices["bloody-ms68-1956-ba11"].selected = true;
        bad.devices["ghaib-device"].selected = true;
        OwnershipManager o6; DriverManager d6(o6, logger);
        SelectionManager s6(o6, d6, logger);
        s6.registerDevices(rig());
        auto rep = s6.restoreSelection(bad);
        CHECK(rep.changed.empty() && rep.refused.size() == 3,
              "profile se RAM/keyboard/unknown select nahi hote");
    }
    // Device laga nahi: restore pending, jhooti active halat nahi
    {
        Profile p;
        p.devices["asus-board-lighting-0b05-19af"].selected = true;
        OwnershipManager o7; DriverManager d7(o7, logger);
        SelectionManager s7(o7, d7, logger);
        s7.registerDevices(rig(false));
        auto rep = s7.restoreSelection(p);
        CHECK(rep.pending.size() == 1 && !s7.isActive("asus-board-lighting-0b05-19af") &&
              s7.isDesired("asus-board-lighting-0b05-19af"),
              "absent device pending, tick yaad, active jhoot nahi");
        // Hot-plug: device wapas laga to recovery
        DetectionResult det; det.devices = rig(true); det.transportAvailable = true;
        auto hot = s7.refresh(det);
        CHECK(hot.appeared.size() == 1 && hot.recovered.size() == 1 &&
              s7.isActive("asus-board-lighting-0b05-19af"),
              "hot-plug par disconnect recovery, ownership wapas");
        // Disconnect: commands band, tick yaad
        DetectionResult gone; gone.devices = rig(false); gone.transportAvailable = true;
        auto hot2 = s7.refresh(gone);
        CHECK(hot2.disappeared.size() == 1 && !s7.isActive("asus-board-lighting-0b05-19af") &&
              s7.isDesired("asus-board-lighting-0b05-19af") && !hot2.warnings.empty(),
              "disconnect par ownership release, tick yaad, warning saaf");
    }

    // Vendor conflict: sirf wohi device read-only, baaki chalte hain,
    // vendor app band karne ka koi raasta nahi (sirf note hota hai)
    selection.select("fan-controller-x", reason);
    ConflictInfo conflict;
    conflict.application = "Motherboard Lighting Service";
    conflict.processOrService = "Motherboard Lighting Service";
    conflict.deviceId = "asus-board-lighting-0b05-19af";
    conflict.reason = "vendor ownership";
    conflict.currentOwner = "vendor";
    conflict.resolution = "Motherboard Lighting Service mein release karo ya read-only rakho";
    selection.noteConflict(conflict);
    CHECK(!selection.isActive("asus-board-lighting-0b05-19af") &&
          selection.isActive("fan-controller-x"),
          "conflict sirf usi device ko rokta hai, baaki chalte hain");
    CHECK(!selection.select("asus-board-lighting-0b05-19af", reason) &&
          reason.find("Motherboard Lighting Service") != std::string::npos,
          "conflict mein select refuse, wajah mein vendor naam");
    selection.clearConflict("asus-board-lighting-0b05-19af");
    CHECK(selection.select("asus-board-lighting-0b05-19af", reason),
          "conflict clear hone par select dobara");

    // Asal database records par bhi yahi halat (agar path diya gaya ho)
    if (argc > 1) {
        DeviceDatabase db;
        std::string err;
        CHECK(db.load(argv[1], err), "device database load");
        OwnershipManager o8; DriverManager d8(o8, logger);
        SelectionManager s8(o8, d8, logger);
        auto devices = db.devices();
        for (auto& d : devices) d.present = d.connection != "smbus";
        s8.registerDevices(devices);
        auto rep = s8.selectAll();
        CHECK(rep.changed.size() == 1 &&
              rep.changed[0] == "asus-board-lighting-0b05-19af" && rep.refused.size() == 3,
              "asal records: sirf motherboard lighting select, mouse/keyboard/RAM refused");
    }

    // UI naam generic: model naam UI par kabhi nahi (Dawood ki hidayat)
    {
        BoardLightingDriver boardLighting(nullptr);
        auto model0 = buildUiModel(selection, boardLighting.channels(), false);
        bool genericOk = true;
        for (const auto& card : model0.cards) {
            if (card.displayName.find("Glorious") != std::string::npos ||
                card.displayName.find("Bloody") != std::string::npos ||
                card.displayName.find("G.Skill") != std::string::npos ||
                card.displayName.find("Trident") != std::string::npos ||
                card.displayName.find("MS68") != std::string::npos ||
                card.displayName.find("Model O") != std::string::npos)
                genericOk = false;
        }
        CHECK(genericOk, "UI par specific model naam nahi, sirf generic");
        // Dynamic list: sirf detect hue known devices (Motherboard, Mouse,
        // Keyboard, Fans); RAM scope se bahar, unknown extra nahi dikhta.
        bool dynamicOk = model0.cards.size() == 4;
        for (const auto& card : model0.cards)
            if (!card.present || card.category == "ram" ||
                card.category == "unknown")
                dynamicOk = false;
        CHECK(dynamicOk, "ui cards sirf detect hue devices, ram/unknown hidden");
        CHECK(selection.view("glorious-model-o-258a-0036").displayName == "Mouse" &&
              selection.view("gskill-trident-z5-neo").displayName == "RAM" &&
              selection.view("bloody-ms68-1956-ba11").displayName == "Keyboard" &&
              selection.view("asus-board-lighting-0b05-19af").displayName == "Motherboard",
              "generic naam: Mouse, RAM, Keyboard, Motherboard");
        // Headers detect na hon to ek bhi header card nahi, saaf halat line
        CHECK(model0.detectedHeaderCount == 0 &&
              !model0.headersStateText.empty(),
              "headers detect na hon to ginati 0 aur saaf halat");
        int headerZones0 = 0;
        for (const auto& card : model0.cards)
            for (const auto& z : card.zones)
                if (z.key.rfind("argb", 0) == 0) ++headerZones0;
        CHECK(headerZones0 == 0, "detect na hon to fixed headers nahi dikhte");
    }
    // Headers utne hi jitne detect hon: 1 detect to 1, 4 detect to 4
    for (int n : {1, 4}) {
        BoardLightingDriver boardLighting(nullptr);
        BoardLightingProbeResult probe;
        probe.present = true; probe.discovered = true;
        probe.argbChannels = n; probe.mainboardLeds = 3;
        boardLighting.adoptProbeResult(probe);
        auto model = buildUiModel(selection, boardLighting.channels(), true);
        int headerZones = 0;
        for (const auto& card : model.cards)
            for (const auto& z : card.zones)
                if (z.key.rfind("argb", 0) == 0) ++headerZones;
        CHECK(model.detectedHeaderCount == n && headerZones == n &&
              model.headersStateText.empty(),
              n == 1 ? "1 header detect to UI mein 1 hi" : "4 headers detect to UI mein 4 hi");
    }

    std::printf(failures ? "\n%d FAILURES\n" : "\nALL STAGE 3 TESTS PASSED\n", failures);
    return failures ? 1 : 0;
}
