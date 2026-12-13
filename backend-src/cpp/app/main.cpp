// Foundation entry point. The Qt 6 Widgets UI (Stage 6) builds as the
// urgb_ui target where Qt6 is available; this console entry verifies the
// core loads its database and reports honest device states.
#include "urgb/config.hpp"
#include "urgb/device_database.hpp"
#include "urgb/logger.hpp"
#include "urgb/ownership.hpp"
#include "urgb/ui_model.hpp"
#include <cstdio>
#include <filesystem>

int main(int argc, char** argv) {
    urgb::Logger logger;
    std::filesystem::path dbPath = argc > 1 ? argv[1] : "data/device-database.json";
    urgb::DeviceDatabase db;
    std::string error;
    if (!db.load(dbPath, error)) {
        std::printf("device database load failed: %s\n", error.c_str());
        return 1;
    }
    urgb::OwnershipManager ownership;
    for (const auto& d : db.devices()) {
        ownership.registerDevice(d);
        // UI/console par generic naam hi; model naam sirf database/logs mein.
        std::printf("%s | %s | %s | commands: %s\n", d.id.c_str(),
                    urgb::genericDisplayName(d.category).c_str(),
                    urgb::toString(d.status),
                    urgb::mayReceiveCommands(d.status) ? "allowed after select" : "never");
    }
    std::printf("foundation core OK, %zu device records\n", db.devices().size());
    return 0;
}
