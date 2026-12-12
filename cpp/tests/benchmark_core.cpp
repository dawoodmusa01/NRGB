// N/RGB core benchmarks — measured numbers only, koi target claim nahi.
// Standalone hai (CMakeLists doosra worker sambhal raha hai):
//   g++ -std=c++20 -O2 -Icpp/include cpp/tests/benchmark_core.cpp \
//       -Lbuild-master -lurgb_core -o /tmp/benchmark_core
//   /tmp/benchmark_core data/device-database.json
// Hardware ko kuch nahi likhta; sirf CPU/memory naapta hai.
#include "urgb/device_database.hpp"
#include "urgb/effects_engine.hpp"
#include "urgb/profiles.hpp"
#include "urgb/safety.hpp"
#include "urgb/selection.hpp"
#include <chrono>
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
    return 0;
}
