#pragma once
#include "urgb/device_database.hpp"
#include "urgb/hid_transport.hpp"
#include <string>
#include <vector>

namespace urgb {

// Device Detection Engine: enumerate HID interfaces, match against the
// database tiers by VID/PID, and report honest presence.
//
// - Tier 1 (verified records): presence marked on the record itself.
// - Tier 2 exact model: present hardware is named (DETECTED ONLY or
//   UNSUPPORTED) -- pehchan hai, command kabhi nahi.
// - Tier 2 vendor-family only: present hardware stays UNKNOWN HARDWARE,
//   sirf maker ka naam saath likha jata hai; model ka andaza nahi.
// - Kuch bhi match na ho: UNKNOWN HARDWARE, command kabhi nahi.
// - RAM/SMBus records kabhi probe nahi hote (Dawood ka order: no RAM
//   test, no SMBus access) aur identification RAM records screen par
//   aate hi nahi.
struct DetectionResult {
    std::vector<DeviceRecord> devices;  // verified records + present finds
    bool transportAvailable = false;
    int exactIdentified = 0;   // tier 2 exact model finds (present)
    int vendorFamilyOnly = 0;  // sirf maker pakka (present, UNKNOWN)
    int unknown = 0;           // bilkul anjaan (present, UNKNOWN)
};

class DetectionEngine {
public:
    DetectionEngine(const DeviceDatabase& database,
                    std::shared_ptr<IHidTransport> transport)
        : database_(database), transport_(std::move(transport)) {}
    DetectionResult scan() const;
    // Same scan over a caller-enumerated HID list, so one check
    // pass enumerates the machine once and shares it with the
    // controller probe. transportAvailable reports true: the list
    // came from a real enumeration.
    DetectionResult scan(const std::vector<HidDeviceInfo>& enumerated) const;
private:
    const DeviceDatabase& database_;
    std::shared_ptr<IHidTransport> transport_;
};

} // namespace urgb
