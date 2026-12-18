#pragma once
#include "urgb/types.hpp"
#include <map>
#include <string>
#include <vector>

namespace urgb {

struct ConflictInfo {
    std::string application;      // e.g. "Motherboard Lighting Service"
    std::string processOrService;
    std::string deviceId;
    std::string reason;
    std::string currentOwner;     // "vendor", "us", "none"
    std::string resolution;       // safe options only, never terminate vendor
};

// Ownership + conflict rules (spec Stage 3 and Stage 5).
// - One device, one owner. Vendor-owned device stays read-only for us.
// - Deselect stops commands, releases ownership, asks driver to restore
//   when supported; otherwise a clear warning is returned.
// - This manager never terminates, disables or uninstalls vendor software
//   (Motherboard Lighting Service included) and never touches BIOS settings.
// Thread-affinity: ye manager single-thread (UI thread) ke liye hai;
// doosre thread se bulana ho to caller bahar se serialize kare.
// Logger is ke bar-aks thread-safe hai.
class OwnershipManager {
public:
    void registerDevice(const DeviceRecord& device);
    void setConflict(ConflictInfo conflict);
    void clearConflict(const std::string& deviceId);
    bool hasConflict(const std::string& deviceId) const;
    const ConflictInfo* conflict(const std::string& deviceId) const;

    // Returns false with a user-facing reason when selection is not allowed.
    bool select(const std::string& deviceId, std::string& reason);
    // warning is set when lighting restoration is not supported.
    bool deselect(const std::string& deviceId, std::string& warning);
    bool isSelected(const std::string& deviceId) const;
    bool mayWrite(const std::string& deviceId) const;
    std::vector<std::string> selectedDevices() const;
    void selectAll(std::vector<std::string>& refused);
    void deselectAll();
private:
    std::map<std::string, DeviceRecord> devices_;
    std::map<std::string, bool> selected_;
    std::map<std::string, ConflictInfo> conflicts_;
};

// Known vendor RGB applications for conflict detection (Stage 5 list).
// Detection only: presence is reported, processes are never terminated.
struct VendorApp { const char* name; const char* processHint; };
const std::vector<VendorApp>& knownVendorApps();

} // namespace urgb
