// Phase 2 optimization tests: duplicate-write suppression, unchanged
// colour, adaptive polling/debounce, async bounded logging with
// cancellation, single-enumeration scan/probe, vendor-process index,
// and bounded growth over a long session. Fake transport only:
// these prove software behaviour and measured traffic counts, never
// hardware compatibility or real fan colour.
#include "urgb/app_settings.hpp"
#include "urgb/aura_driver.hpp"
#include "urgb/conflict.hpp"
#include "urgb/detection.hpp"
#include "urgb/device_database.hpp"
#include "urgb/effects_engine.hpp"
#include "urgb/logger.hpp"
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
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
namespace fs = std::filesystem;

struct FakeSession : IHidSession {
    std::vector<std::vector<uint8_t>> writes;
    std::vector<std::vector<uint8_t>> replies;
    int failOnWrite = -1;
    bool writeReport(const std::vector<uint8_t>& r, std::string& e) override {
        if ((int)writes.size() == failOnWrite) {
            e = "simulated write failure";
            return false;
        }
        writes.push_back(r);
        return true;
    }
    bool readReport(std::vector<uint8_t>& r, int, std::string&) override {
        if (replies.empty()) return false;
        r = replies.front();
        replies.erase(replies.begin());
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
};

struct FakeTransport : IHidTransport {
    std::shared_ptr<FakeSession> session = std::make_shared<FakeSession>();
    int enumerations = 0;
    int opens = 0;
    bool failOpen = false;
    std::vector<HidDeviceInfo> devices = {
        {"fake-aura", 0x0B05, 0x19AF, 0xFF72, 0x00A1, 65, 65, 0}};
    std::vector<HidDeviceInfo> enumerate() override {
        ++enumerations;
        return devices;
    }
    std::unique_ptr<IHidSession> open(const HidDeviceInfo&,
                                      std::string& e) override {
        ++opens;
        if (failOpen) {
            e = "CreateFile(HID) failed, Win32 error 32";
            return nullptr;
        }
        struct View : IHidSession {
            FakeSession* inner;
            bool writeReport(const std::vector<uint8_t>& r,
                             std::string& err) override {
                return inner->writeReport(r, err);
            }
            bool readReport(std::vector<uint8_t>& r, int t,
                            std::string& err) override {
                return inner->readReport(r, t, err);
            }
            bool setFeature(const std::vector<uint8_t>& r,
                            std::string& err) override {
                return inner->setFeature(r, err);
            }
            bool getFeature(uint8_t id, size_t s,
                            std::vector<uint8_t>& r,
                            std::string& err) override {
                return inner->getFeature(id, s, r, err);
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
static std::string readAll(const fs::path& file) {
    std::ifstream in(file);
    return std::string(std::istreambuf_iterator<char>(in),
                       std::istreambuf_iterator<char>());
}

int main() {
    std::string err;

    // ---- duplicate write suppression / unchanged colour ----
    {
        auto transport = std::make_shared<FakeTransport>();
        AuraDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"argb1", "argb2"});
        EffectSettings s;
        s.effect = "static";
        s.color = {255, 0, 0};
        CHECK(driver.apply(auraRecord(), s, err) &&
                  transport->session->writes.size() == 5 &&
                  driver.sentPacketCount() == 5,
              "first apply sends Gen1 + EC35/EC36 per header");
        CHECK(driver.apply(auraRecord(), s, err) &&
                  transport->session->writes.size() == 5 &&
                  driver.suppressedApplyCount() == 1,
              "identical apply suppressed, no duplicate packet");
        // Static has no speed byte and no renderer: changing only
        // speed is the same wire state and must not resend. (For
        // animated effects speed is real via streaming and does
        // restart -- covered in nrgb_streaming_tests.)
        s.speed = 90;
        CHECK(driver.apply(auraRecord(), s, err) &&
                  transport->session->writes.size() == 5,
              "static speed-only change sends nothing");
        s.color = {0, 0, 255};
        CHECK(driver.apply(auraRecord(), s, err) &&
                  transport->session->writes.size() == 10,
              "colour change sends again");
        // Brightness that scales to the same byte is unchanged.
        s.color = {0, 0, 0};
        s.brightness = 100;
        driver.apply(auraRecord(), s, err);
        size_t afterBlack = transport->session->writes.size();
        s.brightness = 40;
        CHECK(driver.apply(auraRecord(), s, err) &&
                  transport->session->writes.size() == afterBlack,
              "unchanged scaled colour suppressed");
        // Selection change always sends, even for the same effect.
        driver.setSelectedChannels({"argb1"});
        CHECK(driver.apply(auraRecord(), s, err) &&
                  transport->session->writes.size() == afterBlack + 3,
              "selection change sends again");
        // Restore always sends a real packet (never suppressed).
        size_t beforeRestore = transport->session->writes.size();
        CHECK(driver.restore(auraRecord(), err) &&
                  transport->session->writes.size() == beforeRestore + 3,
              "restore forces packets");
        // v1.1.0: restore is firmware rainbow, but a rainbow apply
        // streams -- different wire states, so the apply is NOT
        // suppressed after restore (the old assertion locked in the
        // frozen-frame behaviour).
        EffectSettings rainbow;
        rainbow.effect = "rainbow";
        bool rainbowStreamed = driver.apply(auraRecord(), rainbow, err) &&
                               driver.streaming() &&
                               transport->session->writes.size() >
                                   beforeRestore + 3;
        driver.stopStreaming();
        CHECK(rainbowStreamed,
              "rainbow apply after restore streams, not suppressed");
        // Explicit re-probe (Check Again) clears suppression and
        // stops the stream; the same apply sends again.
        size_t beforeReprobe = transport->session->writes.size();
        driver.adoptProbeResult(fakeProbe());
        bool reprobeSent = driver.apply(auraRecord(), rainbow, err) &&
                           driver.streaming() &&
                           transport->session->writes.size() >
                               beforeReprobe;
        driver.stopStreaming();
        CHECK(reprobeSent,
              "re-probe clears suppression, apply sends again");
        // Header colour override change sends.
        s.effect = "static";
        s.color = {255, 0, 0};
        s.brightness = 100;
        driver.apply(auraRecord(), s, err);
        size_t beforeOverride = transport->session->writes.size();
        driver.setHeaderColor("argb1", {0, 255, 0}, 100);
        CHECK(driver.apply(auraRecord(), s, err) &&
                  transport->session->writes.size() == beforeOverride + 3,
              "header colour change sends again");
        driver.clearHeaderColor("argb1");
        CHECK(driver.apply(auraRecord(), s, err) &&
                  transport->session->writes.size() == beforeOverride + 6,
              "clearing header colour sends again");
        // Direct frame: identical suppressed, LED count change sends.
        EffectSettings direct;
        direct.effect = "direct";
        direct.color = {10, 20, 30};
        driver.apply(auraRecord(), direct, err);
        size_t afterDirect = transport->session->writes.size();
        CHECK(driver.apply(auraRecord(), direct, err) &&
                  transport->session->writes.size() == afterDirect,
              "identical direct frame suppressed");
        driver.setHeaderLedCount("argb1", 30);
        CHECK(driver.apply(auraRecord(), direct, err) &&
                  transport->session->writes.size() > afterDirect,
              "LED count change sends direct frame again");
    }

    // Failure clears suppression: a partial write never lets the
    // next identical apply pretend the state is already there.
    {
        auto transport = std::make_shared<FakeTransport>();
        AuraDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"argb1"});
        EffectSettings s;
        s.effect = "static";
        s.color = {255, 0, 0};
        driver.apply(auraRecord(), s, err);
        s.color = {0, 255, 0};
        transport->session->failOnWrite =
            (int)transport->session->writes.size() + 1;  // EC36 fails
        CHECK(!driver.apply(auraRecord(), s, err),
              "simulated EC36 failure reported");
        transport->session->failOnWrite = -1;
        size_t before = transport->session->writes.size();
        CHECK(driver.apply(auraRecord(), s, err) &&
                  transport->session->writes.size() == before + 3,
              "after failure identical apply sends again, no false state");
    }

    // Onboard-only colour apply with no fixed LEDs: refused before
    // any packet (previously EC35 went out, then the error).
    {
        auto transport = std::make_shared<FakeTransport>();
        AuraDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());  // mainboardLeds = 0
        driver.setSelectedChannels({"onboard"});
        EffectSettings s;
        s.effect = "static";
        CHECK(!driver.apply(auraRecord(), s, err) &&
                  transport->session->writes.empty(),
              "onboard-only colour with no fixed LEDs sends nothing");
    }

    // ---- enumeration cache: apply does not re-enumerate ----
    {
        auto transport = std::make_shared<FakeTransport>();
        AuraDriver driver(transport);
        driver.adoptProbeResult(fakeProbe());
        driver.setSelectedChannels({"argb1"});
        EffectSettings s;
        s.effect = "static";
        driver.apply(auraRecord(), s, err);
        int afterFirst = transport->enumerations;
        s.color = {0, 0, 255};
        driver.apply(auraRecord(), s, err);
        s.color = {0, 255, 0};
        driver.apply(auraRecord(), s, err);
        CHECK(afterFirst == 1 && transport->enumerations == 1,
              "apply enumerates once, then uses cached device path");
        // Open failure: cache cleared, error returned, no retry in
        // the same call (exactly one open attempt).
        transport->failOpen = true;
        int opensBefore = transport->opens;
        s.color = {255, 255, 0};
        CHECK(!driver.apply(auraRecord(), s, err) &&
                  transport->opens == opensBefore + 1,
              "open failure stops with no automatic retry");
        transport->failOpen = false;
        CHECK(driver.apply(auraRecord(), s, err) &&
                  transport->enumerations == 2,
              "next explicit apply re-enumerates after cache clear");
    }

    // ---- single enumeration: detection + probe share one list ----
    {
        DeviceDatabase db;
        db.add(auraRecord());
        auto transport = std::make_shared<FakeTransport>();
        transport->devices.push_back(
            {"fake-unknown", 0x1234, 0x5678, 0xFF00, 0, 64, 64, 64});
        // Probe replies: firmware, then B850 config table.
        std::vector<uint8_t> fw(65, 0);
        fw[0] = 0xEC; fw[1] = 0x02;
        const char* fwText = "AULA3-AR32-0309";
        for (int i = 0; fwText[i]; ++i) fw[2 + i] = (uint8_t)fwText[i];
        std::vector<uint8_t> cfg(65, 0);
        cfg[0] = 0xEC; cfg[1] = 0x30;
        const uint8_t table[] = {0x1E, 0x9F, 0x03, 0x01, 0x00, 0x00,
                                 0x78, 0x3C, 0x00, 0x01, 0x00, 0x00,
                                 0x78, 0x3C, 0x00, 0x01, 0x00, 0x00,
                                 0x78, 0x3C, 0x00, 0x00, 0x00, 0x00};
        for (size_t i = 0; i < sizeof(table); ++i) cfg[4 + i] = table[i];
        transport->session->replies = {fw, cfg};

        std::vector<HidDeviceInfo> enumerated = transport->enumerate();
        DetectionEngine detection(db, transport);
        DetectionResult result = detection.scan(enumerated);
        AuraDriver driver(transport);
        AuraProbeResult probe;
        bool ok = driver.probeHardware(probe, err, &enumerated);
        CHECK(transport->enumerations == 1 && result.transportAvailable &&
                  ok && probe.discovered && probe.argbChannels == 3,
              "detection and probe share one enumeration");
        bool moboPresent = false;
        for (const auto& d : result.devices)
            if (d.id == "asus-aura-0b05-19af") moboPresent = d.present;
        CHECK(moboPresent && result.unknown == 1,
              "shared-list scan keeps honest presence and unknown count");
        // Usage unknown (enumeration sirf path se VID/PID de saki):
        // probe phir bhi identity markers se controller pehchanta
        // hai, "not detected" nahi hota.
        {
            std::vector<HidDeviceInfo> noUsage = enumerated;
            for (auto& d : noUsage) { d.usagePage = 0; d.usage = 0; }
            transport->session->replies = {fw, cfg};
            AuraDriver driver2(transport);
            AuraProbeResult probe2;
            CHECK(driver2.probeHardware(probe2, err, &noUsage) &&
                      probe2.discovered && probe2.argbChannels == 3,
                  "probe: usage unknown par bhi identity se detection");
        }
        // Apply after probe: cached path, still no new enumeration.
        driver.setSelectedChannels({"argb1"});
        EffectSettings s;
        s.effect = "rainbow";
        CHECK(driver.apply(auraRecord(), s, err) &&
                  transport->enumerations == 1,
              "apply after probe needs no enumeration");
    }

    // ---- vendor process index ----
    {
        CHECK(isVendorProcessName("LightingService.exe") &&
                  isVendorProcessName("lightingservice") &&
                  isVendorProcessName("MSIAfterburner64.exe") &&
                  !isVendorProcessName("ordinary-app.exe") &&
                  !isVendorProcessName(""),
              "vendor process name index, case and .exe insensitive");
        auto matches = matchVendorProcesses(
            {"chrome.exe", "LightingService.exe", "MSIAfterburner.exe",
             "explorer.exe"});
        bool service = false, companion = false;
        for (const auto& m : matches) {
            if (m.application == "ASUS Aura Services") service = m.serviceName;
            if (m.application == "MSI Afterburner") companion = !m.controlsRgb;
        }
        CHECK(matches.size() == 2 && service && companion,
              "process match keeps service and companion facts");
    }

    // ---- adaptive polling / debounce ----
    {
        AdaptivePollPolicy policy(2000, 60000);
        CHECK(policy.nextIntervalMs(true, false, true) == 2000,
              "adaptive polling starts at base interval");
        policy.onScanResult(false);
        CHECK(policy.currentIntervalMs() == 4000, "unchanged scan doubles");
        policy.onScanResult(false);
        policy.onScanResult(false);
        CHECK(policy.currentIntervalMs() == 16000 &&
                  policy.unchangedStreak() == 3,
              "unchanged scans keep backing off");
        for (int i = 0; i < 10; ++i) policy.onScanResult(false);
        CHECK(policy.currentIntervalMs() == 60000,
              "backoff capped at max interval");
        policy.onScanResult(true);
        CHECK(policy.currentIntervalMs() == 2000 &&
                  policy.unchangedStreak() == 0,
              "changed scan resets to base");
        policy.onScanResult(false);
        policy.onUserActivity();
        CHECK(policy.currentIntervalMs() == 2000,
              "user activity resets to base");
        CHECK(policy.nextIntervalMs(false, false, true) == 0,
              "automatic detection off means no polling");
        CHECK(policy.nextIntervalMs(true, true, true) >= 10000 &&
                  policy.nextIntervalMs(true, false, false) >= 10000,
              "event-driven or hidden window keeps background floor");
        // Debounce burst: deadline bound from the first event.
        AdaptivePollPolicy burst;
        CHECK(burst.onDeviceEvent(1000, 250, 2000) == 250,
              "first device event settles 250 ms");
        CHECK(burst.onDeviceEvent(1100, 250, 2000) == 250,
              "burst event re-settles inside the deadline");
        CHECK(burst.onDeviceEvent(2900, 250, 2000) == 100,
              "burst deadline caps delay, scan never postponed forever");
        CHECK(burst.onDeviceEvent(3100, 250, 2000) == 0,
              "past deadline means check now");
        burst.onDeviceCheckDone();
        CHECK(!burst.deviceBurstPending() &&
                  burst.onDeviceEvent(5000, 250, 2000) == 250,
              "burst resets after the check runs");
    }

    // ---- async bounded logger ----
    {
        fs::path file = fs::temp_directory_path() / "nrgb-opt-test.log";
        std::error_code ec;
        fs::remove(file, ec);
        fs::remove(file.string() + ".1", ec);
        {
            Logger logger(file.string());
            logger.setMaxQueuedLines(4096);
            for (int i = 0; i < 2000; ++i)
                logger.info("opt", "line " + std::to_string(i));
            logger.flush();
            std::string all = readAll(file);
            CHECK(all.find("line 0") != std::string::npos &&
                      all.find("line 1999") != std::string::npos &&
                      logger.recentEntries().size() == 500 &&
                      logger.droppedCount() == 0,
                  "async logger writes all lines, ring bounded at 500");
            // Error is a sync barrier: visible without flush().
            logger.error("opt", "evidence line");
            CHECK(readAll(file).find("evidence line") !=
                      std::string::npos,
                  "error line is in the file before log() returns");
        }
        // Bounded queue: tiny cap, flood, drops are counted.
        {
            Logger logger(file.string());
            logger.setMaxQueuedLines(8);
            for (int i = 0; i < 5000; ++i)
                logger.info("opt", "flood " + std::to_string(i));
            logger.flush();
            CHECK(logger.queuedLines() == 0,
                  "bounded queue drains after flood");
            // Dropped may be zero on a fast disk; the invariant is
            // that the queue never exceeded its bound, which the
            // cap enforces by construction. Count is reported.
            std::printf("INFO flood dropped=%llu\n",
                        (unsigned long long)logger.droppedCount());
        }
        // Cancellation: shutdown without drain joins promptly and
        // later log() calls stay in memory only.
        {
            Logger logger(file.string());
            for (int i = 0; i < 500; ++i)
                logger.info("opt", "cancel " + std::to_string(i));
            auto start = std::chrono::steady_clock::now();
            logger.shutdown(false);
            double ms = std::chrono::duration<double, std::milli>(
                            std::chrono::steady_clock::now() - start)
                            .count();
            logger.info("opt", "after shutdown");
            CHECK(ms < 5000 &&
                      logger.lastLine().find("after shutdown") !=
                          std::string::npos,
                  "shutdown(false) cancels pending and joins promptly");
            logger.shutdown(true);  // idempotent
            CHECK(true, "second shutdown is safe");
        }
        // Drain shutdown keeps every line.
        fs::remove(file, ec);
        {
            Logger logger(file.string());
            for (int i = 0; i < 300; ++i)
                logger.info("opt", "drain " + std::to_string(i));
            logger.shutdown(true);
        }
        CHECK(readAll(file).find("drain 299") != std::string::npos,
              "shutdown(true) drains queued lines to file");
        // Rotation stays bounded over a long session.
        {
            Logger logger(file.string());
            logger.setMaxFileBytes(64 * 1024);
            for (int i = 0; i < 20000; ++i)
                logger.info("opt", "long session " + std::to_string(i));
            logger.flush();
        }
        auto size = fs::file_size(file, ec);
        auto size1 = fs::file_size(file.string() + ".1", ec);
        CHECK(!ec && size <= 64 * 1024 + 128 && size1 <= 64 * 1024 + 128,
              "log files stay bounded by rotation cap");
        fs::remove(file, ec);
        fs::remove(file.string() + ".1", ec);
    }

    // ---- rainbow fast path matches the reference conversion ----
    {
        EffectsEngine engine;
        EffectParams params;
        params.kind = EffectKind::Rainbow;
        params.speed = 50;
        auto frame = engine.render(params, 120, 0);
        bool exact = frame.size() == 120;
        for (int i = 0; i < 120 && exact; ++i) {
            double x = (double)i / 119.0;
            RgbColor want = hsvToRgb(x * 360.0, 1.0, 1.0);
            exact = frame[i].r == want.r && frame[i].g == want.g &&
                    frame[i].b == want.b;
        }
        CHECK(exact, "rainbow fast path matches hsvToRgb at phase 0");
        // Long session: buffer capacity stable, no growth.
        size_t cap = engine.bufferCapacity();
        size_t sink = 0;
        for (int i = 0; i < 20000; ++i)
            sink += engine.render(params, 120, i * 16)[0].r;
        CHECK(engine.bufferCapacity() == cap && sink > 0,
              "20000 frames reuse the same frame buffer");
    }

    std::printf("%d checks, %d failures\n", checks, failures);
    if (failures) {
        std::printf("OPTIMIZATION TESTS FAILED\n");
        return 1;
    }
    std::printf("OPTIMIZATION TESTS PASSED\n");
    return 0;
}
