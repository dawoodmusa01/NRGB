// Streaming renderer + worker + command queue tests (v1.1.0).
// A thread-safe fake AURA controller records packets; these prove
// renderer distinctness, frame lifecycle and queue semantics
// without hardware -- never real fan colour or timing on the
// owner's PC, which stays NOT VERIFIED until his Apply test.
#include "urgb/aura_driver.hpp"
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
        info.path = "fake-aura";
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

static DeviceRecord auraRecord() {
    DeviceRecord d;
    d.id = "asus-aura-0b05-19af";
    d.manufacturer = "ASUS";
    d.model = "AURA LED Controller";
    d.category = "motherboard";
    d.connection = "usb-hid";
    d.vid = 0x0B05;
    d.pid = 0x19AF;
    d.status = CompatibilityStatus::PartiallySupported;
    for (const auto& e : auraEffects()) d.effects.push_back(e.name);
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

static AuraProbeResult fakeProbe() {
    AuraProbeResult p;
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
    // --- colour math: identity, saturation, illumination ---
    {
        RgbColor purple{160, 32, 240};
        RgbColor id = adjustSaturationIllumination(purple, 100, 50);
        CHECK(id.r == 160 && id.g == 32 && id.b == 240,
              "colour: sat100/illum50 is exact identity");
        RgbColor grey = adjustSaturationIllumination({255, 0, 0}, 0, 50);
        CHECK(grey.r == grey.g && grey.g == grey.b && grey.r > 100,
              "colour: saturation 0 is grey");
        // Illumination piecewise monotonic: darker below 50, lighter
        // above, 50 is the colour itself.
        auto lightness = [](RgbColor c) { return rgbToHsl(c).l; };
        double l0 = lightness(adjustSaturationIllumination(purple, 100, 0));
        double l25 = lightness(adjustSaturationIllumination(purple, 100, 25));
        double l50 = lightness(adjustSaturationIllumination(purple, 100, 50));
        double l75 = lightness(adjustSaturationIllumination(purple, 100, 75));
        double l100 = lightness(adjustSaturationIllumination(purple, 100, 100));
        CHECK(l0 < l25 && l25 < l50 && l50 < l75 && l75 < l100 &&
                  l0 == 0.0 && l100 == 1.0,
              "colour: illumination piecewise monotonic 0<25<50<75<100");
        // Saturation monotonic too.
        double s0 = rgbToHsl(adjustSaturationIllumination(purple, 0, 50)).s;
        double s50 = rgbToHsl(adjustSaturationIllumination(purple, 50, 50)).s;
        double s100 = rgbToHsl(adjustSaturationIllumination(purple, 100, 50)).s;
        CHECK(s0 < s50 && s50 < s100,
              "colour: saturation monotonic");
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
        CHECK(gained.r == 255 && gained.g == 245 && gained.b == 240,
              "colour: renderer gain conservative (g .96, b .94)");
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
        // Custom-rainbow scrolls; multi-colour blocks are solid.
        auto multi = frameFor("multi-colour", 0.0);
        bool blocksSolid = multi[0].r == multi[5].r &&
                           multi[0].b == multi[5].b &&
                           multi[0].r != multi[8].r;
        CHECK(blocksSolid,
              "renderer: multi-colour solid blocks, not gradient");
    }

    // --- brightness / saturation / illumination in frames ---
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
        auto grey = renderStreamFrame(s, channel, 0.0);
        CHECK(std::abs((int)grey[0].r - (int)grey[0].g) <= 12,
              "frame: saturation 0 desaturates spectrum");
        s = settingsFor("breathing");
        s.illumination = 25;
        auto dark = renderStreamFrame(s, channel, 0.5);
        s.illumination = 75;
        auto light = renderStreamFrame(s, channel, 0.5);
        CHECK(rgbToHsl(dark[0]).l < rgbToHsl(light[0]).l,
              "frame: illumination deepens/lifts streamed colour");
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
        CHECK(speedDev && satDev && illDev && !brightOnly,
              "stream decision: breathing deviation streams, "
              "brightness alone stays firmware");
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
        AuraDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"argb1", "argb2"});
        EffectSettings s = settingsFor("rainbow");
        std::string err;
        bool ok = driver.apply(auraRecord(), s, err);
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
        // ~20 fps: more frames arrive without another apply.
        std::this_thread::sleep_for(std::chrono::milliseconds(220));
        size_t laterCount = transport->session->count();
        CHECK(laterCount > firstCount + 6,
              "worker: frames keep streaming at ~20fps");
        // Stop: no further writes.
        driver.stopStreaming();
        size_t stoppedCount = transport->session->count();
        std::this_thread::sleep_for(std::chrono::milliseconds(130));
        CHECK(!driver.streaming() &&
                  transport->session->count() == stoppedCount,
              "worker: stop halts frames, nothing more sent");
        // Re-apply same settings after stop restarts (sleep resume).
        ok = driver.apply(auraRecord(), s, err);
        CHECK(ok && driver.streaming(),
              "worker: re-apply after stop restarts stream");
        // Speed-only change restarts with new generation.
        uint64_t gen = driver.streamGeneration();
        s.speed = 90;
        ok = driver.apply(auraRecord(), s, err);
        CHECK(ok && driver.streaming() &&
                  driver.streamGeneration() != gen,
              "worker: speed change restarts stream");
        // Saturation-only change restarts too.
        gen = driver.streamGeneration();
        s.saturation = 50;
        ok = driver.apply(auraRecord(), s, err);
        CHECK(ok && driver.streamGeneration() != gen,
              "worker: saturation change restarts stream");
        // Static stops the stream and uses firmware mode 0x01.
        s = settingsFor("static");
        size_t before = transport->session->count();
        ok = driver.apply(auraRecord(), s, err);
        auto writes = transport->session->snapshot();
        CHECK(ok && !driver.streaming() &&
                  writes[before + 1][1] == 0x35 &&
                  writes[before + 1][5] == 0x01,
              "worker: static stops stream, firmware mode");
        // Restore stops stream, firmware rainbow 0x05.
        s = settingsFor("rainbow");
        driver.apply(auraRecord(), s, err);
        bool streamingBeforeRestore = driver.streaming();
        before = transport->session->count();
        ok = driver.restore(auraRecord(), err);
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
        driver.apply(auraRecord(), s, err);
        bool streamingBeforeProbe = driver.streaming();
        AuraProbeResult probe;
        ok = driver.probeHardware(probe, err);
        CHECK(ok && streamingBeforeProbe && !driver.streaming() &&
                  probe.discovered && probe.argbChannels == 3,
              "worker: detect/probe stops stream");
    }

    // --- HID error while streaming: stop, no retry, halt ---
    {
        auto transport = std::make_shared<FakeTransport>();
        AuraDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"argb1"});
        std::atomic<bool> callbackFired{false};
        driver.setStreamErrorCallback(
            [&](const std::string&) { callbackFired.store(true); });
        // First frame: Gen1 + EC35 + 3 EC40 = 5 writes; fail after.
        transport->session->failAfter.store(8);
        EffectSettings s = settingsFor("rainbow");
        std::string err;
        bool ok = driver.apply(auraRecord(), s, err);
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
        DeviceRecord record = auraRecord();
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
        AuraDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"argb1"});
        EffectSettings s = settingsFor("rainbow");
        s.brightness = 10;
        std::string err;
        bool ok = driver.apply(auraRecord(), s, err);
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
        AuraDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"argb1"});
        std::string err;
        bool cometOk =
            driver.apply(auraRecord(), settingsFor("comet"), err);
        bool cometStreaming = driver.streaming();
        bool cycleOk = driver.apply(auraRecord(),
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
        AuraDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"argb1"});
        transport->session->failAfter.store(8);
        std::string err;
        bool ok =
            driver.apply(auraRecord(), settingsFor("rainbow"), err);
        for (int i = 0; i < 40 && driver.streaming(); ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        size_t countAtError = transport->session->count();
        bool reapply = driver.apply(auraRecord(),
                                    settingsFor("static"), err);
        bool restore = driver.restore(auraRecord(), err);
        bool save = driver.saveToBoard(auraRecord(), err);
        CHECK(ok && !reapply && !restore && !save &&
                  transport->session->count() == countAtError &&
                  !driver.streaming(),
              "safety: unacknowledged stream error blocks writes");
        // Safety layer acknowledges (after halting control); only
        // then may the driver write again.
        driver.clearStreamError();
        transport->session->failAfter.store(-1);
        bool afterAck = driver.apply(auraRecord(),
                                     settingsFor("static"), err);
        CHECK(afterAck &&
                  transport->session->count() > countAtError,
              "safety: acknowledged stream error allows writes");
    }

    // --- slow HID: stop honoured between packets ---
    {
        auto transport = std::make_shared<FakeTransport>();
        AuraDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"argb1", "argb2", "argb3"});
        std::string err;
        bool ok =
            driver.apply(auraRecord(), settingsFor("rainbow"), err);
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

    // --- profiles: saturation/illumination roundtrip + old file ---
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
                  loaded.saturation == 70 &&
                  loaded.illumination == 65 && loaded.speed == 65,
              "profiles: sat/illum/speed roundtrip");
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
