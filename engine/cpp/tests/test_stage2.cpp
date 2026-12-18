// Stage 2 unit tests. Mock transport only: these prove packet shape,
// channel selection, detection honesty and refusal rules. They never
// prove hardware compatibility (spec Stage 10).
#include "urgb/board_lighting_driver.hpp"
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

static DeviceRecord boardLightingRecord() {
    DeviceRecord d;
    d.id = "asus-board-lighting-0b05-19af"; d.manufacturer = "ASUS";
    d.model = "TUF GAMING B850M-E WIFI motherboard LED controller";
    d.category = "motherboard"; d.connection = "usb-hid";
    d.vid = 0x0B05; d.pid = 0x19AF;
    d.status = CompatibilityStatus::PartiallySupported;
    d.saveRestoreSupport = true;
    for (const auto& e : boardLightingEffects()) d.effects.push_back(e.name);
    d.brightnessSupport = true;
    d.speedSupport = true;
    d.present = true;
    return d;
}

int main(int argc, char** argv) {
    std::string err;

    // motherboard lighting packet shape (65-byte reports, report ID 0xEC): EC35 mode
    // select, EC40 direct frames (20 LEDs/packet, apply bit 0x80 on
    // the last packet only, start LED in its own byte 3).
    auto modePkt = boardLightingModePacket(0, 0xFF);
    CHECK(modePkt.size() == 65 && modePkt[0] == 0xEC && modePkt[1] == 0x35 &&
          modePkt[2] == 0 && modePkt[5] == 0xFF, "motherboard lighting direct mode packet");
    auto direct = boardLightingDirectPackets(0, 120, {255, 0, 0});
    CHECK(direct.size() == 6 && direct[0][1] == 0x40 && direct[0][2] == 0 &&
          direct[0][3] == 0 && direct[0][4] == 20 && direct[0][5] == 255 &&
          direct[1][2] == 0 && direct[1][3] == 20 &&
          direct[5][2] == 0x80 && direct[5][3] == 100 && direct[5][4] == 20,
          "motherboard lighting direct frame chunks with apply 0x80 on last packet");
    CHECK(boardLightingDirectPackets(9, 120, {255, 0, 0}).empty() &&
          boardLightingDirectPackets(0, 0, {255, 0, 0}).empty(),
          "motherboard lighting direct frame refuses invalid channel/count");
    auto effectColor = boardLightingEffectColorPacket(0x0007, {10, 20, 30});
    CHECK(effectColor[1] == 0x36 && effectColor[2] == 0 &&
          effectColor[3] == 0x07 && effectColor[5] == 10 &&
          effectColor[11] == 10, "motherboard lighting effect colour packet");
    CHECK(scaleBrightness({200, 100, 50}, 50).r == 100, "brightness scaling");
    CHECK(boardLightingEffects().size() == 20 && findBoardLightingEffect("rainbow") &&
          !findBoardLightingEffect("meteor"), "motherboard lighting effect table honest");
    bool anyTested = false;
    for (const auto& e : boardLightingEffects()) anyTested = anyTested || e.tested;
    CHECK(!anyTested, "no motherboard lighting effect claimed tested before visual test");

    // Probe parsing: firmware + config table
    std::vector<uint8_t> fw(65, 0);
    fw[0] = 0xEC; fw[1] = 0x02;
    const char* fwText = "AULA3-AR32-0309";
    for (int i = 0; fwText[i]; ++i) fw[2 + i] = (uint8_t)fwText[i];
    std::string firmware;
    CHECK(parseBoardLightingFirmware(fw, firmware) && firmware == fwText, "firmware parse");
    // Asal B850 (19AF) config table, row by row. Byte 0x02 = 3 ARGB
    // headers, byte 0x03 = 1 RGB header, byte 0x1B = 0 mainboard
    // LEDs. Har header row 78 3C ...: byte0 = ceiling 120,
    // byte1 = configured 60 (byte0 configured count nahi hai).
    std::vector<uint8_t> cfg(65, 0);
    cfg[0] = 0xEC; cfg[1] = 0x30;
    const uint8_t b850Table[] = {
        0x1E, 0x9F, 0x03, 0x01, 0x00, 0x00,
        0x78, 0x3C, 0x00, 0x01, 0x00, 0x00,
        0x78, 0x3C, 0x00, 0x01, 0x00, 0x00,
        0x78, 0x3C, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x03, 0x03,
        0x01, 0xF4, 0x00, 0x00, 0x00, 0x00,
    };
    for (size_t i = 0; i < sizeof(b850Table); ++i) cfg[4 + i] = b850Table[i];
    BoardLightingProbeResult probe;
    CHECK(parseBoardLightingConfigTable(cfg, probe) && probe.discovered &&
          probe.argbChannels == 3 && probe.rgbHeaders == 1 &&
          probe.mainboardLeds == 0 &&
          probe.headerMaxLeds == std::vector<int>({120, 120, 120}) &&
          probe.headerConfiguredLeds == std::vector<int>({60, 60, 60}),
          "B850 config table parse: max 120, configured 60");
    std::vector<uint8_t> badCfg(65, 0);
    badCfg[0] = 0xEC; badCfg[1] = 0x30; badCfg[4] = 0x1E; badCfg[5] = 0x9F; badCfg[4 + 0x02] = 99;
    BoardLightingProbeResult badProbe;
    CHECK(!parseBoardLightingConfigTable(badCfg, badProbe) && badProbe.argbChannels == 0,
          "implausible channel count rejected, ginati unknown rehti hai");

    // Mock transport with motherboard lighting + mouse + keyboard + one unknown device
    auto transport = std::make_shared<MockTransport>();
    transport->devices = {
        {"mock-board-lighting", 0x0B05, 0x19AF, 0xFF72, 0x00A1, 65, 65, 0},
        {"mock-mouse-ctrl", 0x258A, 0x0036, 0xFF00, 0, 0, 0, 6},
        {"mock-mouse-data", 0x258A, 0x0036, 0xFF00, 0, 0, 0, 520},
        {"mock-kbd", 0x1956, 0xBA11, 0x0001, 6, 8, 0, 0},
        {"mock-unknown", 0x1234, 0x5678, 0xFF00, 0, 64, 64, 64},
    };

    // motherboard lighting driver: only selected channels written
    BoardLightingDriver boardLighting(transport);
    CHECK(boardLighting.probe(boardLightingRecord(), err), "motherboard lighting accepts verified record");
    DeviceRecord stranger = boardLightingRecord(); stranger.vid = 0x1234; stranger.pid = 0x5678;
    CHECK(!boardLighting.probe(stranger, err), "motherboard lighting refuses unknown hardware");
    CHECK(boardLighting.channels().empty(),
          "probe se pehle koi channel nahi, phantom onboard bhi nahi");
    probe.firmware = "AULA3-AR32-0309";
    boardLighting.adoptProbeResult(probe);  // config table se 3 headers detect hue
    // AULA3-AR32 numbering: headers are effect channels 0,1,2 and
    // the onboard zone (absent here) would follow them at 3.
    CHECK(boardLightingEffectChannel(probe, "argb1") == 0 &&
          boardLightingEffectChannel(probe, "argb2") == 1 &&
          boardLightingEffectChannel(probe, "argb3") == 2 &&
          boardLightingEffectChannel(probe, "onboard") == 3 &&
          boardLightingDirectChannel("argb1") == 0 && boardLightingDirectChannel("onboard") == 4,
          "AR32 effect channels are per header, direct per header");
    {
        BoardLightingProbeResult other = probe;
        other.firmware = "AULA3-AR36-0101";
        other.mainboardLeds = 5;
        CHECK(boardLightingEffectChannel(other, "onboard") == 0 &&
              boardLightingEffectChannel(other, "argb1") == 1 &&
              boardLightingEffectChannel(other, "argb3") == 3,
              "non-AR32: onboard channel 0, headers follow");
        other.mainboardLeds = 0;
        CHECK(boardLightingEffectChannel(other, "argb1") == 0 &&
              boardLightingEffectChannel(other, "argb3") == 2,
              "non-AR32 without onboard: headers start at 0");
    }
    boardLighting.setSelectedChannels({"argb2"});
    EffectSettings settings; settings.effect = "static"; settings.color = {255, 0, 0};
    transport->session->writes.clear();
    CHECK(boardLighting.apply(boardLightingRecord(), settings, err), "motherboard lighting apply selected header");
    // Static red on Header 2: Gen1 select, EC35 on Header 2's own
    // AR32 effect channel 1 mode 0x01, EC36 mask bit1 red slot 1.
    // No direct frame, no other header touched, and no EC3F: that is
    // the explicit board-memory save, never part of ordinary apply.
    {
        auto& w = transport->session->writes;
        CHECK(w.size() == 3 && w[0][1] == 0x52 && w[1][1] == 0x35 &&
              w[1][2] == 1 && w[1][5] == 0x01 && w[2][1] == 0x36 &&
              w[2][2] == 0 && w[2][3] == 0x02 && w[2][8] == 255 &&
              w[2][5] == 0,
              "static uses firmware effect + mask slot, no EC3F save");
    }
    // Resize: direct frames follow the user-set LED count. Resize se
    // pehle count controller-configured 60 ko mirror karta hai;
    // ceiling headerMaxLeds = 120 hai.
    CHECK(boardLighting.headerLedCount("argb1") == 60 &&
          boardLighting.setHeaderLedCount("argb1", 30) &&
          boardLighting.headerLedCount("argb1") == 30 &&
          boardLighting.headerLedCount("argb2") == 60 &&
          !boardLighting.setHeaderLedCount("argb1", 121) &&
          !boardLighting.setHeaderLedCount("argb9", 30),
          "header resize within ceiling only");
    boardLighting.setSelectedChannels({"argb1"});
    settings.effect = "direct";
    transport->session->writes.clear();
    CHECK(boardLighting.apply(boardLightingRecord(), settings, err), "direct applies");
    {
        auto& w = transport->session->writes;
        int directWrites = 0;
        for (auto& pkt : w) if (pkt[1] == 0x40) ++directWrites;
        CHECK(w.size() == 4 && w[0][1] == 0x52 && w[1][1] == 0x35 &&
              w[1][2] == 0 && w[1][5] == 0xFF && directWrites == 2 &&
              w[2][2] == 0 && w[2][3] == 0 && w[2][4] == 20 &&
              w[3][2] == 0x80 && w[3][3] == 20 && w[3][4] == 10,
              "direct mode select then resized frames, apply 0x80 last");
    }

    // Rainbow on Header 1 (v1.1.0): streamed software renderer --
    // Gen1, EC35 channel 0 direct 0xFF, then EC40 frames. No EC36,
    // no firmware mode 0x05 (it cannot take speed/brightness), no
    // EC3F save. Restore remains the firmware-rainbow path.
    boardLighting.setSelectedChannels({"argb1"});
    settings.effect = "rainbow";
    transport->session->writes.clear();
    CHECK(boardLighting.apply(boardLightingRecord(), settings, err) && boardLighting.streaming(),
          "motherboard lighting rainbow effect applies to Header 1");
    boardLighting.stopStreaming();
    {
        auto& w = transport->session->writes;
        bool clean = w.size() >= 4 && w[0][1] == 0x52 &&
                     w[1][1] == 0x35 && w[1][2] == 0 &&
                     w[1][5] == 0xFF && w[2][1] == 0x40;
        for (auto& pkt : w)
            if (pkt[1] == 0x36 || pkt[1] == 0x3F ||
                (pkt[1] == 0x35 && pkt[5] == 0x05))
                clean = false;
        CHECK(clean,
              "rainbow streams EC35 direct + EC40, no EC36/EC3F");
    }

    // Restore with onboard (0 LEDs) + argb1 selected: onboard zone
    // is skipped, Header 1 gets rainbow. Unselected headers are
    // never overwritten; never EC3F.
    boardLighting.setSelectedChannels({"onboard", "argb1"});
    transport->session->writes.clear();
    CHECK(boardLighting.restore(boardLightingRecord(), err), "motherboard lighting restore applies");
    {
        auto& w = transport->session->writes;
        CHECK(w.size() == 3 && w[0][1] == 0x52 && w[1][1] == 0x35 &&
              w[1][2] == 0 && w[1][5] == 0x05 && w[2][1] == 0x36 &&
              w[2][3] == 0x01,
              "restore skips empty onboard, rainbows Header 1 only");
    }

    // EC3F 0x55 sirf explicit saveToBoard() se jata hai (Gen1 first).
    transport->session->writes.clear();
    CHECK(boardLighting.saveToBoard(boardLightingRecord(), err), "explicit save to board");
    {
        auto& w = transport->session->writes;
        CHECK(w.size() == 2 && w[0][1] == 0x52 && w[1][0] == 0xEC &&
              w[1][1] == 0x3F && w[1][2] == 0x55,
              "saveToBoard sends Gen1 then exactly one EC3F 55");
    }

    settings.effect = "meteor";
    CHECK(!boardLighting.apply(boardLightingRecord(), settings, err), "unverified effect refused");
    auto channels = boardLighting.channels();
    CHECK(channels.size() == 3 && channels[0].key == "argb1" &&
          channels[0].detectStatus == "Connected fan or strip can't be detected",
          "0 onboard LEDs: sirf 3 headers, phantom onboard zone nahi");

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
    const DeviceRecord* boardLightingDb = db.findById("asus-board-lighting-0b05-19af");
    CHECK(boardLightingDb && boardLightingDb->zones.size() == 4 && boardLightingDb->effects.size() == 27 /* v1.1.0 universal effects added */,
          "motherboard lighting zones and effects in database");
    DetectionEngine detection(db, transport);
    auto result = detection.scan();
    bool boardLightingPresent = false, ramUnknown = false, unknownFound = false;
    for (const auto& d : result.devices) {
        if (d.id == "asus-board-lighting-0b05-19af") boardLightingPresent = d.present;
        if (d.category == "ram")
            ramUnknown = !d.present &&
                d.detectNote.find("test pending") != std::string::npos;
        if (d.status == CompatibilityStatus::UnknownHardware && d.present)
            unknownFound = true;
    }
    CHECK(result.transportAvailable && boardLightingPresent, "detection finds motherboard lighting present");
    CHECK(ramUnknown, "RAM never probed, restriction intact");
    CHECK(unknownFound, "unknown HID becomes UNKNOWN HARDWARE");

    // Ownership gate end-to-end: unknown/mouse/keyboard/RAM cannot select
    OwnershipManager ownership;
    for (const auto& d : result.devices) ownership.registerDevice(d);
    std::string reason;
    CHECK(ownership.select("asus-board-lighting-0b05-19af", reason), "motherboard lighting selectable");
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
