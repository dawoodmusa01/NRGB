#include "urgb/device_database.hpp"
#include "urgb/config.hpp"
#include "urgb/json.hpp"
#include <cstdlib>

namespace urgb {
static uint16_t parseHex(const Json* v) {
    if (!v) return 0;
    if (v->type() == Json::Type::Number) return (uint16_t)v->asNumber();
    return (uint16_t)std::strtoul(v->asString().c_str(), nullptr, 0);
}
bool supportedClaimIsCredible(const DeviceRecord& record, std::string& whyNot) {
    if (!mayReceiveCommands(record.status)) {
        whyNot = "status supported nahi hai";
        return false;
    }
    if (record.connection == "usb-hid" && (record.vid == 0 || record.pid == 0)) {
        whyNot = "USB VID/PID ke baghair supported claim qabool nahi";
        return false;
    }
    if (record.driverVersion.empty() ||
        record.driverVersion.find("none") != std::string::npos) {
        whyNot = "driver version ke baghair supported claim qabool nahi";
        return false;
    }
    if (record.effects.empty()) {
        whyNot = "verified effects ke baghair supported claim qabool nahi";
        return false;
    }
    if (record.manufacturer.empty() || record.model.empty()) {
        whyNot = "manufacturer/model ke baghair supported claim qabool nahi";
        return false;
    }
    whyNot.clear();
    return true;
}

MotherboardCompat assessMotherboard(const DeviceRecord& record) {
    std::string whyNot;
    if (supportedClaimIsCredible(record, whyNot))
        return MotherboardCompat::VerifiedSupported;
    switch (record.status) {
        case CompatibilityStatus::DetectedOnly:
        case CompatibilityStatus::FullySupported:
        case CompatibilityStatus::PartiallySupported:
            // Supported claim credible na ho to bhi had yehi hai:
            // pehchan hai, command nahi jayega.
            return MotherboardCompat::DetectedOnlyNoCommands;
        case CompatibilityStatus::Unsupported:
            return MotherboardCompat::UnsupportedNoCommands;
        case CompatibilityStatus::ConflictDetected:
        case CompatibilityStatus::UnknownHardware:
            return MotherboardCompat::UnknownNoCommands;
    }
    return MotherboardCompat::UnknownNoCommands;
}

const char* toString(MotherboardCompat c) {
    switch (c) {
        case MotherboardCompat::VerifiedSupported:
            return "verified supported - commands allowed after select";
        case MotherboardCompat::DetectedOnlyNoCommands:
            return "detected only - no commands (control not verified)";
        case MotherboardCompat::UnsupportedNoCommands:
            return "unsupported - no commands";
        case MotherboardCompat::UnknownNoCommands:
            return "unknown hardware - no commands";
    }
    return "unknown hardware - no commands";
}

void DeviceDatabase::add(DeviceRecord record) {
    // Runtime par add honay wala record bhi wohi sakhti se guzrega:
    // credible na ho to supported status nahi rahega.
    std::string whyNot;
    if (mayReceiveCommands(record.status) &&
        !supportedClaimIsCredible(record, whyNot)) {
        record.status = CompatibilityStatus::DetectedOnly;
        if (!record.knownIssues.empty()) record.knownIssues += "; ";
        record.knownIssues += "supported claim downgraded: " + whyNot;
    }
    devices_.push_back(std::move(record));
}
const DeviceRecord* DeviceDatabase::findByVidPid(uint16_t vid, uint16_t pid) const {
    for (const auto& d : devices_) if (d.vid == vid && d.pid == pid) return &d;
    return nullptr;
}
const DeviceRecord* DeviceDatabase::findById(const std::string& id) const {
    for (const auto& d : devices_) if (d.id == id) return &d;
    return nullptr;
}
bool DeviceDatabase::load(const std::filesystem::path& file, std::string& error) {
    std::string text;
    if (!readFile(file, text)) { error = "database file not found"; return false; }
    Json json;
    if (!Json::parse(text, json, error)) return false;
    const Json* list = json.find("devices");
    if (!list || !list->isArray()) { error = "database has no devices array"; return false; }
    std::vector<DeviceRecord> loaded;
    for (const auto& item : list->asArray()) {
        DeviceRecord d;
        auto str = [&](const char* key) {
            const Json* v = item.find(key);
            return v ? v->asString() : std::string{};
        };
        d.id = str("id"); d.manufacturer = str("manufacturer"); d.model = str("model");
        d.revision = str("revision"); d.category = str("category"); d.connection = str("connection");
        d.vid = parseHex(item.find("vid")); d.pid = parseHex(item.find("pid"));
        if (auto* v = item.find("effects"); v && v->isArray())
            for (const auto& e : v->asArray()) d.effects.push_back(e.asString());
        if (auto* v = item.find("ledCount")) d.ledCount = (int)v->asNumber(-1);
        if (auto* v = item.find("zoneCount")) d.zoneCount = (int)v->asNumber(-1);
        if (auto* v = item.find("brightnessSupport")) d.brightnessSupport = v->asBool();
        if (auto* v = item.find("speedSupport")) d.speedSupport = v->asBool();
        if (auto* v = item.find("saveRestoreSupport")) d.saveRestoreSupport = v->asBool();
        if (auto* v = item.find("zones"); v && v->isArray())
            for (const auto& z : v->asArray()) {
                ZoneRecord zone;
                auto zstr = [&](const char* key) {
                    const Json* zv = z.find(key);
                    return zv ? zv->asString() : std::string{};
                };
                zone.id = zstr("id"); zone.label = zstr("label");
                zone.detectNote = zstr("detectNote");
                if (auto* zv = z.find("ledCount")) zone.ledCount = (int)zv->asNumber(-1);
                if (!zone.id.empty()) d.zones.push_back(std::move(zone));
            }
        d.firmwareLimitations = str("firmwareLimitations");
        d.knownIssues = str("knownIssues");
        d.driverVersion = str("driverVersion");
        std::string status = str("status");
        if (!statusFromString(status, d.status)) {
            error = "unknown status '" + status + "' for " + d.id;
            return false;
        }
        if (d.id.empty()) { error = "device record without id"; return false; }
        for (const auto& prev : loaded) {
            if (prev.id == d.id) {
                error = "duplicate device record id '" + d.id + "'";
                return false;
            }
            // Ek hi VID/PID par do supported records hon to pehchan
            // mashkook hai; load rok do, andaza mat lagao.
            if (d.vid != 0 && prev.vid == d.vid && prev.pid == d.pid &&
                mayReceiveCommands(prev.status) && mayReceiveCommands(d.status)) {
                error = "duplicate supported VID/PID for '" + d.id + "'";
                return false;
            }
        }
        // Supported claim ki sakht jaanch: credible na ho to record
        // DETECTED ONLY ho jata hai, command kabhi nahi jayega.
        std::string whyNot;
        if (mayReceiveCommands(d.status) &&
            !supportedClaimIsCredible(d, whyNot)) {
            d.status = CompatibilityStatus::DetectedOnly;
            if (!d.knownIssues.empty()) d.knownIssues += "; ";
            d.knownIssues += "supported claim downgraded: " + whyNot;
        }
        loaded.push_back(std::move(d));
    }
    devices_ = std::move(loaded);
    return true;
}
} // namespace urgb
