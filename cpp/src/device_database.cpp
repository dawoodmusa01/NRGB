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

bool isVerifiedSupportedController(uint16_t vid, uint16_t pid) {
    // Asal hardware par verified fehrist. Aaj sirf Dawood ka ASUS TUF
    // B850M-E AURA controller hai (probe verified 2026-12-12). Naya
    // model yahan tabhi aayega jab us ka asal test ho jaye -- file mein
    // status likh dene se kabhi nahi.
    return vid == 0x0B05 && pid == 0x19AF;
}

bool supportedClaimIsCredible(const DeviceRecord& record, std::string& whyNot) {
    if (!mayReceiveCommands(record.status)) {
        whyNot = "status supported nahi hai";
        return false;
    }
    if (record.category == "ram" || record.connection == "smbus") {
        // RAM hamesha out (Dawood ka order): status jo bhi likha ho,
        // RAM/SMBus supported claim kabhi credible nahi.
        whyNot = "RAM/SMBus supported claim qabool nahi (RAM out of scope)";
        return false;
    }
    if (!isVerifiedSupportedController(record.vid, record.pid)) {
        whyNot = "yeh controller asal hardware par verified nahi hai";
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

// Ek record ko hadood mein rakho: credible na ho to supported status
// nahi rehta, RAM hamesha DETECTED ONLY. Wajah knownIssues mein saaf.
static void enforceHonestStatus(DeviceRecord& d) {
    if (d.category == "ram" && d.status != CompatibilityStatus::DetectedOnly) {
        d.status = CompatibilityStatus::DetectedOnly;
        if (!d.knownIssues.empty()) d.knownIssues += "; ";
        d.knownIssues += "RAM status forced DETECTED ONLY (RAM out of scope)";
        return;
    }
    std::string whyNot;
    if (mayReceiveCommands(d.status) && !supportedClaimIsCredible(d, whyNot)) {
        d.status = CompatibilityStatus::DetectedOnly;
        if (!d.knownIssues.empty()) d.knownIssues += "; ";
        d.knownIssues += "supported claim downgraded: " + whyNot;
    }
}

void DeviceDatabase::add(DeviceRecord record) {
    // Runtime par add honay wala record bhi wohi sakhti se guzrega.
    enforceHonestStatus(record);
    devices_.push_back(std::move(record));
}
const DeviceRecord* DeviceDatabase::findByVidPid(uint16_t vid, uint16_t pid) const {
    if (vid == 0 || pid == 0) return nullptr;  // 0 pehchan nahi hai
    for (const auto& d : devices_) if (d.vid == vid && d.pid == pid) return &d;
    return nullptr;
}
const DeviceRecord* DeviceDatabase::findById(const std::string& id) const {
    for (const auto& d : devices_) if (d.id == id) return &d;
    return nullptr;
}
const IdentificationRecord* DeviceDatabase::findIdentification(uint16_t vid,
                                                               uint16_t pid) const {
    if (vid == 0 || pid == 0) return nullptr;
    for (const auto& r : identification_)
        if (r.device.vid == vid && r.device.pid == pid) return &r;
    return nullptr;
}
const IdentificationRecord* DeviceDatabase::findVendorFamily(uint16_t vid) const {
    if (vid == 0) return nullptr;
    for (const auto& r : identification_)
        if (r.vendorFamilyOnly() && r.device.vid == vid) return &r;
    return nullptr;
}
Identification DeviceDatabase::identify(uint16_t vid, uint16_t pid) const {
    Identification out;
    if (const DeviceRecord* v = findByVidPid(vid, pid)) {
        out.kind = IdentificationKind::VerifiedRecord;
        out.verified = v;
        return out;
    }
    if (const IdentificationRecord* r = findIdentification(vid, pid)) {
        out.kind = IdentificationKind::ExactModel;
        out.identification = r;
        return out;
    }
    if (const IdentificationRecord* r = findVendorFamily(vid)) {
        out.kind = IdentificationKind::VendorFamilyOnly;
        out.identification = r;
        return out;
    }
    return out;  // Unknown: UNKNOWN HARDWARE, command kabhi nahi
}
int DeviceDatabase::supportedRecordCount() const {
    int n = 0;
    for (const auto& d : devices_)
        if (mayReceiveCommands(d.status)) ++n;
    return n;
}
int DeviceDatabase::identificationCountForFamily(const std::string& driverFamily) const {
    int n = 0;
    for (const auto& r : identification_)
        if (r.driverFamily == driverFamily) ++n;
    return n;
}

static bool parseRecord(const Json& item, DeviceRecord& d, std::string& error) {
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
    return true;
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
        if (!parseRecord(item, d, error)) return false;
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
        enforceHonestStatus(d);
        loaded.push_back(std::move(d));
    }

    // Tier 2: identification records. Ye kabhi supported nahi ho
    // sakte; file mein dawa ho to load par downgrade, wajah saaf.
    std::vector<IdentificationRecord> ident;
    if (const Json* ilist = json.find("identificationRecords")) {
        if (!ilist->isArray()) {
            error = "identificationRecords is not an array";
            return false;
        }
        for (const auto& item : ilist->asArray()) {
            IdentificationRecord r;
            if (!parseRecord(item, r.device, error)) return false;
            if (auto* v = item.find("ecosystem")) r.ecosystem = v->asString();
            if (auto* v = item.find("driverFamily")) r.driverFamily = v->asString();
            for (const auto& prev : loaded)
                if (prev.id == r.device.id) {
                    error = "duplicate device record id '" + r.device.id + "'";
                    return false;
                }
            for (const auto& prev : ident) {
                if (prev.device.id == r.device.id) {
                    error = "duplicate identification record id '" + r.device.id + "'";
                    return false;
                }
                // Ek exact VID/PID par do model ke daway: pehchan
                // mashkook, load rok do.
                if (r.device.vid != 0 && r.device.pid != 0 &&
                    prev.device.vid == r.device.vid &&
                    prev.device.pid == r.device.pid) {
                    error = "duplicate identification VID/PID for '" + r.device.id + "'";
                    return false;
                }
            }
            if (mayReceiveCommands(r.device.status) ||
                r.device.status == CompatibilityStatus::ConflictDetected ||
                r.device.status == CompatibilityStatus::UnknownHardware) {
                // Identification tier ki had: DETECTED ONLY ya UNSUPPORTED.
                if (r.device.status != CompatibilityStatus::Unsupported) {
                    r.device.status = CompatibilityStatus::DetectedOnly;
                    if (!r.device.knownIssues.empty()) r.device.knownIssues += "; ";
                    r.device.knownIssues +=
                        "identification record status forced DETECTED ONLY "
                        "(identification is not support)";
                }
            }
            enforceHonestStatus(r.device);  // RAM wali sakhti bhi
            r.device.present = false;
            ident.push_back(std::move(r));
        }
    }
    devices_ = std::move(loaded);
    identification_ = std::move(ident);
    return true;
}

bool loadResearchCatalog(const std::filesystem::path& file,
                         std::vector<ResearchEntry>& entries, std::string& error) {
    std::string text;
    if (!readFile(file, text)) { error = "research catalog file not found"; return false; }
    Json json;
    if (!Json::parse(text, json, error)) return false;
    const Json* list = json.find("entries");
    if (!list || !list->isArray()) { error = "catalog has no entries array"; return false; }
    std::vector<ResearchEntry> loaded;
    for (const auto& item : list->asArray()) {
        ResearchEntry e;
        auto str = [&](const char* key) {
            const Json* v = item.find(key);
            return v ? v->asString() : std::string{};
        };
        e.manufacturer = str("manufacturer");
        e.ecosystem = str("ecosystem");
        e.connection = str("connection");
        e.researchNote = str("researchNote");
        if (auto* v = item.find("categories"); v && v->isArray())
            for (const auto& c : v->asArray()) e.categories.push_back(c.asString());
        if (e.manufacturer.empty() || e.categories.empty()) {
            error = "catalog entry without manufacturer/categories";
            return false;
        }
        std::string status = str("status");
        CompatibilityStatus parsed;
        if (!statusFromString(status, parsed)) {
            error = "unknown catalog status '" + status + "' for " + e.manufacturer;
            return false;
        }
        // Catalog kabhi supported dawa nahi kar sakta.
        e.status = CompatibilityStatus::UnknownHardware;
        if (parsed != CompatibilityStatus::UnknownHardware) {
            if (!e.researchNote.empty()) e.researchNote += " ";
            e.researchNote += "[catalog status claim '" + status +
                              "' downgraded to UNKNOWN HARDWARE at load]";
        }
        loaded.push_back(std::move(e));
    }
    entries = std::move(loaded);
    return true;
}
} // namespace urgb
