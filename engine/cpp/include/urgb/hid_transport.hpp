#pragma once
#include <cstdint>
#include <cctype>
#include <memory>
#include <optional>
#include <span>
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

// One feature-report value field exactly as the device's own HID
// report descriptor declares it. Drivers that speak a documented
// standard (HID LampArray, usage page 0x59) locate fields through
// this list and let the OS place values at the descriptor's real
// bit offsets -- report IDs and layouts are never guessed.
struct HidField {
    uint16_t usagePage = 0;
    uint16_t usage = 0;
    uint8_t reportId = 0;
    uint16_t linkCollection = 0;
    uint16_t bitSize = 0;
    uint16_t reportCount = 0;
    int32_t logicalMin = 0;
    int32_t logicalMax = 0;
};

class IHidSession {
public:
    virtual ~IHidSession() = default;
    virtual bool writeReport(const std::vector<uint8_t>& report, std::string& error) = 0;
    // Zero-allocation write for fixed-size packet buffers. Default
    // forwards through a temporary vector (mocks); the Windows
    // session overrides it and writes the span directly.
    virtual bool writeReport(std::span<const uint8_t> report,
                             std::string& error) {
        return writeReport(
            std::vector<uint8_t>(report.begin(), report.end()), error);
    }
    // Returns false with empty error on timeout (no report arrived).
    virtual bool readReport(std::vector<uint8_t>& report, int timeoutMs, std::string& error) = 0;
    virtual bool setFeature(const std::vector<uint8_t>& report, std::string& error) = 0;
    virtual bool getFeature(uint8_t reportId, size_t size,
                            std::vector<uint8_t>& report, std::string& error) = 0;
    // Descriptor-declared feature fields. Empty where the platform
    // cannot expose them; callers must then refuse, never guess.
    virtual std::vector<HidField> featureFields() { return {}; }
    // Place/read one field's value inside a report buffer whose
    // first byte is the field's report ID. Default: unsupported.
    virtual bool setFieldValue(std::vector<uint8_t>& report,
                               const HidField& field, uint32_t value,
                               std::string& error) {
        (void)report; (void)field; (void)value;
        error = "HID field access is not available on this platform";
        return false;
    }
    virtual bool getFieldValue(const std::vector<uint8_t>& report,
                               const HidField& field, uint32_t& value,
                               std::string& error) {
        (void)report; (void)field; (void)value;
        error = "HID field access is not available on this platform";
        return false;
    }
};

// Parse VID/PID out of a Windows HID device path
// (\\?\hid#vid_0b05&pid_19af#...), case-insensitive, exactly four
// hex digits each. Returns nullopt when the format is unexpected;
// callers must then fall back to opening the device (full scan),
// never guess an identity.
inline std::optional<std::pair<uint16_t, uint16_t>> parseHidPathVidPid(
    const std::string& path) {
    auto parseField = [&path](const char* key) -> std::optional<uint16_t> {
        const size_t keyLen = 4;  // "vid_" / "pid_"
        for (size_t i = 0; i + keyLen + 4 <= path.size(); ++i) {
            bool match = true;
            for (size_t k = 0; k < keyLen; ++k)
                if (std::tolower((unsigned char)path[i + k]) != key[k]) {
                    match = false;
                    break;
                }
            if (!match) continue;
            unsigned value = 0;
            for (size_t k = 0; k < 4; ++k) {
                char ch = path[i + keyLen + k];
                value <<= 4;
                if (ch >= '0' && ch <= '9') value += (unsigned)(ch - '0');
                else if (ch >= 'a' && ch <= 'f') value += (unsigned)(10 + ch - 'a');
                else if (ch >= 'A' && ch <= 'F') value += (unsigned)(10 + ch - 'A');
                else return std::nullopt;
            }
            // A fifth hex digit means this is not the standard
            // vid_xxxx field; refuse rather than truncate.
            size_t after = i + keyLen + 4;
            if (after < path.size() &&
                std::isxdigit((unsigned char)path[after]))
                return std::nullopt;
            return (uint16_t)value;
        }
        return std::nullopt;
    };
    auto vid = parseField("vid_");
    auto pid = parseField("pid_");
    if (!vid || !pid || *vid == 0 || *pid == 0) return std::nullopt;
    return std::make_pair(*vid, *pid);
}

class IHidTransport {
public:
    virtual ~IHidTransport() = default;
    virtual std::vector<HidDeviceInfo> enumerate() = 0;
    // Full enumeration: usage/report lengths resolved for every
    // interface, including vendors outside the fast-path candidate
    // set (generic HID LampArray discovery needs this). Default is
    // plain enumerate(); the Windows transport overrides it.
    virtual std::vector<HidDeviceInfo> enumerateFull() {
        return enumerate();
    }
    virtual std::unique_ptr<IHidSession> open(const HidDeviceInfo& info, std::string& error) = 0;
    // Match inside an already-enumerated list. Enumeration opens
    // every HID interface on the machine, so one scan pass must
    // enumerate once and share the list (detection + probe + apply
    // used to enumerate three times per check, and again on every
    // apply). The pointer borrows from the caller's list.
    static const HidDeviceInfo* findIn(
        const std::vector<HidDeviceInfo>& list, uint16_t vid, uint16_t pid,
        uint16_t usagePage = 0) {
        for (const auto& d : list)
            if (d.vid == vid && d.pid == pid &&
                (usagePage == 0 || d.usagePage == usagePage))
                return &d;
        return nullptr;
    }
    static const HidDeviceInfo* findUsageIn(
        const std::vector<HidDeviceInfo>& list, uint16_t vid, uint16_t pid,
        uint16_t usagePage, uint16_t usage) {
        for (const auto& d : list)
            if (d.vid == vid && d.pid == pid && d.usagePage == usagePage &&
                d.usage == usage)
                return &d;
        return nullptr;
    }
    // First interface matching VID/PID (and usage page when non-zero).
    const HidDeviceInfo* find(uint16_t vid, uint16_t pid, uint16_t usagePage = 0) {
        cache_ = enumerate();
        return findIn(cache_, vid, pid, usagePage);
    }
    // Exact collection match. Some controllers expose several collections
    // on one usage page; picking the first can silently send lighting
    // reports to a collection that ignores them.
    const HidDeviceInfo* findUsage(uint16_t vid, uint16_t pid,
                                   uint16_t usagePage, uint16_t usage) {
        cache_ = enumerate();
        return findUsageIn(cache_, vid, pid, usagePage, usage);
    }
private:
    std::vector<HidDeviceInfo> cache_;
};

// Native transport for the host OS, or nullptr where unsupported
// (non-Windows build machines). Callers must handle nullptr honestly:
// detection reports "pata nahi chal saka", never fake presence.
std::shared_ptr<IHidTransport> createPlatformHidTransport();

} // namespace urgb
