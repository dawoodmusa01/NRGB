// Streaming renderer + worker + command queue tests (v1.1.0).
// A thread-safe fake motherboard lighting controller records packets; these prove
// renderer distinctness, frame lifecycle and queue semantics
// without hardware -- never real fan colour or timing on the
// owner's PC, which stays NOT VERIFIED until his Apply test.
#include "urgb/board_lighting_driver.hpp"
#include "urgb/backend_profiles.hpp"
#include "urgb/driver.hpp"
#include "urgb/effects.hpp"
#include "urgb/logger.hpp"
#include "urgb/ownership.hpp"
#include "urgb/selection.hpp"
#include "urgb/streaming.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

static int checks = 0;
static int failures = 0;
#define CHECK(cond, name) do { \
    ++checks; \
    if (cond) std::printf("PASS %s\n", name); \
    else { std::printf("FAIL %s\n", name); ++failures; } \
} while (0)

using namespace urgb;
namespace fs = std::filesystem;

struct FakeSession : IHidSession {
    mutable std::mutex mutex;
    std::vector<std::vector<uint8_t>> writes;
    std::vector<std::vector<uint8_t>> readQueue;
    std::atomic<int> failAfter{-1};  // writes allowed before failing
    std::atomic<int> writeCount{0};
    std::atomic<int> delayAfterWrites{-1};  // slow-HID simulation
    std::atomic<int> delayMs{0};

    bool writeReport(const std::vector<uint8_t>& r,
                     std::string& error) override {
        int n = ++writeCount;
        if (delayAfterWrites.load() >= 0 &&
            n > delayAfterWrites.load() && delayMs.load() > 0)
            std::this_thread::sleep_for(
                std::chrono::milliseconds(delayMs.load()));
        if (failAfter.load() >= 0 && n > failAfter.load()) {
            error = "fake HID write failed";
            return false;
        }
        std::lock_guard<std::mutex> lock(mutex);
        writes.push_back(r);
        // Answer identity probes like the real controller shape.
        if (r.size() > 1 && r[1] == 0x82) {
            std::vector<uint8_t> resp(65, 0);
            resp[0] = 0xEC; resp[1] = 0x02;
            const char* fw = "AULA3-AR32-0309";
            for (int i = 0; fw[i]; ++i) resp[2 + i] = (uint8_t)fw[i];
            readQueue.push_back(resp);
        } else if (r.size() > 1 && r[1] == 0xB0) {
            std::vector<uint8_t> resp(65, 0);
            resp[0] = 0xEC; resp[1] = 0x30;
            resp[4] = 0x1E; resp[5] = 0x9F;  // table magic
            resp[4 + 0x02] = 3;              // ARGB headers
            resp[4 + 0x03] = 1;              // 12V headers
            resp[4 + 0x1B] = 0;              // onboard LEDs
            for (int i = 0; i < 3; ++i) {
                resp[4 + 6 + i * 6] = 120;   // ceiling
                resp[4 + 6 + i * 6 + 1] = 60;  // configured
            }
            readQueue.push_back(resp);
        }
        return true;
    }
    bool readReport(std::vector<uint8_t>& r, int,
                    std::string&) override {
        std::lock_guard<std::mutex> lock(mutex);
        if (readQueue.empty()) return false;
        r = readQueue.front();
        readQueue.erase(readQueue.begin());
        return true;
    }
    bool setFeature(const std::vector<uint8_t>&, std::string&) override {
        return true;
    }
    bool getFeature(uint8_t, size_t, std::vector<uint8_t>& r,
                    std::string&) override {
        r.clear();
        return true;
    }
    std::vector<std::vector<uint8_t>> snapshot() const {
        std::lock_guard<std::mutex> lock(mutex);
        return writes;
    }
    size_t count() const {
        std::lock_guard<std::mutex> lock(mutex);
        return writes.size();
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
    d.effects.push_back("custom");
    d.effects.push_back("custom-rainbow");
    d.effects.push_back("multi-colour");
    d.effects.push_back("comet");
    d.effects.push_back("gradient");
    d.effects.push_back("color-cycle");
    d.effects.push_back("per-led");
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

static EffectSettings settingsFor(const std::string& effect) {
    EffectSettings s;
    s.effect = effect;
    s.color = {160, 32, 240};
    s.brightness = 100;
    s.speed = 50;
    s.customStops = {{255, 0, 0}, {0, 0, 255}};
    return s;
}

static std::vector<RgbColor> frameFor(const std::string& effect,
                                      double phase = 0.0,
                                      int leds = 60) {
    StreamChannel channel;
    channel.ledCount = leds;
    channel.colour = {160, 32, 240};
    return renderStreamFrame(settingsFor(effect), channel, phase);
}

static bool framesEqual(const std::vector<RgbColor>& a,
                        const std::vector<RgbColor>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (a[i].r != b[i].r || a[i].g != b[i].g || a[i].b != b[i].b)
            return false;
    return true;
}

int main() {
    // --- colour math: saturation/illumination removed, ignored ---
    {
        RgbColor purple{160, 32, 240};
        // Any old saturation/illumination value is ignored: the
        // picked colour goes out exactly as picked.
        for (auto [sat, illum] : {std::pair{100, 50}, {0, 0}, {0, 100},
                                  {50, 75}, {100, 100}}) {
            RgbColor out = adjustSaturationIllumination(purple, sat, illum);
            CHECK(out.r == 160 && out.g == 32 && out.b == 240,
                  "colour: old sat/illum fields ignored, identity");
        }
    }

    // --- calibrated swatches (frontend list must match exactly) ---
    {
        const auto& swatches = calibratedSwatches();
        bool ok = swatches.size() == 8;
        const char* expected[] = {"#ff0000", "#ff7a00", "#ffd400",
                                  "#00e65c", "#00e5ff", "#0057ff",
                                  "#a020f0", "#ff4fa3"};
        for (size_t i = 0; i < swatches.size() && i < 8; ++i)
            if (std::string(swatches[i].hex) != expected[i]) ok = false;
        CHECK(ok, "swatches: calibrated palette pinned");
        // Purple is asal purple: hue in the purple band, red and
        // blue both present, green low -- not electric violet-blue.
        RgbColor purple = swatches[6].color;
        double hue = rgbToHsv(purple).h;
        CHECK(std::string(swatches[6].name) == "Purple" &&
                  hue > 260 && hue < 295 && purple.r > 100 &&
                  purple.b > 200 && purple.g < 80,
              "swatches: purple is real purple");
        RgbColor gained = applyRendererGain({255, 255, 255});
        CHECK(gained.r == 255 && gained.g == 255 && gained.b == 255,
              "colour: renderer gain identity (exact colour)");
    }

    // --- Advanced Colour Engine (OKLCH) ---
    {
        EffectSettings neutral;
        RgbColor purple{160, 32, 240};
        CHECK(applyColourEngine(purple, neutral) == purple,
              "engine: neutral is identity");
        // Round-trip through OKLCH stays within a couple of counts.
        RgbColor rt = oklchToRgb(rgbToOklch(purple));
        CHECK(std::abs((int)rt.r - 160) <= 2 &&
                  std::abs((int)rt.g - 32) <= 2 &&
                  std::abs((int)rt.b - 240) <= 2,
              "engine: OKLCH round-trip");
        EffectSettings grey = neutral;
        grey.colourSaturation = 0;
        RgbColor g = applyColourEngine(purple, grey);
        CHECK(std::abs((int)g.r - (int)g.g) <= 2 &&
                  std::abs((int)g.g - (int)g.b) <= 2,
              "engine: saturation 0 is grey");
        EffectSettings vivid = neutral;
        vivid.colourSaturation = 100;
        RgbColor v = applyColourEngine({128, 100, 100}, vivid);
        CHECK(v.r > 128, "engine: saturation 100 deepens vendor peripheral lighting");
        EffectSettings light = neutral;
        light.colourLightness = 100;
        RgbColor l = applyColourEngine(purple, light);
        CHECK(!(l.r == 255 && l.g == 255 && l.b == 255) &&
                  l.b > l.g,
              "engine: lightness 100 not white, hue survives");
        EffectSettings dark = neutral;
        dark.colourLightness = 0;
        RgbColor d = applyColourEngine(purple, dark);
        CHECK(!(d.r == 0 && d.g == 0 && d.b == 0),
              "engine: lightness 0 not black");
        EffectSettings hue = neutral;
        hue.hueShift = 180;
        RgbColor h = applyColourEngine({255, 0, 0}, hue);
        CHECK(h.g > 100 && h.r < 120,
              "engine: hue shift 180 red toward cyan");
        EffectSettings gamma = neutral;
        gamma.gamma = 150;
        RgbColor gm = applyColourEngine({128, 128, 128}, gamma);
        CHECK(gm.r < 128, "engine: gamma darkens mid grey");
        EffectSettings gain = neutral;
        gain.redGain = 150;
        RgbColor gn = applyColourEngine({100, 100, 100}, gain);
        CHECK(gn.r > gn.g, "engine: red calibration gain");
    }

    // --- pure yellow / primaries exact in every effect ---
    {
        const RgbColor primaries[] = {{255,0,0},{0,255,0},{0,0,255},
            {0,255,255},{255,0,255},{255,255,255},{255,255,0}};
        bool exact = true;
        for (RgbColor c : primaries) {
            EffectSettings s;
            s.brightness = 100;
            s.color = c;
            s.customStops = {c, c};
            StreamChannel channel;
            channel.ledCount = 60;
            channel.colour = c;
            for (const char* eff :
                 {"breathing", "gradient", "multi-colour",
                  "custom-rainbow"}) {
                s.effect = eff;
                auto frame = renderStreamFrame(s, channel, 0.5);
                if (frame.empty() || frame[0] != c) exact = false;
            }
            if (applyRendererGain(c) != c) exact = false;
            if (applyColourEngine(c, s) != c) exact = false;
        }
        CHECK(exact, "colour: primaries incl pure yellow exact, no hidden gain");
        EffectSettings spectrum;
        spectrum.effect = "spectrum-cycle";
        spectrum.brightness = 100;
        StreamChannel channel;
        channel.ledCount = 60;
        auto yellow = renderStreamFrame(spectrum, channel, 60.0 / 360.0);
        CHECK(!yellow.empty() && yellow[0].r == 255 &&
                  yellow[0].g == 255 && yellow[0].b == 0,
              "colour: spectrum passes through pure yellow #ffff00");
    }

    // --- 9 colours x 7 effects, difference 0 ---
    {
        const RgbColor colours[] = {{255,0,0},{255,122,0},{255,255,0},
            {0,230,92},{0,229,255},{0,87,255},{160,32,240},
            {255,79,163},{255,255,255}};
        bool exact = true;
        for (RgbColor c : colours) {
            EffectSettings s;
            s.brightness = 100;
            s.color = c;
            s.customStops = {c, c};
            StreamChannel channel;
            channel.ledCount = 60;
            channel.colour = c;
            // static: engine + brightness scale path
            if (scaleBrightness(applyColourEngine(c, s), 100) != c)
                exact = false;
            for (const char* eff : {"breathing", "gradient",
                                    "multi-colour", "custom-rainbow",
                                    "per-led", "chase"}) {
                s.effect = eff;
                double phase = std::string(eff) == "breathing" ? 0.5 : 0.0;
                auto frame = renderStreamFrame(s, channel, phase);
                bool found = false;
                for (RgbColor px : frame) if (px == c) found = true;
                if (!found) exact = false;
            }
        }
        CHECK(exact, "colour: 9 colours x 7 effects exact, diff 0");
    }

    // --- gradient HSV shortest hue ---
    {
        RgbColor mid = gradientColourAt({{255, 0, 0}, {0, 0, 255}},
                                        0.5, false);
        // Shortest path red->blue goes through magenta (r+b, no g),
        // never through green or grey.
        CHECK(mid.r > 200 && mid.b > 200 && mid.g < 60,
              "gradient: red-blue midpoint is magenta (shortest hue)");
        RgbColor wrapMid = gradientColourAt(
            {{255, 0, 0}, {0, 255, 0}}, 0.75, true);
        CHECK(wrapMid.r > 0 && wrapMid.g > 0,
              "gradient: wrap ramp cycles back to first stop");
    }

    // --- renderer distinctness ---
    {
        std::vector<std::string> effects = {
            "rainbow", "spectrum-cycle", "wave", "spectrum-breathing",
            "chase-rainbow", "custom-rainbow", "multi-colour",
            "breathing", "chase", "red-pulse"};
        bool distinct = true;
        for (size_t i = 0; i < effects.size(); ++i)
            for (size_t j = i + 1; j < effects.size(); ++j)
                if (framesEqual(frameFor(effects[i], 0.13),
                                frameFor(effects[j], 0.13)))
                    distinct = false;
        CHECK(distinct,
              "renderer: every animated effect frame is distinct");
        // Rainbow tiled per fan: period 12, whole spectrum in tile.
        auto rainbow = frameFor("rainbow", 0.0);
        bool tiled = rainbow.size() == 60 &&
                     framesEqual({rainbow.begin(), rainbow.begin() + 12},
                                 {rainbow.begin() + 12,
                                  rainbow.begin() + 24});
        bool spectrumInTile = rainbow[0].r == 255 &&
                              rainbow[2].g > 200 && rainbow[6].b > 200;
        CHECK(tiled && spectrumInTile,
              "renderer: rainbow tiled per fan, full spectrum");
        // Spectrum-cycle uniform; wave envelope varies.
        auto spectrum = frameFor("spectrum-cycle", 0.13);
        bool uniform = true;
        for (const auto& c : spectrum)
            if (c.r != spectrum[0].r || c.g != spectrum[0].g ||
                c.b != spectrum[0].b)
                uniform = false;
        auto wave = frameFor("wave", 0.13);
        bool waveVaries = !framesEqual(
            wave, std::vector<RgbColor>(60, wave[0]));
        CHECK(uniform && waveVaries,
              "renderer: spectrum uniform, wave varies");
        // Phase moves every animated frame.
        bool moves = true;
        for (const auto& e : effects)
            if (framesEqual(frameFor(e, 0.0), frameFor(e, 0.31)))
                moves = false;
        CHECK(moves, "renderer: phase advance moves every effect");
        // Gradient preset stops (Purple Haze) must give distinct
        // colours across the strip, never one washed-out colour.
        {
            auto grad = frameFor("gradient", 0.0);
            bool distinct = false;
            for (const auto& c : grad)
                if (c.r != grad[0].r || c.g != grad[0].g || c.b != grad[0].b) distinct = true;
            CHECK(grad.size() == 60 && distinct,
                  "renderer: gradient stops give distinct colours");
            auto custom = boardLightingCustomGradientFrame(
                {{160, 32, 240}, {255, 79, 163}}, 60, 100, 100, 50);
            CHECK(custom.size() == 60 &&
                      (custom.front().r != custom.back().r ||
                       custom.front().g != custom.back().g ||
                       custom.front().b != custom.back().b),
                  "renderer: custom gradient ends differ");
        }
        // Multi-colour: soft blocks flow — colour holds solid for
        // most of its block, then blends smoothly into the next
        // (no hard stepping boundary), and phase moves it.
        auto multi = frameFor("multi-colour", 0.0);
        bool blocksSolid = multi[0].r == multi[2].r &&
                           multi[0].b == multi[2].b &&
                           multi[0].r != multi[8].r;
        CHECK(blocksSolid,
              "renderer: multi-colour soft blocks hold their colour");
        // Boundary LED is a blend of the two stops, not a hard jump
        // to either pure stop (stops are red/blue in this fixture
        // family; a blend has both channels present).
        bool blendExists = false;
        for (size_t i = 1; i < multi.size(); ++i) {
            if (multi[i].r > 20 && multi[i].r < 235 &&
                multi[i].b > 20 && multi[i].b < 235)
                blendExists = true;
        }
        CHECK(blendExists,
              "renderer: multi-colour boundary blends smoothly");
        CHECK(!framesEqual(multi, frameFor("multi-colour", 0.05)),
              "renderer: multi-colour flows with phase");
    }

    // --- brightness in frames; old sat/illum fields ignored ---
    {
        StreamChannel channel;
        channel.ledCount = 60;
        channel.colour = {160, 32, 240};
        EffectSettings s = settingsFor("rainbow");
        auto full = renderStreamFrame(s, channel, 0.0);
        s.brightness = 50;
        auto half = renderStreamFrame(s, channel, 0.0);
        CHECK(half[0].r == 128 && full[0].r == 255,
              "frame: brightness scales streamed frame");
        s = settingsFor("rainbow");
        s.saturation = 0;
        s.illumination = 100;
        auto ignored = renderStreamFrame(s, channel, 0.0);
        CHECK(framesEqual(ignored, full),
              "frame: old saturation/illumination fields ignored");
    }

    // --- speed mapping + stream decision matrix ---
    {
        CHECK(speedPhaseRate(0) > 0 && speedPhaseRate(0) < 0.05 &&
                  speedPhaseRate(50) > 0.1 && speedPhaseRate(50) < 0.3 &&
                  speedPhaseRate(100) == 0.5 &&
                  speedPhaseRate(25) < speedPhaseRate(50) &&
                  speedPhaseRate(50) < speedPhaseRate(75),
              "speed: gentle monotonic phase-rate mapping");
        CHECK(effectStreams(settingsFor("rainbow")) &&
                  effectStreams(settingsFor("wave")) &&
                  effectStreams(settingsFor("custom-rainbow")) &&
                  effectStreams(settingsFor("multi-colour")),
              "stream decision: multi-colour always streams");
        CHECK(!effectStreams(settingsFor("breathing")),
              "stream decision: identity breathing is firmware");
        EffectSettings dev = settingsFor("breathing");
        dev.speed = 80;
        bool speedDev = effectStreams(dev);
        dev = settingsFor("breathing");
        dev.saturation = 60;
        bool satDev = effectStreams(dev);
        dev = settingsFor("breathing");
        dev.illumination = 70;
        bool illDev = effectStreams(dev);
        dev = settingsFor("breathing");
        dev.brightness = 40;
        bool brightOnly = effectStreams(dev);
        CHECK(speedDev && !satDev && !illDev && !brightOnly,
              "stream decision: breathing speed deviation streams, "
              "old sat/illum fields and brightness stay firmware");
        CHECK(!effectStreams(settingsFor("static")) &&
                  !effectStreams(settingsFor("off")) &&
                  !effectStreams(settingsFor("music")) &&
                  !effectStreams(settingsFor("custom")) &&
                  !effectStreams(settingsFor("direct")),
              "stream decision: static/off/music/custom/direct "
              "never stream");
    }

    // --- worker lifecycle ---
    {
        auto transport = std::make_shared<FakeTransport>();
        BoardLightingDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"argb1", "argb2"});
        EffectSettings s = settingsFor("rainbow");
        std::string err;
        bool ok = driver.apply(boardLightingRecord(), s, err);
        size_t firstCount = transport->session->count();
        auto first = transport->session->snapshot();
        bool shape = ok && driver.streaming() && firstCount >= 9 &&
                     first[0][1] == 0x52 &&  // Gen1 once
                     first[1][1] == 0x35 && first[1][5] == 0xFF &&
                     first[2][1] == 0x35 && first[2][5] == 0xFF;
        int gen1 = 0, ec35 = 0;
        for (const auto& p : first) {
            if (p[1] == 0x52) ++gen1;
            if (p[1] == 0x35) ++ec35;
            if (p[1] == 0x36 || p[1] == 0x3F) shape = false;
        }
        CHECK(shape && gen1 == 1 && ec35 == 2,
              "worker: session/Gen1/EC35 once, EC40 frames only");
        // Adaptive pacing toward 60 fps: with an instant fake HID
        // the worker should send far more than the old 20 fps
        // (2 channels x 3 packets per frame; 220 ms at 60 fps is
        // ~13 frames = ~78 packets, threshold kept loose for CI).
        std::this_thread::sleep_for(std::chrono::milliseconds(220));
        size_t laterCount = transport->session->count();
        CHECK(laterCount > firstCount + 36,
              "worker: frames stream toward 60fps, not old 20fps");
        // Stop: no further writes.
        driver.stopStreaming();
        size_t stoppedCount = transport->session->count();
        std::this_thread::sleep_for(std::chrono::milliseconds(130));
        CHECK(!driver.streaming() &&
                  transport->session->count() == stoppedCount,
              "worker: stop halts frames, nothing more sent");
        // Re-apply same settings after stop restarts (sleep resume).
        ok = driver.apply(boardLightingRecord(), s, err);
        CHECK(ok && driver.streaming(),
              "worker: re-apply after stop restarts stream");
        // Speed-only change restarts with new generation.
        uint64_t gen = driver.streamGeneration();
        s.speed = 90;
        ok = driver.apply(boardLightingRecord(), s, err);
        CHECK(ok && driver.streaming() &&
                  driver.streamGeneration() != gen,
              "worker: speed change restarts stream");
        // Old saturation field carries no colour change; the apply
        // still writes (no duplicate suppression) and streams.
        s.saturation = 50;
        ok = driver.apply(boardLightingRecord(), s, err);
        CHECK(ok && driver.streaming(),
              "worker: old saturation field ignored, stream continues");
        // Static stops the stream and uses firmware mode 0x01.
        s = settingsFor("static");
        size_t before = transport->session->count();
        ok = driver.apply(boardLightingRecord(), s, err);
        auto writes = transport->session->snapshot();
        CHECK(ok && !driver.streaming() &&
                  writes[before + 1][1] == 0x35 &&
                  writes[before + 1][5] == 0x01,
              "worker: static stops stream, firmware mode");
        // Restore stops stream, firmware rainbow 0x05.
        s = settingsFor("rainbow");
        driver.apply(boardLightingRecord(), s, err);
        bool streamingBeforeRestore = driver.streaming();
        before = transport->session->count();
        ok = driver.restore(boardLightingRecord(), err);
        writes = transport->session->snapshot();
        bool restoreShape = ok && streamingBeforeRestore &&
                            !driver.streaming();
        for (size_t i = before; i < writes.size(); ++i)
            if (writes[i][1] == 0x35 && writes[i][5] == 0x05)
                restoreShape = restoreShape && true;
        CHECK(restoreShape &&
                  writes[writes.size() - 4][5] == 0x05,
              "worker: restore stops stream, firmware rainbow");
        // Detect (probe) stops the stream.
        driver.apply(boardLightingRecord(), s, err);
        bool streamingBeforeProbe = driver.streaming();
        BoardLightingProbeResult probe;
        ok = driver.probeHardware(probe, err);
        CHECK(ok && streamingBeforeProbe && !driver.streaming() &&
                  probe.discovered && probe.argbChannels == 3,
              "worker: detect/probe stops stream");
    }

    // --- HID error while streaming: stop, no retry, halt ---
    {
        auto transport = std::make_shared<FakeTransport>();
        BoardLightingDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"argb1"});
        std::atomic<bool> callbackFired{false};
        driver.setStreamErrorCallback(
            [&](const std::string&) { callbackFired.store(true); });
        // First frame: Gen1 + EC35 + 3 EC40 = 5 writes; fail after.
        transport->session->failAfter.store(8);
        EffectSettings s = settingsFor("rainbow");
        std::string err;
        bool ok = driver.apply(boardLightingRecord(), s, err);
        for (int i = 0; i < 40 && driver.streaming(); ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        size_t countAtError = transport->session->count();
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
        CHECK(ok && !driver.streaming() && callbackFired.load() &&
                  !driver.streamError().empty() &&
                  transport->session->count() == countAtError,
              "worker: HID error stops stream, no retry");
        // Safety layer: noteStreamFailure halts motherboard control.
        Logger logger;
        OwnershipManager ownership;
        DriverManager drivers(ownership, logger);
        SelectionManager selection(ownership, drivers, logger);
        DeviceRecord record = boardLightingRecord();
        selection.registerDevices({record});
        std::string reason;
        selection.select(record.id, reason);
        selection.noteStreamFailure(record.id, driver.streamError());
        CHECK(selection.controlHalted() &&
                  selection.safeMode(record.id) != nullptr,
              "safety: stream failure halts control + safe mode");
    }

    // --- command queue semantics ---
    {
        CommandQueue queue(3);
        auto cmd = [](uint64_t id, const std::string& kind,
                      bool important = false, bool coalescible = false,
                      const std::string& dedupe = "",
                      int64_t at = 0) {
            QueuedCommand c;
            c.id = id;
            c.kind = kind;
            c.important = important;
            c.coalescible = coalescible;
            c.dedupeKey = dedupe;
            c.enqueuedMs = at;
            return c;
        };
        CHECK(queue.push(cmd(1, "apply", false, true, "a")) ==
                      QueuePushResult::Accepted &&
                  queue.push(cmd(2, "apply", false, true, "a")) ==
                      QueuePushResult::Deduped &&
                  queue.size() == 1,
              "queue: identical queued request deduped");
        queue.push(cmd(3, "apply", false, true, "b"));
        CHECK(queue.hasNewerCoalescible("apply", 1) &&
                  !queue.hasNewerCoalescible("apply", 3),
              "queue: newer apply supersedes older (coalesce)");
        auto first = queue.pop();
        auto second = queue.pop();
        CHECK(first && first->id == 1 && second && second->id == 3,
              "queue: FIFO order preserved");
        // Cancel by kind never touches important commands.
        queue.push(cmd(4, "apply", false, true, "c"));
        queue.push(cmd(5, "restore", true));
        int cancelled = queue.cancelKind("apply");
        auto c4 = queue.pop();
        auto c5 = queue.pop();
        CHECK(cancelled == 1 && c4 && c4->cancelled->load() && c5 &&
                  !c5->cancelled->load(),
              "queue: cancelKind spares important commands");
        // Full queue: important evicts oldest non-important (marked
        // cancelled so its client is answered); non-important is
        // refused, never silently dropped.
        CommandQueue small(2);
        small.push(cmd(1, "apply", false, true, "x"));
        small.push(cmd(2, "apply", false, true, "y"));
        auto refused = small.push(cmd(3, "apply", false, true, "z"));
        auto evicted = small.push(cmd(4, "restore", true));
        auto front = small.pop();
        CHECK(refused == QueuePushResult::Full &&
                  evicted == QueuePushResult::ReplacedOldest &&
                  front && front->id == 1 &&
                  front->cancelled->load(),
              "queue: important never dropped, evicts non-important");
        // Expiry: front-only, important never expires.
        CommandQueue expiry(4);
        expiry.push(cmd(1, "apply", false, true, "a", 0));
        expiry.push(cmd(2, "restore", true, false, "", 0));
        expiry.push(cmd(3, "apply", false, true, "b", 0));
        auto expired = expiry.takeExpired(20000, 15000);
        bool frontOnly = expired.size() == 1 && expired[0].id == 1 &&
                         expiry.size() == 2;
        auto stillThere = expiry.pop();
        CHECK(frontOnly && stillThere && stillThere->id == 2,
              "queue: expiry front-only, important never expires");
        // Cancel by id.
        CommandQueue byId(4);
        byId.push(cmd(7, "apply", false, true, "a"));
        CHECK(byId.cancel(7) == 1 && byId.cancel(99) == 0,
              "queue: cancel by id");
    }

    // --- dimmed rainbow keeps animating (owner bug, v1.0.1) ---
    {
        StreamChannel channel;
        channel.ledCount = 60;
        channel.colour = {160, 32, 240};
        bool movesAtEveryBrightness = true;
        bool dimmerIsDimmer = true;
        int previousMax = 256;
        for (int brightness : {100, 50, 20, 10, 5}) {
            EffectSettings s = settingsFor("rainbow");
            s.brightness = brightness;
            auto a = renderStreamFrame(s, channel, 0.0);
            auto b = renderStreamFrame(s, channel, 0.31);
            if (framesEqual(a, b)) movesAtEveryBrightness = false;
            int frameMax = 0;
            for (const auto& c : a)
                frameMax = std::max({frameMax, (int)c.r, (int)c.g,
                                     (int)c.b});
            if (frameMax >= previousMax) dimmerIsDimmer = false;
            previousMax = frameMax;
            // Still streamed at this brightness, never one static
            // direct frame and never firmware (EC35 has no
            // brightness byte to carry the dimming).
            if (!effectStreams(s)) movesAtEveryBrightness = false;
        }
        CHECK(movesAtEveryBrightness,
              "dimmed rainbow: phase moves frame at 5..100% "
              "brightness, always streamed");
        CHECK(dimmerIsDimmer,
              "dimmed rainbow: lower brightness is really dimmer");
        // End to end on the fake controller: a 10% rainbow apply
        // streams successive EC40 frames whose LED bytes differ
        // (animation on the wire), all scaled to ~10%.
        auto transport = std::make_shared<FakeTransport>();
        BoardLightingDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"argb1"});
        EffectSettings s = settingsFor("rainbow");
        s.brightness = 10;
        std::string err;
        bool ok = driver.apply(boardLightingRecord(), s, err);
        std::this_thread::sleep_for(std::chrono::milliseconds(260));
        driver.stopStreaming();
        auto writes = transport->session->snapshot();
        std::vector<std::vector<uint8_t>> ec40;
        int wireMax = 0;
        for (const auto& p : writes) {
            if (p[1] != 0x40) continue;
            ec40.push_back(p);
            for (size_t i = 5; i < p.size(); ++i)
                wireMax = std::max(wireMax, (int)p[i]);
        }
        bool framesDiffer = false;
        for (size_t i = 3; i < ec40.size(); ++i)
            if (ec40[i] != ec40[i - 3]) framesDiffer = true;
        CHECK(ok && ec40.size() >= 9 && framesDiffer &&
                  wireMax <= 30,
              "dimmed rainbow: worker streams changing dim frames");
    }

    // --- per-header override scope ---
    {
        StreamChannel channel;
        channel.ledCount = 60;
        channel.colour = {160, 32, 240};
        channel.hasColourOverride = true;
        channel.colourOverride = {255, 0, 0};
        channel.overrideBrightness = 100;
        // Spectrum effect: stale override must not hijack the
        // global brightness (rainbow at 10% stays dim).
        EffectSettings s = settingsFor("rainbow");
        s.brightness = 10;
        auto rainbow = renderStreamFrame(s, channel, 0.0);
        CHECK(rainbow[0].r <= 30,
              "override: rainbow ignores stale per-header override");
        // Colour effect: override colour+brightness still apply.
        s = settingsFor("breathing");
        s.brightness = 10;
        s.speed = 80;  // deviation: streamed renderer
        auto breathing = renderStreamFrame(s, channel, 0.5);
        CHECK(breathing[0].r > 200 && breathing[0].g == 0 &&
                  breathing[0].b == 0,
              "override: breathing uses per-header colour/brightness");
        // Gradient effect: stops + global brightness, no override.
        s = settingsFor("custom-rainbow");
        s.brightness = 10;
        auto gradient = renderStreamFrame(s, channel, 0.0);
        int gradientMax = 0;
        for (const auto& c : gradient)
            gradientMax = std::max(
                {gradientMax, (int)c.r, (int)c.g, (int)c.b});
        CHECK(gradientMax <= 30,
              "override: custom-rainbow ignores stale override");
    }

    // --- software-only effects reachable through the driver ---
    {
        CHECK(isSoftwareAnimatedEffect("comet") &&
                  isSoftwareAnimatedEffect("gradient") &&
                  isSoftwareAnimatedEffect("color-cycle") &&
                  !isSoftwareAnimatedEffect("rainbow") &&
                  !isSoftwareAnimatedEffect("static"),
              "software effects: predicate matches renderer set");
        auto transport = std::make_shared<FakeTransport>();
        BoardLightingDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"argb1"});
        std::string err;
        bool cometOk =
            driver.apply(boardLightingRecord(), settingsFor("comet"), err);
        bool cometStreaming = driver.streaming();
        bool cycleOk = driver.apply(boardLightingRecord(),
                                    settingsFor("color-cycle"), err);
        CHECK(cometOk && cometStreaming && cycleOk &&
                  driver.streaming(),
              "software effects: comet/color-cycle apply + stream");
        driver.stopStreaming();
    }

    // --- numeric robustness: non-finite / huge phase ---
    {
        StreamChannel channel;
        channel.ledCount = 60;
        channel.colour = {160, 32, 240};
        const double nan =
            std::numeric_limits<double>::quiet_NaN();
        const double inf = std::numeric_limits<double>::infinity();
        auto nanFrame =
            renderStreamFrame(settingsFor("rainbow"), channel, nan);
        auto infFrame =
            renderStreamFrame(settingsFor("random-flicker"), channel,
                              inf);
        auto hugeFrame = renderStreamFrame(
            settingsFor("random-flicker"), channel, 1e18);
        auto negativeFrame =
            renderStreamFrame(settingsFor("rainbow"), channel, -0.25);
        auto wrappedFrame =
            renderStreamFrame(settingsFor("rainbow"), channel, 0.75);
        RgbColor nanGradient =
            gradientColourAt({{255, 0, 0}, {0, 0, 255}}, nan, true);
        RgbColor nanHsv = hsvToRgb({nan, nan, nan});
        CHECK(nanFrame.size() == 60 && infFrame.size() == 60 &&
                  hugeFrame.size() == 60 &&
                  framesEqual(negativeFrame, wrappedFrame) &&
                  nanGradient.r == 255 && nanGradient.b == 0 &&
                  nanHsv.r == 0 && nanHsv.g == 0 && nanHsv.b == 0,
              "numeric: NaN/inf/huge/negative phase never UB");
        // Gentle-transition period is 4 cycles, preserved exactly.
        auto gentleA = renderStreamFrame(
            settingsFor("gentle-transition"), channel, 0.25);
        auto gentleB = renderStreamFrame(
            settingsFor("gentle-transition"), channel, 4.25);
        auto gentleC = renderStreamFrame(
            settingsFor("gentle-transition"), channel, 1.25);
        CHECK(framesEqual(gentleA, gentleB) &&
                  !framesEqual(gentleA, gentleC),
              "numeric: gentle-transition quarter-rate period kept");
    }

    // --- stream error blocks further writes until acknowledged ---
    {
        auto transport = std::make_shared<FakeTransport>();
        BoardLightingDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"argb1"});
        transport->session->failAfter.store(8);
        std::string err;
        bool ok =
            driver.apply(boardLightingRecord(), settingsFor("rainbow"), err);
        for (int i = 0; i < 40 && driver.streaming(); ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        size_t countAtError = transport->session->count();
        bool reapply = driver.apply(boardLightingRecord(),
                                    settingsFor("static"), err);
        bool restore = driver.restore(boardLightingRecord(), err);
        bool save = driver.saveToBoard(boardLightingRecord(), err);
        CHECK(ok && !reapply && !restore && !save &&
                  transport->session->count() == countAtError &&
                  !driver.streaming(),
              "safety: unacknowledged stream error blocks writes");
        // Safety layer acknowledges (after halting control); only
        // then may the driver write again.
        driver.clearStreamError();
        transport->session->failAfter.store(-1);
        bool afterAck = driver.apply(boardLightingRecord(),
                                     settingsFor("static"), err);
        CHECK(afterAck &&
                  transport->session->count() > countAtError,
              "safety: acknowledged stream error allows writes");
    }

    // --- slow HID: stop honoured between packets ---
    {
        auto transport = std::make_shared<FakeTransport>();
        BoardLightingDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"argb1", "argb2", "argb3"});
        std::string err;
        bool ok =
            driver.apply(boardLightingRecord(), settingsFor("rainbow"), err);
        // First frame is synchronous (Gen1 + 3x EC35 + 9x EC40);
        // make every later packet slow, so one worker frame would
        // take ~450 ms if stop were only checked between frames.
        transport->session->delayAfterWrites.store(
            (int)transport->session->count());
        transport->session->delayMs.store(50);
        std::this_thread::sleep_for(std::chrono::milliseconds(140));
        auto stopStart = std::chrono::steady_clock::now();
        driver.stopStreaming();
        auto stopMs = std::chrono::duration_cast<
                          std::chrono::milliseconds>(
                          std::chrono::steady_clock::now() - stopStart)
                          .count();
        CHECK(ok && !driver.streaming() && stopMs < 300,
              "worker: stop honoured between packets on slow HID");
    }

    // --- frame pacer: adaptive interval, anchored deadlines ---
    {
        // Fast writes: interval stays at the 60 fps target and
        // deadlines stay on schedule (no drift).
        FramePacer fast;
        double deadline = FramePacer::kTargetIntervalMs;
        bool onSchedule = true;
        for (int i = 0; i < 120; ++i) {
            double start = deadline;
            deadline = fast.nextDeadlineMs(deadline, start, start + 2.0);
            if (std::abs(deadline - start -
                         FramePacer::kTargetIntervalMs) > 0.001)
                onSchedule = false;
        }
        CHECK(onSchedule && fast.intervalMs() ==
                                FramePacer::kTargetIntervalMs,
              "pacer: fast writes hold 60fps schedule");
        // 20 ms writes cannot sustain 60 fps: interval stretches
        // to fit the measured cost instead of collapsing into
        // back-to-back bursts.
        FramePacer slow;
        deadline = FramePacer::kTargetIntervalMs;
        for (int i = 0; i < 60; ++i) {
            double start = deadline;
            deadline = slow.nextDeadlineMs(deadline, start, start + 20.0);
        }
        CHECK(slow.intervalMs() > 23.0 && slow.intervalMs() < 25.0,
              "pacer: 20ms writes stretch interval to ~24ms");
        // Very slow writes cap at the old 50 ms interval, and an
        // overrun re-anchors after the finish (+ idle gap), never
        // in the past.
        FramePacer capped;
        double next = capped.nextDeadlineMs(16.7, 16.7, 16.7 + 70.0);
        CHECK(capped.intervalMs() == FramePacer::kMaxIntervalMs &&
                  next > 16.7 + 70.0,
              "pacer: slow writes cap at 50ms, overrun re-anchors");
    }

    // --- phase continuity across a restart (slider apply) ---
    {
        auto transport = std::make_shared<FakeTransport>();
        BoardLightingDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"argb1"});
        EffectSettings s = settingsFor("rainbow");
        std::string err;
        bool ok = driver.apply(boardLightingRecord(), s, err);
        // Let the phase advance well past red (hue > ~25 degrees
        // means LED 0 green is clearly present).
        std::this_thread::sleep_for(std::chrono::milliseconds(450));
        size_t before = transport->session->count();
        s.speed = 90;  // slider change: worker restarts
        ok = driver.apply(boardLightingRecord(), s, err) && ok;
        auto writes = transport->session->snapshot();
        // First EC40 frame of the restarted stream: LED 0 colour
        // at bytes 5..7. Phase-0 restart would be pure red (g=0);
        // continuity keeps the advanced hue (g well above 0).
        int green = -1;
        for (size_t i = before; i < writes.size(); ++i) {
            if (writes[i].size() > 7 && writes[i][1] == 0x40) {
                green = writes[i][6];
                break;
            }
        }
        CHECK(ok && green > 40,
              "worker: restart resumes phase, no jump to red");
        driver.stopStreaming();
    }

    // --- queue bounds: capacity, cancelled slots, payload cap ---
    {
        auto cmd = [](uint64_t id, const std::string& kind,
                      bool important = false) {
            QueuedCommand c;
            c.id = id;
            c.kind = kind;
            c.important = important;
            return c;
        };
        CommandQueue zero(0);
        CHECK(zero.capacity() == 1 &&
                  zero.push(cmd(1, "restore", true)) ==
                      QueuePushResult::Accepted,
              "queue: capacity 0 clamped, important accepted");
        // Cancelled entries awaiting their answer do not block new
        // live work, but total storage stays bounded at 2x.
        CommandQueue bounded(2);
        bounded.push(cmd(1, "apply"));
        bounded.push(cmd(2, "apply"));
        bounded.cancelKind("apply");
        bool slotReused =
            bounded.push(cmd(3, "apply")) ==
                QueuePushResult::Accepted &&
            bounded.push(cmd(4, "apply")) ==
                QueuePushResult::Accepted;
        bool hardBound =
            bounded.push(cmd(5, "apply")) ==
                QueuePushResult::Full &&
            bounded.size() == 4;
        CHECK(slotReused && hardBound,
              "queue: cancelled slots reusable, storage bounded");
        // Oversized payload refused, never stored; a normal
        // important command right after still goes through.
        CommandQueue payloads(4);
        QueuedCommand huge = cmd(1, "apply");
        huge.payload.assign(kMaxQueuedPayloadBytes + 1, 'x');
        CHECK(payloads.push(huge) == QueuePushResult::Full &&
                  payloads.empty() &&
                  payloads.push(cmd(2, "restore", true)) ==
                      QueuePushResult::Accepted,
              "queue: oversized payload refused, queue unharmed");
    }

    // --- profiles: old sat/illum fields ignored + old file ---
    {
        fs::path dir = fs::temp_directory_path() / "nrgb-streaming-test";
        std::error_code ec;
        fs::remove_all(dir, ec);
        fs::create_directories(dir, ec);
        BackendProfileStore store(dir);
        BackendProfile profile;
        profile.name = "last";
        profile.channels = {"argb1", "argb2"};
        profile.effect = "custom-rainbow";
        profile.colors = {{255, 0, 0}, {0, 0, 255}};
        profile.brightness = 80;
        profile.speed = 65;
        profile.saturation = 70;
        profile.illumination = 65;
        std::string err;
        BackendProfile loaded;
        CHECK(store.save(profile, err) &&
                  store.load("last", loaded, err) &&
                  loaded.effect == "custom-rainbow" &&
                  loaded.saturation == 100 &&
                  loaded.illumination == 50 && loaded.speed == 65,
              "profiles: old sat/illum ignored, speed roundtrips");
        // Profile saved before v1.1.0 (no sat/illum fields) loads
        // with identity defaults.
        {
            std::ofstream out(dir / "nrgb-profiles.json");
            out << R"({"profiles":[{"name":"old","channels":["argb1"],)"
                   R"("effect":"rainbow","color":"#FF0000","colors":[],)"
                   R"("brightness":90,"speed":40}]})";
        }
        CHECK(store.load("old", loaded, err) &&
                  loaded.saturation == 100 &&
                  loaded.illumination == 50,
              "profiles: pre-v1.1 profile loads identity defaults");
        fs::remove_all(dir, ec);
    }

    std::printf("streaming checks: %d, failures: %d\n", checks,
                failures);
    return failures == 0 ? 0 : 1;
}
