// Simulation tests: a fake motherboard lighting controller records every packet.
// These prove packet shape, selection rules and refusal behaviour
// without hardware. They never prove real fan colour or full light;
// that still needs a supervised test on the real PC.
#include "urgb/board_lighting_driver.hpp"
#include "urgb/streaming.hpp"
#include "urgb/effects_engine.hpp"
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

static int checks = 0;
static int failures = 0;
#define CHECK(cond, name) do { \
    ++checks; \
    if (cond) std::printf("PASS %s\n", name); \
    else { std::printf("FAIL %s\n", name); ++failures; } \
} while (0)

using namespace urgb;

struct FakeSession : IHidSession {
    std::vector<std::vector<uint8_t>> writes;
    int failOnWrite = -1;  // 0-based write index that fails once
    bool writeReport(const std::vector<uint8_t>& r, std::string& e) override {
        if ((int)writes.size() == failOnWrite) {
            e = "simulated write failure";
            return false;
        }
        writes.push_back(r);
        return true;
    }
    bool readReport(std::vector<uint8_t>&, int, std::string&) override {
        return false;
    }
    bool setFeature(const std::vector<uint8_t>&, std::string&) override {
        return true;
    }
    bool getFeature(uint8_t, size_t, std::vector<uint8_t>& r,
                    std::string&) override {
        r.clear();
        return true;
    }
};

struct FakeTransport : IHidTransport {
    std::shared_ptr<FakeSession> session = std::make_shared<FakeSession>();
    std::vector<HidDeviceInfo> enumerate() override {
        HidDeviceInfo info;
        info.path = "fake-motherboard lighting";
        info.vid = 0x0B05;
        info.pid = 0x19AF;
        info.usagePage = 0xFF72;
        info.usage = 0x00A1;
        return {info};
    }
    std::unique_ptr<IHidSession> open(const HidDeviceInfo&,
                                      std::string&) override {
        struct View : IHidSession {
            FakeSession* inner;
            bool writeReport(const std::vector<uint8_t>& r,
                             std::string& e) override {
                return inner->writeReport(r, e);
            }
            bool readReport(std::vector<uint8_t>& r, int t,
                            std::string& e) override {
                return inner->readReport(r, t, e);
            }
            bool setFeature(const std::vector<uint8_t>& r,
                            std::string& e) override {
                return inner->setFeature(r, e);
            }
            bool getFeature(uint8_t id, size_t s,
                            std::vector<uint8_t>& r,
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
    d.id = "asus-board-lighting-0b05-19af";
    d.manufacturer = "ASUS";
    d.model = "motherboard LED controller";
    d.category = "motherboard";
    d.connection = "usb-hid";
    d.vid = 0x0B05;
    d.pid = 0x19AF;
    d.status = CompatibilityStatus::PartiallySupported;
    for (const auto& e : boardLightingEffects()) d.effects.push_back(e.name);
    d.brightnessSupport = true;
    d.speedSupport = true;
    d.saveRestoreSupport = true;
    d.present = true;
    return d;
}

static BoardLightingProbeResult fakeProbe() {
    BoardLightingProbeResult p;
    p.present = true;
    p.discovered = true;
    p.firmware = "AULA3-AR32-0309";
    p.argbChannels = 3;
    p.rgbHeaders = 1;
    p.mainboardLeds = 0;
    p.headerMaxLeds = {120, 120, 120};
    p.headerConfiguredLeds = {60, 60, 60};
    return p;
}

int main() {
    // Every catalogue effect (v1.1.0): Gen1 first, mode packet on
    // Header 1's AR32 channel 0, never EC3F on ordinary apply.
    // Streamed effects send EC35 direct 0xFF + EC40 frames and no
    // EC36; firmware effects send their mode byte + EC36 (zero
    // colour when colourless); direct sends frames, no EC36.
    for (const auto& effect : boardLightingEffects()) {
        auto transport = std::make_shared<FakeTransport>();
        BoardLightingDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"argb1"});
        EffectSettings s;
        s.effect = effect.name;
        s.color = {255, 0, 0};
        std::string err;
        bool ok = driver.apply(boardLightingRecord(), s, err);
        bool streamed = effectStreams(s);
        bool wasStreaming = driver.streaming();
        driver.stopStreaming();
        const auto& w = transport->session->writes;
        uint8_t expectedMode = streamed ? 0xFF : effect.mode;
        bool shape = ok && w.size() >= 2 && w[0][1] == 0x52 &&
                     w[1][0] == 0xEC && w[1][1] == 0x35 &&
                     w[1][2] == 0 && w[1][5] == expectedMode &&
                     wasStreaming == streamed;
        bool noSave = true;
        bool colorPacket = false;
        bool framePacket = false;
        for (const auto& p : w) {
            if (p[1] == 0x3F) noSave = false;
            if (p[1] == 0x36) colorPacket = true;
            if (p[1] == 0x40) framePacket = true;
        }
        bool direct = std::string(effect.name) == "direct";
        bool colorRule = (direct || streamed) ? !colorPacket
                                              : colorPacket;
        bool frameRule = (direct || streamed) ? framePacket
                                              : !framePacket;
        std::string name = std::string("effect ") + effect.name;
        CHECK(shape && noSave && colorRule && frameRule, name.c_str());
    }

    // Static red lands in Header 2's own slot, mask bit 1 only.
    {
        auto transport = std::make_shared<FakeTransport>();
        BoardLightingDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"argb2"});
        EffectSettings s;
        s.effect = "static";
        s.color = {255, 0, 0};
        std::string err;
        bool ok = driver.apply(boardLightingRecord(), s, err);
        const auto& w = transport->session->writes;
        CHECK(ok && w.size() == 3 && w[2][1] == 0x36 && w[2][3] == 0x02 &&
                  w[2][8] == 255 && w[2][5] == 0,
              "static colour in selected header slot only");
    }

    // Per-header colours: Header 1 red, Header 3 blue, each zone
    // gets its own EC35 + EC36 in its own slot.
    {
        auto transport = std::make_shared<FakeTransport>();
        BoardLightingDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"argb1", "argb3"});
        CHECK(driver.setHeaderColor("argb1", {255, 0, 0}, 100) &&
                  driver.setHeaderColor("argb3", {0, 0, 255}, 100) &&
                  !driver.setHeaderColor("argb9", {0, 0, 0}, 100),
              "per-header colour set with bounds");
        EffectSettings s;
        s.effect = "static";
        s.color = {0, 255, 0};
        std::string err;
        bool ok = driver.apply(boardLightingRecord(), s, err);
        const auto& w = transport->session->writes;
        // Gen1, EC35 ch0, EC36 mask 0x01 slot0 red, EC35 ch2,
        // EC36 mask 0x04 slot2 blue.
        CHECK(ok && w.size() == 5 && w[1][2] == 0 && w[2][3] == 0x01 &&
                  w[2][5] == 255 && w[2][7] == 0 && w[3][2] == 2 &&
                  w[4][3] == 0x04 && w[4][11] == 0 && w[4][13] == 255,
              "per-header colours in their own slots");
        driver.clearHeaderColor("argb1");
        RgbColor out;
        CHECK(!driver.headerColor("argb1", out) &&
                  driver.headerColor("argb3", out) && out.b == 255,
              "clearing a header colour override");
    }

    // Deselect means no command at all (never RGB off).
    {
        auto transport = std::make_shared<FakeTransport>();
        BoardLightingDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({});
        EffectSettings s;
        s.effect = "static";
        std::string err;
        bool ok = driver.apply(boardLightingRecord(), s, err);
        CHECK(!ok && transport->session->writes.empty(),
              "no selection sends no packet");
    }

    // LED count resize: bounds follow the header ceiling.
    {
        auto transport = std::make_shared<FakeTransport>();
        BoardLightingDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        CHECK(driver.headerLedCount("argb1") == 60 &&
                  driver.setHeaderLedCount("argb1", 120) &&
                  driver.headerLedCount("argb1") == 120 &&
                  !driver.setHeaderLedCount("argb1", 121) &&
                  !driver.setHeaderLedCount("argb1", 0),
              "LED count resize within ceiling");
    }

    // Per-LED direct frame: 45 LEDs -> 3 packets, apply bit last only,
    // colours keep their order across chunk boundaries.
    {
        std::vector<RgbColor> frame;
        for (int i = 0; i < 45; ++i)
            frame.push_back({(uint8_t)i, (uint8_t)(255 - i), 7});
        auto packets = boardLightingDirectFramePackets(0, frame);
        CHECK(packets.size() == 3 && packets[0][2] == 0 &&
                  packets[1][2] == 0 && packets[2][2] == 0x80 &&
                  packets[1][3] == 20 && packets[1][5] == 20 &&
                  packets[2][4] == 5 && packets[2][5] == 40,
              "per-LED frame chunking and apply bit");
        CHECK(boardLightingDirectFramePackets(9, frame).empty() &&
                  boardLightingDirectFramePackets(0, {}).empty(),
              "per-LED frame refuses invalid input");
    }

    // Restore skips the empty onboard zone; Header 1 gets Gen1 +
    // rainbow EC35 + zero-colour EC36, never a save.
    {
        auto transport = std::make_shared<FakeTransport>();
        BoardLightingDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"onboard", "argb1"});
        std::string err;
        bool ok = driver.restore(boardLightingRecord(), err);
        const auto& w = transport->session->writes;
        bool clean = ok && w.size() == 3 && w[0][1] == 0x52 &&
                     w[1][1] == 0x35 && w[1][2] == 0 && w[1][5] == 0x05 &&
                     w[2][1] == 0x36 && w[2][3] == 0x01;
        CHECK(clean, "restore skips empty onboard, rainbows header");
    }

    // Save to board is explicit-only: Gen1 + one EC3F 55 packet.
    {
        auto transport = std::make_shared<FakeTransport>();
        BoardLightingDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        std::string err;
        bool ok = driver.saveToBoard(boardLightingRecord(), err);
        const auto& w = transport->session->writes;
        CHECK(ok && w.size() == 2 && w[0][1] == 0x52 &&
                  w[1][1] == 0x3F && w[1][2] == 0x55,
              "explicit save to board memory");
    }

    // A write failure stops the apply: no retry, error reported.
    {
        auto transport = std::make_shared<FakeTransport>();
        transport->session->failOnWrite = 1;
        BoardLightingDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"argb1", "argb2", "argb3"});
        EffectSettings s;
        s.effect = "static";
        std::string err;
        bool ok = driver.apply(boardLightingRecord(), s, err);
        CHECK(!ok && !err.empty() &&
                  transport->session->writes.size() == 1,
              "write failure stops without retry");
    }

    // Half brightness halves the sent colour.
    {
        auto transport = std::make_shared<FakeTransport>();
        BoardLightingDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"argb1"});
        EffectSettings s;
        s.effect = "static";
        s.color = {200, 100, 50};
        s.brightness = 50;
        std::string err;
        bool ok = driver.apply(boardLightingRecord(), s, err);
        const auto& w = transport->session->writes;
        CHECK(ok && w.size() == 3 && w[2][5] == 100 && w[2][6] == 50 &&
                  w[2][7] == 25,
              "brightness scales colour before sending");
    }

    // Dawood's board case: onboard 0 LEDs selected together with
    // all 3 headers. Side-effect check: apply must succeed, mode
    // packets go to AR32 header channels 0,1,2 only (never the
    // absent onboard channel 3), Gen1 exactly once, no EC3F save,
    // nothing that could leave fans half-lit or stuck.
    {
        auto transport = std::make_shared<FakeTransport>();
        BoardLightingDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"onboard", "argb1", "argb2", "argb3"});
        EffectSettings s;
        s.effect = "static";
        s.color = {255, 0, 0};
        std::string err;
        bool ok = driver.apply(boardLightingRecord(), s, err);
        const auto& w = transport->session->writes;
        int gen1 = 0, modes = 0;
        bool clean = ok && w.size() == 7;
        for (const auto& pkt : w) {
            if (pkt[1] == 0x52) ++gen1;
            if (pkt[1] == 0x3F) clean = false;
            if (pkt[1] == 0x35) {
                ++modes;
                if (pkt[2] > 2) clean = false;
            }
        }
        CHECK(clean && gen1 == 1 && modes == 3 &&
                  w[1][2] == 0 && w[3][2] == 1 && w[5][2] == 2,
              "onboard 0 + 3 headers: headers only, no side effects");
    }

    // Direct at the configured 60 LEDs: frames cover all 60 (not
    // half), apply bit only on the final packet.
    {
        auto transport = std::make_shared<FakeTransport>();
        BoardLightingDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"argb1"});
        EffectSettings s;
        s.effect = "direct";
        s.color = {0, 255, 0};
        std::string err;
        bool ok = driver.apply(boardLightingRecord(), s, err);
        const auto& w = transport->session->writes;
        int leds = 0, applies = 0;
        for (const auto& pkt : w)
            if (pkt[1] == 0x40) {
                leds += pkt[4];
                if (pkt[2] & 0x80) ++applies;
            }
        CHECK(ok && leds == 60 && applies == 1,
              "direct covers all 60 LEDs, one apply bit");
    }

    // Capability metadata (v1.1.0): speed is real where the
    // software renderer runs (rainbow/spectrum stream), never
    // claimed for static/off/music; colourless modes get no
    // per-header colour; brightness applies except off/music.
    {
        auto rainbow = boardLightingEffectCapabilities("rainbow");
        auto spectrum = boardLightingEffectCapabilities("spectrum-cycle");
        auto statik = boardLightingEffectCapabilities("static");
        auto direct = boardLightingEffectCapabilities("direct");
        auto unknown = boardLightingEffectCapabilities("no-such-effect");
        CHECK(rainbow.known && !rainbow.usesColor &&
                  rainbow.brightnessApplies && rainbow.speedVerified &&
                  rainbow.streamed && !rainbow.hardwareSide &&
                  spectrum.brightnessApplies && spectrum.streamed &&
                  !boardLightingEffectCapabilities("off").brightnessApplies &&
                  !boardLightingEffectCapabilities("music").speedVerified &&
                  !rainbow.perHeaderColor &&
                  statik.usesColor && statik.perHeaderColor &&
                  statik.hardwareSide && !statik.speedVerified &&
                  !direct.hardwareSide && !unknown.known,
              "effect capability metadata is honest");
    }

    std::printf("simulation checks: %d, failures: %d\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
