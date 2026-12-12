#include "urgb/detection.hpp"
#include <cstdio>
#include <unordered_set>

namespace urgb {

DetectionResult DetectionEngine::scan() const {
    if (!transport_) {
        DetectionResult result;
        result.devices = database_.devices();
        // Honest unknown: no transport, no fake presence.
        for (auto& d : result.devices) {
            d.present = false;
            d.detectNote = "pata nahi chal saka (is platform par HID backend nahi)";
        }
        return result;
    }
    try {
        return scan(transport_->enumerate());
    } catch (...) {
        // Transport fail ho to sachhai: presence pata nahi chal saka,
        // crash nahi aur jhooti presence bhi nahi.
        DetectionResult result;
        result.devices = database_.devices();
        result.transportAvailable = false;
        for (auto& dev : result.devices) {
            dev.present = false;
            dev.detectNote = "pata nahi chal saka (HID enumeration fail)";
        }
        return result;
    }
}

DetectionResult DetectionEngine::scan(
    const std::vector<HidDeviceInfo>& enumerated) const {
    DetectionResult result;
    result.devices = database_.devices();
    result.devices.reserve(result.devices.size() + enumerated.size());
    result.transportAvailable = true;
    // Present VID/PID set ek dafa: har record ke liye poori
    // enumerated list dobara ghumana fazool tha.
    std::unordered_set<uint32_t> present;
    present.reserve(enumerated.size() * 2);
    for (const auto& h : enumerated)
        present.insert(((uint32_t)h.vid << 16) | h.pid);
    std::unordered_set<uint32_t> seen;
    for (auto& d : result.devices) {
        if (d.connection == "smbus" || d.category == "ram") {
            // RAM: Dawood's order, never probed. Presence stays unknown.
            d.present = false;
            d.detectNote = "detect nahi ho saka, test baaki, Dawood ke kehne par";
            continue;
        }
        bool found = present.count(((uint32_t)d.vid << 16) | d.pid) != 0;
        d.present = found;
        d.detectNote = found ? "laga hua hai" : "kuch nahi laga";
        if (found) seen.insert(((uint32_t)d.vid << 16) | d.pid);
    }
    // Baaki enumerated hardware: tier 2 pehchan ya UNKNOWN. Har
    // VID/PID ek hi dafa; identification records jo present nahi hain
    // woh screen par aate hi nahi (sainkadon records ka shor nahi).
    std::unordered_set<uint32_t> handled;
    for (const auto& h : enumerated) {
        uint32_t key = ((uint32_t)h.vid << 16) | h.pid;
        if (seen.count(key) || handled.count(key)) continue;
        handled.insert(key);
        Identification id = database_.identify(h.vid, h.pid);
        if (id.kind == IdentificationKind::VerifiedRecord) continue;  // upar ho gaya
        if (id.kind == IdentificationKind::ExactModel && id.identification) {
            // Model ka naam pakka hai, control verified nahi:
            // DETECTED ONLY / UNSUPPORTED, command kabhi nahi.
            DeviceRecord found = id.identification->device;
            // Identification kabhi supported nahi hoti, record jo bhi kahe.
            if (mayReceiveCommands(found.status))
                found.status = CompatibilityStatus::DetectedOnly;
            found.present = true;
            found.vid = h.vid;
            found.pid = h.pid;
            found.detectNote =
                "laga hua hai, pehchan pakki hai lekin control verified "
                "nahi; command kabhi nahi jayega";
            if (found.category == "ram") continue;  // RAM screen par nahi
            ++result.exactIdentified;
            result.devices.push_back(std::move(found));
            continue;
        }
        // Vendor-family ya bilkul anjaan: UNKNOWN HARDWARE. Maker pakka
        // ho to naam likh do, model ka andaza kabhi nahi.
        DeviceRecord unknown;
        char idText[32];
        std::snprintf(idText, sizeof idText, "unknown-%04x-%04x", h.vid, h.pid);
        unknown.id = idText;
        unknown.category = "unknown";
        unknown.connection = "usb-hid";
        unknown.vid = h.vid;
        unknown.pid = h.pid;
        unknown.status = CompatibilityStatus::UnknownHardware;
        unknown.present = true;
        if (id.kind == IdentificationKind::VendorFamilyOnly && id.identification) {
            unknown.manufacturer = id.identification->device.manufacturer;
            unknown.model = "Unknown " + unknown.manufacturer + " HID device";
            unknown.detectNote =
                "laga hua hai, maker ki pehchan hai lekin exact model "
                "verified nahi; command kabhi nahi jayega";
            unknown.knownIssues =
                "Vendor-family identification only; exact model/protocol unverified";
            ++result.vendorFamilyOnly;
        } else {
            unknown.manufacturer = "Unknown";
            unknown.model = "Unknown HID device";
            unknown.detectNote =
                "laga hua hai, pehchan verified nahi; command kabhi nahi jayega";
            unknown.knownIssues =
                "No verified record; research ke baghair support claim nahi";
            ++result.unknown;
        }
        result.devices.push_back(std::move(unknown));
    }
    return result;
}

} // namespace urgb
