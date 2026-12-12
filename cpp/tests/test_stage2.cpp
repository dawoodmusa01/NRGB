// Stage 2 unit tests. Mock transport only: these prove packet shape,
// channel selection, detection honesty and refusal rules. They never
// prove hardware compatibility (spec Stage 10).
#include "urgb/aura_driver.hpp"
#include "urgb/detection.hpp"
#include "urgb/device_database.hpp"
#include "urgb/json.hpp"
#include "urgb/logger.hpp"
#include "urgb/ownership.hpp"
#include "urgb/peripheral_drivers.hpp"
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

struct MockSession : IHidSession {
    std::vector<std::vector<uint8_t>> writes;
    std::vector<std::vector<uint8_t>> replies;
    std::vector<uint8_t> featureReply;
    bool writeReport(const std::vector<uint8_t>& r, std::string&) override {
        writes.push_back(r); return true;
    }
    bool readReport(std::vector<uint8_t>& r, int, std::string&) override {
        if (replies.empty()) return false;
        r = replies.front(); replies.erase(replies.begin()); return true;
    }
    bool setFeature(const std::vector<uint8_t>&, std::string&) override { return true; }
    bool getFeature(uint8_t, size_t, std::vector<uint8_t>& r, std::string&) override {
        r = featureReply; return true;
    }
};

struct MockTransport : IHidTransport {
    std::vector<HidDeviceInfo> devices;
    std::shared_ptr<MockSession> session = std::make_shared<MockSession>();
    std::vector<HidDeviceInfo> enumerate() override { return devices; }
    std::unique_ptr<IHidSession> open(const HidDeviceInfo&, std::string&) override {
        // Hand out a view sharing the recording session via a wrapper is
        // complex; tests instead read writes through a raw pointer kept
        // alive by this transport.
        struct View : IHidSession {
            MockSession* inner;
            bool writeReport(const std::vector<uint8_t>& r, std::string& e) override {
                return inner->writeReport(r, e);
            }
            bool readReport(std::vector<uint8_t>& r, int t, std::string& e) override {
                return inner->readReport(r, t, e);
            }
            bool setFeature(const std::vector<uint8_t>& r, std::string& e) override {
                return inner->setFeature(r, e);
            }
            bool getFeature(uint8_t id, size_t s, std::vector<uint8_t>& r,
                            std::string& e) override {
                return inner->getFeature(id, s, r, e);
            }
        };
        auto view = std::make_unique<View>();
        view->inner = session.get();
        return view;
    }
};

static DeviceRecord auraRecord() {
    DeviceRecord d;
    d.id = "asus-aura-0b05-19af"; d.manufacturer = "ASUS";
    d.model = "TUF GAMING B850M-E WIFI AURA LED Controller";
    d.category = "motherboard"; d.connection = "usb-hid";
    d.vid = 0x0B05; d.pid = 0x19AF;
    d.status = CompatibilityStatus::PartiallySupported;
    d.saveRestoreSupport = true;
    return d;
}

int main(int argc, char** argv) {
    std::string err;

    // AURA packet shape (65-byte reports, report ID 0xEC)
    auto argb = auraArgbPacket(1, 0x01, {255, 0, 128});
    CHECK(argb.size() == 65 && argb[0] == 0xEC && argb[1] == 0x3B &&
          argb[2] == 1 && argb[4] == 0x01 && argb[5] == 255 && argb[7] == 128,
          "aura argb packet shape");
    auto onboard = auraOnboardColorPacket(3, {10, 20, 30});
    CHECK(onboard[1] == 0x36 && onboard[2] == 0 && onboard[3] == 0x07 &&
          onboard[5] == 10 && onboard[11] == 10, "aura onboard color packet");
    CHECK(scaleBrightness({200, 100, 50}, 50).r == 100, "brightness scaling");
    CHECK(auraEffects().size() == 15 && findAuraEffect("rainbow") &&
          !findAuraEffect("meteor"), "aura effect table honest");
    bool anyTested = false;
    for (const auto& e : auraEffects()) anyTested = anyTested || e.tested;
    CHECK(!anyTested, "no aura effect claimed tested before visual test");

    // Probe parsing: firmware + config table
    std::vector<uint8_t> fw(65, 0);
    fw[0] = 0xEC; fw[1] = 0x02;
    const char* fwText = "AULA3-AR32-0309";
    for (int i = 0; fwText[i]; ++i) fw[2 + i] = (uint8_t)fwText[i];
    std::string firmware;
    CHECK(parseAuraFirmware(fw, firmware) && firmware == fwText, "firmware parse");
    std::vector<uint8_t> cfg(65, 0);
    cfg[0] = 0xEC; cfg[1] = 0x30; cfg[4 + 0x02] = 3; cfg[4 + 0x1C] = 3;
    AuraProbeResult probe;
    CHECK(parseAuraConfigTable(cfg, probe) && probe.discovered &&
          probe.argbChannels == 3 && probe.mainboardLeds == 3, "config table parse");
    std::vector<uint8_t> badCfg(65, 0);
    badCfg[0] = 0xEC; badCfg[1] = 0x30; badCfg[4 + 0x02] = 99;
    AuraProbeResult badProbe;
    CHECK(!parseAuraConfigTable(badCfg, badProbe) && badProbe.argbChannels == 0,
          "implausible channel count rejected, ginati unknown rehti hai");

    // Mock transport with AURA + mouse + keyboard + one unknown device
    auto transport = std::make_shared<MockTransport>();
    transport->devices = {
        {"mock-aura", 0x0B05, 0x19AF, 0xFF72, 0, 65, 65, 0},
        {"mock-mouse-ctrl", 0x258A, 0x0036, 0xFF00, 0, 0, 0, 6},
        {"mock-mouse-data", 0x258A, 0x0036, 0xFF00, 0, 0, 0, 520},
        {"mock-kbd", 0x1956, 0xBA11, 0x0001, 6, 8, 0, 0},
        {"mock-unknown", 0x1234, 0x5678, 0xFF00, 0, 64, 64, 64},
    };

    // AURA driver: only selected channels written
    AuraDriver aura(transport);
    CHECK(aura.probe(auraRecord(), err), "aura accepts verified record");
    DeviceRecord stranger = auraRecord(); stranger.vid = 0x1234; stranger.pid = 0x5678;
    CHECK(!aura.probe(stranger, err), "aura refuses unknown hardware");
    CHECK(aura.channels().size() == 1,
          "probe se pehle koi header nahi dikhta, fixed ginati nahi");
    aura.adoptProbeResult(probe);  // config table se 3 headers detect hue
    aura.setSelectedChannels({"argb2"});
    EffectSettings settings; settings.effect = "static"; settings.color = {255, 0, 0};
    transport->session->writes.clear();
    CHECK(aura.apply(auraRecord(), settings, err), "aura apply selected header");
    int argbWrites = 0; bool wrongChannel = false; bool onboardWritten = false;
    for (const auto& w : transport->session->writes) {
        if (w[1] == 0x3B) { ++argbWrites; if (w[2] != 1) wrongChannel = true; }
        if (w[1] == 0x35 || w[1] == 0x36) onboardWritten = true;
    }
    CHECK(argbWrites == 1 && !wrongChannel && !onboardWritten,
          "only selected ARGB header written, others untouched");
    settings.effect = "meteor";
    CHECK(!aura.apply(auraRecord(), settings, err), "unverified effect refused");
    auto channels = aura.channels();
    CHECK(channels.size() == 4 && channels[1].detectStatus == "Connected fan or strip can't be detected",
          "headers listed, occupancy honestly undetectable");

    // Mouse: read parse, write refused (EEPROM ehtiyaat)
    std::vector<uint8_t> mouseCfg(520, 0);
    mouseCfg[53] = 1; mouseCfg[56] = 0x80;
    mouseCfg[57] = 255; mouseCfg[59] = 20; mouseCfg[58] = 30;
    MouseConfigInfo mouseInfo;
    CHECK(parseMouseConfig(mouseCfg, mouseInfo) && mouseInfo.effect == 1 &&
          mouseInfo.color.r == 255 && mouseInfo.color.g == 20 && mouseInfo.color.b == 30,
          "mouse config parse");
    GloriousMouseDriver mouse(transport);
    transport->session->featureReply = mouseCfg;
    CHECK(mouse.present() && mouse.readConfig(mouseInfo, err), "mouse config read via transport");
    DeviceRecord mouseRecord;
    mouseRecord.id = "glorious-model-o-258a-0036"; mouseRecord.vid = 0x258A;
    mouseRecord.pid = 0x0036; mouseRecord.status = CompatibilityStatus::DetectedOnly;
    CHECK(!mouse.apply(mouseRecord, EffectSettings{}, err) &&
          !GloriousMouseDriver::kWriteEnabled, "mouse write refused, test baaki");

    // Keyboard: present but unsupported, never commanded
    BloodyKeyboardDriver keyboard(transport);
    DeviceRecord kbdRecord;
    kbdRecord.id = "bloody-ms68-1956-ba11"; kbdRecord.vid = 0x1956;
    kbdRecord.pid = 0xBA11; kbdRecord.status = CompatibilityStatus::Unsupported;
    CHECK(keyboard.present() && !keyboard.apply(kbdRecord, EffectSettings{}, err),
          "keyboard detected only, command refused");

    // Detection engine against the real database file
    fs::path dbPath = argc > 1 ? argv[1] : "data/device-database.json";
    DeviceDatabase db;
    CHECK(db.load(dbPath, err), "stage2 database loads");
    CHECK(db.devices().size() == 4, "verified database stays at 4 records");
    const DeviceRecord* auraDb = db.findById("asus-aura-0b05-19af");
    CHECK(auraDb && auraDb->zones.size() == 4 && auraDb->effects.size() == 15,
          "aura zones and effects in database");
    DetectionEngine detection(db, transport);
    auto result = detection.scan();
    bool auraPresent = false, ramUnknown = false, unknownFound = false;
    for (const auto& d : result.devices) {
        if (d.id == "asus-aura-0b05-19af") auraPresent = d.present;
        if (d.category == "ram")
            ramUnknown = !d.present &&
                d.detectNote.find("Dawood ke kehne par") != std::string::npos;
        if (d.status == CompatibilityStatus::UnknownHardware && d.present)
            unknownFound = true;
    }
    CHECK(result.transportAvailable && auraPresent, "detection finds aura present");
    CHECK(ramUnknown, "RAM never probed, Dawood ki pabandi barqarar");
    CHECK(unknownFound, "unknown HID becomes UNKNOWN HARDWARE");

    // Ownership gate end-to-end: unknown/mouse/keyboard/RAM cannot select
    OwnershipManager ownership;
    for (const auto& d : result.devices) ownership.registerDevice(d);
    std::string reason;
    CHECK(ownership.select("asus-aura-0b05-19af", reason), "aura selectable");
    CHECK(!ownership.select("glorious-model-o-258a-0036", reason), "mouse not selectable yet");
    CHECK(!ownership.select("bloody-ms68-1956-ba11", reason), "keyboard not selectable");
    CHECK(!ownership.select("gskill-trident-z5-neo", reason), "RAM not selectable");
    CHECK(!ownership.select("unknown-1234-5678", reason), "unknown not selectable");

    // Research catalog: every entry UNKNOWN, none commandable
    fs::path catalogPath = dbPath.parent_path() / "research-catalog.json";
    std::ifstream in(catalogPath);
    std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    Json catalog;
    CHECK(Json::parse(text, catalog, err), "research catalog parses");
    const Json* entries = catalog.find("entries");
    bool allUnknown = entries && entries->isArray() && entries->asArray().size() >= 14;
    if (entries)
        for (const auto& e : entries->asArray()) {
            const Json* status = e.find("status");
            if (!status || status->asString() != "UNKNOWN HARDWARE") allUnknown = false;
        }
    CHECK(allUnknown, "research catalog all UNKNOWN, no fake support");

    std::printf(failures ? "\n%d FAILURES\n" : "\nALL STAGE 2 TESTS PASSED\n", failures);
    return failures ? 1 : 0;
}
