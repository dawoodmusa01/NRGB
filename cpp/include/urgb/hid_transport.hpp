#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace urgb {

// Platform HID abstraction. The Windows implementation uses native
// SetupAPI + hid.dll (no third-party runtime, no background polling).
// Tests inject a mock transport; mocks never prove hardware support.
struct HidDeviceInfo {
    std::string path;            // OS device path (Windows) or mock id
    uint16_t vid = 0;
    uint16_t pid = 0;
    uint16_t usagePage = 0;
    uint16_t usage = 0;
    uint16_t inputReportLength = 0;
    uint16_t outputReportLength = 0;
    uint16_t featureReportLength = 0;
};

class IHidSession {
public:
    virtual ~IHidSession() = default;
    virtual bool writeReport(const std::vector<uint8_t>& report, std::string& error) = 0;
    // Returns false with empty error on timeout (no report arrived).
    virtual bool readReport(std::vector<uint8_t>& report, int timeoutMs, std::string& error) = 0;
    virtual bool setFeature(const std::vector<uint8_t>& report, std::string& error) = 0;
    virtual bool getFeature(uint8_t reportId, size_t size,
                            std::vector<uint8_t>& report, std::string& error) = 0;
};

class IHidTransport {
public:
    virtual ~IHidTransport() = default;
    virtual std::vector<HidDeviceInfo> enumerate() = 0;
    virtual std::unique_ptr<IHidSession> open(const HidDeviceInfo& info, std::string& error) = 0;
    // First interface matching VID/PID (and usage page when non-zero).
    const HidDeviceInfo* find(uint16_t vid, uint16_t pid, uint16_t usagePage = 0) {
        cache_ = enumerate();
        for (const auto& d : cache_)
            if (d.vid == vid && d.pid == pid && (usagePage == 0 || d.usagePage == usagePage))
                return &d;
        return nullptr;
    }
    // Exact collection match. Some controllers expose several collections
    // on one usage page; picking the first can silently send lighting
    // reports to a collection that ignores them.
    const HidDeviceInfo* findUsage(uint16_t vid, uint16_t pid,
                                   uint16_t usagePage, uint16_t usage) {
        cache_ = enumerate();
        for (const auto& d : cache_)
            if (d.vid == vid && d.pid == pid && d.usagePage == usagePage &&
                d.usage == usage)
                return &d;
        return nullptr;
    }
private:
    std::vector<HidDeviceInfo> cache_;
};

// Native transport for the host OS, or nullptr where unsupported
// (non-Windows build machines). Callers must handle nullptr honestly:
// detection reports "pata nahi chal saka", never fake presence.
std::shared_ptr<IHidTransport> createPlatformHidTransport();

} // namespace urgb
