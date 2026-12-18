#include "urgb/ownership.hpp"

#include <algorithm>
#include <cctype>

namespace urgb {
namespace {
// Category/connection spellings are internal today, but the RAM /
// SMBus refusal must not depend on their casing: "RAM" from a
// future record source is still RAM.
bool isRamOrSmbus(const DeviceRecord& device) {
    auto lower = [](std::string s) {
        std::transform(s.begin(), s.end(), s.begin(),
                       [](unsigned char c) {
                           return (char)std::tolower(c);
                       });
        return s;
    };
    return lower(device.category) == "ram" ||
           lower(device.category) == "memory" ||
           lower(device.connection) == "smbus";
}
}  // namespace
void OwnershipManager::registerDevice(const DeviceRecord& device) {
    if (device.id.empty()) return;
    devices_[device.id] = device;
    selected_.try_emplace(device.id, false);
    // Record update par status gir jaye (ya RAM ban jaye) to purani
    // selection khud khatam: mayWrite ke ilawa selected halat bhi
    // sachhi rahe, aadhi ownership nahi.
    if (!mayReceiveCommands(device.status) || isRamOrSmbus(device))
        selected_[device.id] = false;
}
void OwnershipManager::setConflict(ConflictInfo conflict) {
    if (conflict.deviceId.empty()) return;
    std::string deviceId = conflict.deviceId;
    conflicts_[deviceId] = std::move(conflict);
    selected_[deviceId] = false;  // sirf yehi device read-only, baaki chalte rahen
}
void OwnershipManager::clearConflict(const std::string& deviceId) { conflicts_.erase(deviceId); }
bool OwnershipManager::hasConflict(const std::string& deviceId) const {
    return conflicts_.count(deviceId) != 0;
}
const ConflictInfo* OwnershipManager::conflict(const std::string& deviceId) const {
    auto it = conflicts_.find(deviceId);
    return it == conflicts_.end() ? nullptr : &it->second;
}
bool OwnershipManager::select(const std::string& deviceId, std::string& reason) {
    auto it = devices_.find(deviceId);
    if (it == devices_.end()) { reason = "unknown device"; return false; }
    if (isRamOrSmbus(it->second)) {
        reason = "RAM selection is disabled; test pending";
        return false;
    }
    if (!it->second.present) {
        reason = "device is not connected";
        return false;
    }
    if (!mayReceiveCommands(it->second.status)) {
        reason = std::string("device status is ") + toString(it->second.status) +
                 "; commands are not allowed";
        return false;
    }
    if (hasConflict(deviceId)) {
        reason = "device is owned by " + conflicts_[deviceId].application +
                 "; read-only until ownership is released there";
        return false;
    }
    selected_[deviceId] = true;
    return true;
}
bool OwnershipManager::deselect(const std::string& deviceId, std::string& warning) {
    auto it = devices_.find(deviceId);
    if (it == devices_.end()) { warning = "unknown device"; return false; }
    selected_[deviceId] = false;  // commands stop immediately, ownership released
    if (!it->second.saveRestoreSupport)
        warning = "previous lighting restoration is not supported on this device; "
                  "lighting is left as-is, device is not reset";
    return true;
}
bool OwnershipManager::isSelected(const std::string& deviceId) const {
    auto it = selected_.find(deviceId);
    return it != selected_.end() && it->second;
}
bool OwnershipManager::mayWrite(const std::string& deviceId) const {
    auto it = devices_.find(deviceId);
    return it != devices_.end() && isSelected(deviceId) &&
           mayReceiveCommands(it->second.status) && !hasConflict(deviceId);
}
std::vector<std::string> OwnershipManager::selectedDevices() const {
    std::vector<std::string> out;
    for (const auto& [id, sel] : selected_) if (sel) out.push_back(id);
    return out;
}
void OwnershipManager::selectAll(std::vector<std::string>& refused) {
    for (const auto& [id, device] : devices_) {
        std::string reason;
        if (!select(id, reason)) refused.push_back(id + ": " + reason);
    }
}
void OwnershipManager::deselectAll() {
    for (auto& [id, sel] : selected_) sel = false;
}
const std::vector<VendorApp>& knownVendorApps() {
    // Generic categories only: no other software is named anywhere
    // in N/RGB. Real process matching is by hashed fingerprint in
    // conflict.cpp; these rows are the human-readable categories.
    static const std::vector<VendorApp> apps = {
        {"External Lighting Controller", "external-rgb-controller"},
        {"Motherboard Lighting Service", "motherboard-lighting"},
        {"Peripheral Lighting Service", "peripheral-lighting"},
        {"Cooling & Fan Lighting Service", "fan-lighting"},
        {"Memory Lighting Service", "memory-lighting"},
        {"System Telemetry Utility", "gpu-telemetry"},
        {"Frame Overlay Utility", "frame-overlay"},
        {"Windows Dynamic Lighting", "DynamicLighting"},
    };
    return apps;
}
} // namespace urgb
