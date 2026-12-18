// Unit tests with mock devices only. Mocks prove core logic, never
// hardware compatibility (spec Stage 10).
#include "urgb/config.hpp"
#include "urgb/device_database.hpp"
#include "urgb/driver.hpp"
#include "urgb/effects.hpp"
#include "urgb/json.hpp"
#include "urgb/logger.hpp"
#include "urgb/ownership.hpp"
#include <cstdio>
#include <filesystem>
#include <fstream>

static int failures = 0;
#define CHECK(cond, name) do { \
    if (cond) std::printf("PASS %s\n", name); \
    else { std::printf("FAIL %s\n", name); ++failures; } \
} while (0)

using namespace urgb;
namespace fs = std::filesystem;

struct MockDriver : IDriver {
    bool fail = false;
    bool throwOnce = false;
    int applies = 0;
    std::string name() const override { return "mock"; }
    bool probe(const DeviceRecord& d, std::string&) override { return d.id == "mock-1"; }
    bool apply(const DeviceRecord&, const EffectSettings&, std::string& error) override {
        if (throwOnce) { throwOnce = false; throw std::runtime_error("boom"); }
        if (fail) { error = "mock failure"; return false; }
        ++applies; return true;
    }
    bool restore(const DeviceRecord&, std::string&) override { return true; }
};

static DeviceRecord mockDevice(CompatibilityStatus status) {
    DeviceRecord d;
    d.id = "mock-1"; d.manufacturer = "Mock"; d.model = "Mock RGB";
    d.category = "fan"; d.connection = "usb-hid";
    d.effects = {"static", "rainbow"};
    d.saveRestoreSupport = true;
    d.present = true;
    d.status = status;
    return d;
}

int main() {
    // JSON roundtrip + malformed rejection
    Json parsed; std::string err;
    CHECK(Json::parse(R"({"a":[1,2.5,"x\n",true,null],"b":{"c":"#fff"}})", parsed, err),
          "json parse");
    CHECK(parsed.find("b") && parsed.find("b")->find("c")->asString() == "#fff", "json nested");
    Json again;
    CHECK(Json::parse(parsed.dump(2), again, err), "json roundtrip");
    CHECK(!Json::parse("{bad json", again, err), "json malformed rejected");
    CHECK(!Json::parse("{} trailing", again, err), "json trailing rejected");

    // Profile save/load, atomic backup, corruption recovery
    fs::path dir = fs::temp_directory_path() / "urgb-stage1-tests";
    fs::remove_all(dir);
    ProfileManager profiles(dir);
    Profile p; p.name = "Default";
    p.devices["mock-1"] = {true, {"rainbow", {10, 20, 30}, 80, 40, "forward"}};
    CHECK(profiles.save(p, err), "profile save");
    Profile loaded; bool recovered = false;
    CHECK(profiles.load("Default", loaded, err, recovered) && !recovered &&
          loaded.devices["mock-1"].selected &&
          loaded.devices["mock-1"].settings.color.g == 20, "profile load");
    p.devices["mock-1"].settings.brightness = 55;
    CHECK(profiles.save(p, err), "profile save again (backup made)");
    { std::ofstream bad(dir / "Default.json"); bad << "{corrupt"; }
    CHECK(profiles.load("Default", loaded, err, recovered) && recovered &&
          loaded.devices["mock-1"].settings.brightness == 80,
          "profile corruption recovers backup");
    Profile invalid; invalid.devices["x"] = {true, {"static", {0,0,0}, 500, 0, "forward"}};
    CHECK(!profiles.validate(invalid, err), "profile validation rejects range");

    // Config save/load
    ConfigManager config(dir / "config.json");
    AppConfig cfg; cfg.activeProfile = "Gaming";
    CHECK(config.save(cfg, err), "config save");
    AppConfig cfgLoaded;
    CHECK(config.load(cfgLoaded, err, recovered) && cfgLoaded.activeProfile == "Gaming",
          "config load");

    // Ownership: select/deselect, unknown never, conflict read-only
    OwnershipManager ownership;
    ownership.registerDevice(mockDevice(CompatibilityStatus::PartiallySupported));
    DeviceRecord unknown = mockDevice(CompatibilityStatus::UnknownHardware);
    unknown.id = "unknown-1";
    ownership.registerDevice(unknown);
    std::string reason, warning;
    CHECK(!ownership.select("unknown-1", reason), "unknown device cannot be selected");
    CHECK(ownership.select("mock-1", reason) && ownership.mayWrite("mock-1"),
          "supported device selects and may write");
    CHECK(ownership.deselect("mock-1", warning) && !ownership.mayWrite("mock-1"),
          "deselect stops writes immediately");
    ownership.setConflict({"Motherboard Lighting Service", "Motherboard Lighting Service", "mock-1",
                           "vendor owns device", "vendor",
                           "release ownership in Motherboard Lighting Service or stay read-only"});
    CHECK(!ownership.select("mock-1", reason) && ownership.hasConflict("mock-1"),
          "vendor conflict blocks select, device-level only");
    ownership.clearConflict("mock-1");
    CHECK(ownership.select("mock-1", reason), "select works after conflict clears");
    std::vector<std::string> refused;
    ownership.deselectAll();
    ownership.selectAll(refused);
    CHECK(ownership.isSelected("mock-1") && refused.size() == 1,
          "select all skips refused devices");
    CHECK(knownVendorApps().size() >= 8, "vendor conflict list present");

    // Driver manager: ownership gate + crash isolation
    Logger logger;
    DriverManager drivers(ownership, logger);
    auto mock = std::make_shared<MockDriver>();
    drivers.addDriver(mock);
    EffectSettings settings;
    CHECK(drivers.apply(mockDevice(CompatibilityStatus::PartiallySupported), settings, err) &&
          mock->applies == 1, "driver apply through ownership gate");
    ownership.deselectAll();
    CHECK(!drivers.apply(mockDevice(CompatibilityStatus::PartiallySupported), settings, err),
          "driver write refused when deselected");
    ownership.select("mock-1", reason);
    mock->throwOnce = true;
    CHECK(!drivers.apply(mockDevice(CompatibilityStatus::PartiallySupported), settings, err),
          "driver exception isolated, no crash");

    // Effects validation + hex color
    DeviceRecord dev = mockDevice(CompatibilityStatus::PartiallySupported);
    EffectSettings bad; bad.effect = "meteor"; bad.brightness = 250;
    CHECK(!validateSettings(dev, bad, err) && bad.brightness == 100,
          "unverified effect rejected, brightness clamped");
    RgbColor color;
    CHECK(parseHexColor("#7c3aed", color) && color.r == 0x7c && color.b == 0xed,
          "hex color parse");
    CHECK(!parseHexColor("xyz", color), "hex color rejects garbage");
    CHECK(effectCatalogue().size() == 15, "effect catalogue complete");

    // Device database schema + statuses
    DeviceDatabase db;
    fs::path dbFile = dir / "db.json";
    { std::ofstream out(dbFile); out <<
        R"({"devices":[{"id":"a","manufacturer":"ASUS","model":"motherboard lighting","category":"motherboard",)"
        R"("connection":"usb-hid","vid":"0x0B05","pid":"0x19AF","status":"PARTIALLY SUPPORTED",)"
        R"("effects":["static"],"zoneCount":4,"driverVersion":"test-1"}]})"; }
    CHECK(db.load(dbFile, err) && db.findByVidPid(0x0B05, 0x19AF) &&
          mayReceiveCommands(db.devices()[0].status), "database load + vid/pid lookup");
    { std::ofstream out(dbFile); out << R"({"devices":[{"id":"b","status":"SUPPORTED-ish"}]})"; }
    CHECK(!db.load(dbFile, err), "database rejects invented status");

    fs::remove_all(dir);
    std::printf(failures ? "\n%d FAILURES\n" : "\nALL TESTS PASSED\n", failures);
    return failures ? 1 : 0;
}
