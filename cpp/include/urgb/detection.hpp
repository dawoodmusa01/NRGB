#pragma once
#include "urgb/device_database.hpp"
#include "urgb/hid_transport.hpp"
#include <string>
#include <vector>

namespace urgb {

// Device Detection Engine (Stage 2): enumerate HID interfaces, match
// against the verified database by VID/PID, and report honest presence.
// Anything enumerated but not in the database becomes UNKNOWN HARDWARE
// and can never receive commands. RAM is never probed here: Dawood's
// order is no RAM test, no SMBus access, until he says so.
struct DetectionResult {
    std::vector<DeviceRecord> devices;  // database records + unknown finds
    bool transportAvailable = false;
};

class DetectionEngine {
public:
    DetectionEngine(const DeviceDatabase& database,
                    std::shared_ptr<IHidTransport> transport)
        : database_(database), transport_(std::move(transport)) {}
    DetectionResult scan() const;
private:
    const DeviceDatabase& database_;
    std::shared_ptr<IHidTransport> transport_;
};

} // namespace urgb
