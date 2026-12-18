// N/RGB core benchmarks — measured numbers only, koi target claim nahi.
// Standalone hai (CMakeLists doosra worker sambhal raha hai):
//   g++ -std=c++20 -O2 -Icpp/include cpp/tests/benchmark_core.cpp \
//       -Lbuild-master -lurgb_core -o /tmp/benchmark_core
//   /tmp/benchmark_core data/device-database.json
// Hardware ko kuch nahi likhta; sirf CPU/memory naapta hai.
#include "urgb/board_lighting_driver.hpp"
#include "urgb/backend_registry.hpp"
#include "urgb/pages.hpp"
#include "urgb/security.hpp"
#include "urgb/conflict.hpp"
#include "urgb/detection.hpp"
#include "urgb/device_database.hpp"
#include "urgb/logger.hpp"
#include "urgb/effects_engine.hpp"
#include "urgb/profiles.hpp"
#include "urgb/safety.hpp"
#include "urgb/selection.hpp"
#include <chrono>
#include <ctime>
#include <memory>
#include <thread>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

using namespace urgb;
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

static double msSince(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start)
        .count();
}
static long rssKb() {
    std::ifstream in("/proc/self/status");
    std::string line;
    while (std::getline(in, line))
        if (line.rfind("VmRSS:", 0) == 0)
            return std::stol(line.substr(6));
    return -1;
}


// Fake HID transport: counts enumerations/opens/writes so the HID
// traffic of an apply (and of a repeated identical apply) is a
// measured number, not a claim. Simulation only, no hardware.
struct BenchSession : IHidSession {
    int* writes;
    explicit BenchSession(int* w) : writes(w) {}
    bool writeReport(const std::vector<uint8_t>&, std::string&) override {
        ++*writes; return true;
    }
    bool readReport(std::vector<uint8_t>&, int, std::string&) override {
        return false;
    }
    bool setFeature(const std::vector<uint8_t>&, std::string&) override {
        return true;
    }
    bool getFeature(uint8_t, size_t, std::vector<uint8_t>& r,
                    std::string&) override { r.clear(); return true; }
};
struct BenchTransport : IHidTransport {
    int enumerations = 0, opens = 0, writes = 0;
    int extraDevices = 0;  // unknown HID interfaces beside the motherboard lighting one
    std::vector<HidDeviceInfo> enumerate() override {
        ++enumerations;
        std::vector<HidDeviceInfo> out;
        HidDeviceInfo info;
        info.path = "fake-motherboard lighting"; info.vid = 0x0B05; info.pid = 0x19AF;
        info.usagePage = 0xFF72; info.usage = 0x00A1;
        out.push_back(info);
        for (int i = 0; i < extraDevices; ++i) {
            HidDeviceInfo u;
            u.path = "fake-unknown-" + std::to_string(i);
            u.vid = (uint16_t)(0x1000 + i); u.pid = (uint16_t)(0x2000 + i);
            u.usagePage = 0x0001; u.usage = 0x0002;
            out.push_back(u);
        }
        return out;
    }
    std::unique_ptr<IHidSession> open(const HidDeviceInfo&,
                                      std::string&) override {
        ++opens;
        return std::make_unique<BenchSession>(&writes);
    }
};
static DeviceRecord benchBoardLightingRecord() {
    DeviceRecord d;
    d.id = "asus-board-lighting-0b05-19af"; d.manufacturer = "ASUS";
    d.model = "motherboard LED controller"; d.category = "motherboard";
    d.connection = "usb-hid"; d.vid = 0x0B05; d.pid = 0x19AF;
    d.status = CompatibilityStatus::PartiallySupported;
    for (const auto& e : boardLightingEffects()) d.effects.push_back(e.name);
    d.brightnessSupport = true; d.speedSupport = true;
    d.saveRestoreSupport = true; d.present = true;
    return d;
}
static BoardLightingProbeResult benchProbe() {
    BoardLightingProbeResult pr;
    pr.present = true; pr.discovered = true;
    pr.firmware = "AULA3-AR32-0309"; pr.argbChannels = 3;
    pr.rgbHeaders = 1; pr.mainboardLeds = 0;
    pr.headerMaxLeds = {120, 120, 120};
    pr.headerConfiguredLeds = {60, 60, 60};
    return pr;
}

int main(int argc, char** argv) {
    std::string dbPath = argc > 1 ? argv[1] : "data/device-database.json";
    std::printf("RSS start: %ld kB\n", rssKb());

    // Effects frame time (120 LEDs = 3 headers x 40, 360 = bhara frame)
    for (int leds : {120, 360}) {
        for (EffectKind kind : {EffectKind::Rainbow, EffectKind::Meteor,
                                EffectKind::Wave, EffectKind::Custom}) {
            EffectsEngine engine;
            EffectParams params;
            params.kind = kind;
            params.colors = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}};
            params.keyframes = {{0, {255, 0, 0}, 100}, {2000, {0, 0, 255}, 50}};
            engine.render(params, leds, 0);
            const int iterations = 5000;
            auto start = Clock::now();
            size_t sink = 0;
            for (int i = 0; i < iterations; ++i)
                sink += engine.render(params, leds, i * 16)[0].r;
            double total = msSince(start);
            std::printf("effects %-8s %3d LEDs: %.4f ms/frame avg "
                        "(%d frames, sink=%zu)\n",
                        toString(kind), leds, total / iterations, iterations,
                        sink);
        }
    }

    // Database load (verified + identification tiers)
    {
        const int iterations = 20;
        auto start = Clock::now();
        size_t devices = 0, ident = 0;
        for (int i = 0; i < iterations; ++i) {
            DeviceDatabase db;
            std::string err;
            if (!db.load(dbPath, err)) {
                std::printf("database load FAIL: %s\n", err.c_str());
                return 1;
            }
            devices = db.devices().size();
            ident = db.identificationRecords().size();
        }
        std::printf("database load: %.3f ms avg (%zu verified + %zu "
                    "identification records)\n",
                    msSince(start) / iterations, devices, ident);
    }

    // Profile save/load (atomic write + fsync samet)
    {
        fs::path dir = fs::temp_directory_path() / "nrg-benchmark-profiles";
        fs::remove_all(dir);
        ProfileStore store(dir);
        Profile profile;
        profile.name = "Benchmark";
        for (int i = 0; i < 20; ++i)
            profile.devices["device-" + std::to_string(i)] =
                {true, {"rainbow", {10, 20, 30}, 80, 40, "forward"}};
        std::string err;
        const int iterations = 50;
        auto start = Clock::now();
        for (int i = 0; i < iterations; ++i)
            if (!store.save(profile, err)) {
                std::printf("profile save FAIL: %s\n", err.c_str());
                return 1;
            }
        std::printf("profile save (20 devices, atomic+fsync): %.3f ms avg\n",
                    msSince(start) / iterations);
        start = Clock::now();
        for (int i = 0; i < iterations; ++i) {
            Profile loaded; bool recovered = false;
            if (!store.load("Benchmark", loaded, err, recovered)) {
                std::printf("profile load FAIL: %s\n", err.c_str());
                return 1;
            }
        }
        std::printf("profile load (20 devices): %.3f ms avg\n",
                    msSince(start) / iterations);
        fs::remove_all(dir);
    }

    // Core memory ishara: object sizes + database ke baad RSS
    {
        DeviceDatabase db;
        std::string err;
        db.load(dbPath, err);
        std::printf("sizeof: DeviceRecord=%zu SafetySupervisor=%zu "
                    "SelectionManager=%zu EffectsEngine=%zu\n",
                    sizeof(DeviceRecord), sizeof(SafetySupervisor),
                    sizeof(SelectionManager), sizeof(EffectsEngine));
        std::printf("RSS database load ke baad: %ld kB "
                    "(%zu+%zu records memory mein)\n",
                    rssKb(), db.devices().size(),
                    db.identificationRecords().size());
    }
    
    // ---- Phase 2 sections (Linux VM simulation; Windows numbers
    // ---- stay UNVERIFIED until measured on the real PC) ----

    // Device scanning: detection over 32 HID interfaces (1 motherboard lighting +
    // 31 unknown) against the full database, and vendor-process
    // matching over 300 running-process names (2 of them vendor).
    {
        DeviceDatabase db;
        std::string err;
        db.load(dbPath, err);
        auto transport = std::make_shared<BenchTransport>();
        transport->extraDevices = 31;
        DetectionEngine detection(db, transport);
        const int iterations = 200;
        auto start = Clock::now();
        size_t found = 0;
        for (int i = 0; i < iterations; ++i)
            found = detection.scan().devices.size();
        std::printf("detection scan (32 HID, full database): %.4f ms avg "
                    "(%zu rows, %d enumerations)\n",
                    msSince(start) / iterations, found,
                    transport->enumerations);
        std::vector<std::string> processes;
        for (int i = 0; i < 298; ++i)
            processes.push_back("ordinary-app-" + std::to_string(i) + ".exe");
        processes.push_back("mb-rgb-service.exe");
        processes.push_back("gpu-telemetry.exe");
        start = Clock::now();
        size_t matches = 0;
        for (int i = 0; i < iterations; ++i)
            matches = matchVendorProcesses(processes).size();
        std::printf("vendor process match (300 names): %.4f ms avg "
                    "(%zu matches)\n",
                    msSince(start) / iterations, matches);
        // No-device scan: no transport at all, honest unknown.
        DetectionEngine noDevice(db, nullptr);
        start = Clock::now();
        for (int i = 0; i < iterations; ++i)
            found = noDevice.scan().devices.size();
        std::printf("no-device scan (no transport): %.4f ms avg\n",
                    msSince(start) / iterations);
    }

    // HID traffic: identical apply repeated, alternating colours,
    // and a direct frame. Writes/enumerations/opens are counted.
    {
        auto transport = std::make_shared<BenchTransport>();
        BoardLightingDriver driver(transport);
        driver.adoptProbeResult(benchProbe());
        driver.setSelectedChannels({"argb1", "argb2", "argb3"});
        EffectSettings s;
        s.effect = "static"; s.color = {255, 0, 0};
        std::string err;
        auto start = Clock::now();
        for (int i = 0; i < 100; ++i) driver.apply(benchBoardLightingRecord(), s, err);
        std::printf("HID identical static apply x100: %.3f ms total, "
                    "%d writes, %d enumerations, %d opens\n",
                    msSince(start), transport->writes,
                    transport->enumerations, transport->opens);
        transport->writes = transport->enumerations = transport->opens = 0;
        start = Clock::now();
        for (int i = 0; i < 100; ++i) {
            s.color = (i % 2) ? RgbColor{255, 0, 0} : RgbColor{0, 0, 255};
            driver.apply(benchBoardLightingRecord(), s, err);
        }
        std::printf("HID alternating colour apply x100: %.3f ms total, "
                    "%d writes, %d enumerations, %d opens\n",
                    msSince(start), transport->writes,
                    transport->enumerations, transport->opens);
        transport->writes = transport->enumerations = transport->opens = 0;
        s.effect = "direct"; s.color = {10, 200, 30};
        start = Clock::now();
        for (int i = 0; i < 20; ++i) driver.apply(benchBoardLightingRecord(), s, err);
        std::printf("HID identical direct apply x20 (3x60 LEDs): %.3f ms "
                    "total, %d writes, %d enumerations, %d opens\n",
                    msSince(start), transport->writes,
                    transport->enumerations, transport->opens);
    }

    // Logging: 20000 info lines to a temp file (bounded rotation
    // applies), caller time + resulting file size + ring size.
    {
        fs::path file = fs::temp_directory_path() / "nrg-benchmark.log";
        fs::remove(file); fs::remove(file.string() + ".1");
        long rssBefore = rssKb();
        auto start = Clock::now();
        double callerMs = 0;
        {
            Logger logger(file.string());
            for (int i = 0; i < 20000; ++i)
                logger.info("bench", "entry " + std::to_string(i));
            callerMs = msSince(start);
            logger.flush();
            std::printf("logger 20000 info lines: %.3f ms caller, "
                        "%.3f ms caller+flush, recent ring %zu, "
                        "RSS %ld -> %ld kB\n",
                        callerMs, msSince(start),
                        logger.recentEntries().size(), rssBefore, rssKb());
        }
        std::error_code ec;
        auto size = fs::file_size(file, ec);
        std::printf("logger file size after 20000 lines: %zu bytes "
                    "(rotation cap applies)\n", ec ? (size_t)0 : (size_t)size);
        fs::remove(file); fs::remove(file.string() + ".1");
    }

    // Idle / no-device CPU: process CPU time burned while simply
    // waiting 500 ms with nothing scheduled (event-driven idle).
    {
        std::clock_t cpu0 = std::clock();
        auto start = Clock::now();
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        double wall = msSince(start);
        double cpu = 1000.0 * (std::clock() - cpu0) / CLOCKS_PER_SEC;
        std::printf("idle wait 500 ms: wall %.1f ms, process CPU %.2f ms "
                    "(%.2f%% of one core)\n",
                    wall, cpu, wall > 0 ? 100.0 * cpu / wall : 0.0);
    }

    // Prolonged session growth: 20000 rainbow frames (360 LEDs) +
    // 50000 log lines into a capped logger; RSS before/after.
    {
        long rssBefore = rssKb();
        EffectsEngine engine;
        EffectParams params;
        params.kind = EffectKind::Rainbow;
        size_t sink = 0;
        for (int i = 0; i < 20000; ++i)
            sink += engine.render(params, 360, i * 16)[0].r;
        fs::path file = fs::temp_directory_path() / "nrg-benchmark-long.log";
        fs::remove(file); fs::remove(file.string() + ".1");
        {
            Logger logger(file.string());
            logger.setMaxFileBytes(256 * 1024);
            for (int i = 0; i < 50000; ++i)
                logger.info("bench", "long session entry " +
                                         std::to_string(i));
            logger.flush();
        }
        std::error_code ec;
        auto size = fs::file_size(file, ec);
        auto size1 = fs::file_size(file.string() + ".1", ec);
        std::printf("prolonged session (20000 frames + 50000 log lines): "
                    "RSS %ld -> %ld kB, log files %zu + %zu bytes, "
                    "sink=%zu\n",
                    rssBefore, rssKb(), ec ? (size_t)0 : (size_t)size,
                    (size_t)size1, sink);
        fs::remove(file); fs::remove(file.string() + ".1");
    }
    // Phase 3 backend registry overhead: one-time build, lookups,
    // identification, command authorisation and status-page build.
    {
        auto t0 = Clock::now();
        const auto& reg = backendRegistry();
        double buildMs = msSince(t0);
        BackendCounts counts = backendCounts();
        const int reps = 20000;
        t0 = Clock::now();
        size_t sink = 0;
        for (int i = 0; i < reps; ++i) {
            const BackendDescriptor* b = findBackend("msi-board");
            sink += b ? b->exactIds.size() : 0;
            const BackendDescriptor* id = identifyBackend(0x0B05, 0x19AF);
            sink += id ? 1 : 0;
        }
        double lookupMs = msSince(t0);
        DeviceRecord dev = benchBoardLightingRecord();
        const BackendDescriptor* asus = findBackend("asus-board-lighting-verified");
        std::string err;
        t0 = Clock::now();
        int allowed = 0;
        for (int i = 0; i < reps; ++i)
            if (authorizeBackendCommand(*asus, dev, err)) ++allowed;
        double authMs = msSince(t0);
        t0 = Clock::now();
        size_t rows = 0;
        for (int i = 0; i < 200; ++i) rows += buildBackendStatusPage().rows.size();
        double pageMs = msSince(t0);
        std::printf("backend registry: %zu backends, build %.4f ms, "
                    "find+identify x%d %.3f ms (%.4f us each), "
                    "authorize x%d %.3f ms, status page x200 %.3f ms, "
                    "mayCommand=%d sdkBundled=%d sink=%zu rows=%zu "
                    "allowed=%d\n",
                    reg.size(), buildMs, reps, lookupMs,
                    lookupMs * 1000.0 / reps, reps, authMs, pageMs,
                    counts.mayCommand, counts.sdkBundled, sink, rows,
                    allowed);
        std::printf("sha256 1KiB x1000: ");
        std::string blob(1024, 'x');
        t0 = Clock::now();
        size_t h = 0;
        for (int i = 0; i < 1000; ++i) h += sha256Hex(blob).size();
        std::printf("%.3f ms (sink=%zu)\n", msSince(t0), h);
    }
    std::printf("RSS end: %ld kB\n", rssKb());
    return 0;
}
