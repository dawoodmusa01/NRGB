#include "urgb/detection.hpp"
#include <cstdio>
#include <set>

namespace urgb {

DetectionResult DetectionEngine::scan() const {
    DetectionResult result;
    result.devices = database_.devices();
    if (!transport_) {
        // Honest unknown: no transport, no fake presence.
        for (auto& d : result.devices) {
            d.present = false;
            d.detectNote = "pata nahi chal saka (is platform par HID backend nahi)";
        }
        return result;
    }
    result.transportAvailable = true;
    auto enumerated = transport_->enumerate();
    std::set<std::pair<uint16_t, uint16_t>> seen;
    for (auto& d : result.devices) {
        if (d.connection == "smbus") {
            // RAM: Dawood's order, never probed. Presence stays unknown.
            d.present = false;
            d.detectNote = "detect nahi ho saka, test baaki, Dawood ke kehne par";
            continue;
        }
        bool found = false;
        for (const auto& h : enumerated)
            if (h.vid == d.vid && h.pid == d.pid) { found = true; break; }
        d.present = found;
        d.detectNote = found ? "laga hua hai" : "kuch nahi laga";
        if (found) seen.insert({d.vid, d.pid});
    }
    // Enumerated hardware with no verified record: UNKNOWN, no commands.
    std::set<std::pair<uint16_t, uint16_t>> unknownSeen;
    for (const auto& h : enumerated) {
        auto key = std::make_pair(h.vid, h.pid);
        if (seen.count(key) || unknownSeen.count(key)) continue;
        if (database_.findByVidPid(h.vid, h.pid)) continue;
        unknownSeen.insert(key);
        DeviceRecord unknown;
        char id[32];
        std::snprintf(id, sizeof id, "unknown-%04x-%04x", h.vid, h.pid);
        unknown.id = id;
        unknown.manufacturer = "Unknown";
        unknown.model = "Unknown HID device";
        unknown.category = "unknown";
        unknown.connection = "usb-hid";
        unknown.vid = h.vid;
        unknown.pid = h.pid;
        unknown.status = CompatibilityStatus::UnknownHardware;
        unknown.present = true;
        unknown.detectNote = "laga hua hai, pehchan verified nahi; command kabhi nahi jayega";
        unknown.knownIssues = "No verified record; research ke baghair support claim nahi";
        result.devices.push_back(std::move(unknown));
    }
    return result;
}

} // namespace urgb
